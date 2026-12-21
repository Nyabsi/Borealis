# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""Talking to a Tundra Tracker over USB, for the tools in this folder.

Linux uses /dev/hidraw; Windows and macOS need hidapi (python -m pip install hidapi).
Everything goes through feature reports on the tracker's first USB interface."""
import glob, os, struct, sys, time

VID, PID = 0x28DE, 0x2300

# ---- reports on the first interface ----
R_VERSION = 0x05        # GET: firmware, radio and FPGA versions, hardware ID
R_CONF_START = 0x10     # GET: length of the stored settings; SET: start saving them
R_CONF_PIECE = 0x11     # GET / SET: the next piece of the stored settings
R_DEBUG = 0x12          # SET [on]: the debug interface on or off (until the tracker restarts)
R_COMMAND = 0x16        # SET [what]: 1 restart, 2 restart into the bootloader
R_TEXT = 0x21           # GET: the next piece of the kept text; SET: keys for the console
R_TEXT_WHERE = 0x22     # SET [2, n]: reader n back to the oldest text; GET: how much there is
R_EVENTS = 0x24         # SET: back to the first record; GET: the next six records
R_FACTORY = 0x75        # SET / GET: factory requests (only while the debug interface is on)

EVENTS = {0: 'board', 1: 'bootloader version', 2: 'firmware version', 3: 'radio version', 4: 'failed check', 6: 'restart',
          7: 'debug interface on', 8: 'update started', 9: 'update received', 10: 'update', 11: 'settings saved',
          12: 'pairing started', 13: 'paired', 14: 'pairing given up', 15: 'on for 10 minutes', 16: 'on for 30 minutes',
          17: 'on for an hour', 18: 'on for 4 more hours', 19: 'switching off', 20: 'log erased'}
RESET = ['general', 'backup', 'watchdog', 'software', 'user', '5', '6', 'slow clock']


class TrackerError(Exception):
    pass


class _Linux:
    def __init__(self, node):
        try:
            self.fd = os.open(node, os.O_RDWR)
        except PermissionError:
            raise TrackerError('may not open %s: the udev rules SteamVR installs are missing; try once with sudo' % node)

    def _io(self, data, get):
        import fcntl
        b = bytearray(data) + bytearray(64 - len(data))
        fcntl.ioctl(self.fd, 0xC0000000 | (len(b) << 16) | (ord('H') << 8) | (7 if get else 6), b, True)
        return bytes(b)

    def set(self, data):
        return self._io(data, False)

    def get(self, report):
        return self._io([report], True)

    def write(self, data):
        os.write(self.fd, bytes(data))

    def read(self, timeout):
        import select
        return os.read(self.fd, 64) if select.select([self.fd], [], [], timeout)[0] else None

    def close(self):
        os.close(self.fd)


class _Hidapi:
    def __init__(self, hid, path):
        self.size = 65 if os.name == 'nt' else 64
        if hasattr(hid, 'device'):
            self.d = hid.device()
            self.d.open_path(path)
            self.kind = 1
        else:
            self.d = hid.Device(path=path)
            self.kind = 2

    def set(self, data):
        b = bytes(data) + bytes(self.size - len(data))
        n = self.d.send_feature_report(list(b) if self.kind == 1 else b)
        if n is not None and n < 0:
            raise OSError('not taken')
        return b

    def get(self, report):
        r = self.d.get_feature_report(report, self.size)
        if r is None or len(r) == 0:
            raise OSError('no answer')
        r = bytes(r)
        if os.name != 'nt' and r[0] != report:
            r = bytes([report]) + r
        return r + bytes(max(0, 64 - len(r)))

    def write(self, data):
        self.d.write(list(data) if self.kind == 1 else bytes(data))

    def read(self, timeout):
        r = self.d.read(64, int(timeout * 1000)) if self.kind == 1 else self.d.read(64, int(timeout * 1000))
        return bytes(r) if r else None

    def close(self):
        self.d.close()


def _interfaces():
    """(serial, interface number, opener) for every interface of every Tundra Tracker."""
    out = []
    if sys.platform.startswith('linux') and glob.glob('/sys/class/hidraw/hidraw*'):
        for h in sorted(glob.glob('/sys/class/hidraw/hidraw*')):
            try:
                u = open(h + '/device/uevent').read()
            except OSError:
                continue
            if '%08X:%08X' % (VID, PID) not in u.upper():
                continue
            serial = next((l.split('=', 1)[1] for l in u.splitlines() if l.startswith('HID_UNIQ=')), '?')
            n = int(os.path.realpath(h + '/device/..').rsplit('.', 1)[-1])
            node = '/dev/' + os.path.basename(h)
            out.append((serial, n, node, lambda node=node: _Linux(node)))
        return out
    try:
        import hid
    except ImportError:
        raise TrackerError('the hidapi package is not installed: python -m pip install hidapi')
    for i in hid.enumerate(VID, PID):
        p = i['path']
        out.append((i.get('serial_number') or '?', i.get('interface_number', 0), p.decode('latin1') if isinstance(p, bytes) else str(p), lambda p=p: _Hidapi(hid, p)))
    return out


def serials(wait=True):
    for _ in range(16 if wait else 1):
        s = sorted({s for s, n, _, _ in _interfaces() if n in (0, -1)})
        if s:
            return s
        time.sleep(0.25)
    return []


class Tracker:
    """One tracker, by its serial (or the only one plugged in)."""

    def __init__(self, serial=None):
        for _ in range(16):  # after a restart it takes a few seconds to reappear
            found = [x for x in _interfaces() if x[1] in (0, -1) and (serial is None or x[0] == serial)]
            if found:
                break
            time.sleep(0.25)
        if not found:
            raise TrackerError('no Tundra Tracker%s found: plug it in and close SteamVR' % ('' if serial is None else ' ' + serial))
        if serial is None and len(found) > 1:
            raise TrackerError('more than one tracker plugged in: say which (%s)' % ', '.join(x[0] for x in found))
        self.serial, _, self.where, opener = found[0]
        self.dev = opener()

    def close(self):
        self.dev.close()

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()

    # The tracker refuses a request while it prepares the answer, so retry for up to 1.5 s.
    def get(self, report, tries=60):
        for _ in range(tries):
            try:
                return self.dev.get(report)
            except OSError:
                time.sleep(0.025)
        raise TrackerError('no answer to report 0x%02x' % report)

    def set(self, data, tries=60):
        for _ in range(tries):
            try:
                return self.dev.set(data)
            except OSError:
                time.sleep(0.025)
        raise TrackerError('report 0x%02x not taken' % data[0])

    # ---- the text log, the last 8100 characters, kept across restarts ----
    def text(self, from_oldest=False):
        if from_oldest:
            self.set([R_TEXT_WHERE, 2, 0])
            time.sleep(0.05)
        t = b''
        for _ in range(400):
            b = self.get(R_TEXT)
            if b[0] != R_TEXT:
                break
            if b[1]:
                n, at = b[1], 2  # older Borealis builds send count, text
            elif b[2]:
                n, at = b[2], 3  # 0, count, text
            else:
                break
            t += b[at:at + n]
        return t.decode('latin1').replace('\r', '')

    def keys(self, s):
        """Type into the console (no answer is waited for)."""
        k = s.encode('latin1')
        for i in range(0, len(k), 61):
            part = k[i:i + 61]
            self.set(bytes([R_TEXT, 0, len(part)]) + part)

    def command(self, line, wait=0.8):
        self.text()
        self.keys(line + '\r')
        time.sleep(wait)
        return self.text()

    # ---- the event log in flash ----
    def events(self):
        self.set([R_EVENTS])
        time.sleep(0.05)
        out = []
        for _ in range(200):
            b = self.get(R_EVENTS)
            if b[0] != R_EVENTS or not b[1]:
                break
            for i in range(min(b[1], 6)):
                out.append((struct.unpack_from('<H', b, 2 + 10 * i)[0], bytes(b[4 + 10 * i:12 + 10 * i])))
        return out

    # ---- device ----
    def version(self):
        return self.get(R_VERSION)[:53]

    def restart(self, bootloader=False):
        self.set([R_COMMAND, 2 if bootloader else 1, 0, 0])

    def debug_interface(self, on):
        self.set([R_DEBUG, 1 if on else 0])

    # ---- stored settings (compressed JSON) ----
    def settings_read(self):
        b = self.get(R_CONF_START)
        n = b[1] << 8 | b[2]
        if n == 0xFFFF:
            return b''
        data = b''
        while len(data) < n:
            p = self.get(R_CONF_PIECE)
            if p[0] != R_CONF_PIECE or not p[1]:
                break
            data += p[2:2 + p[1]]
        return data[:n]

    def settings_write(self, data):
        self.set([R_CONF_START, len(data) >> 8, len(data) & 0xFF])
        for i in range(0, len(data), 62):
            part = data[i:i + 62]
            self.set(bytes([R_CONF_PIECE, len(part)]) + part.ljust(62, b'\0'))

    # ---- factory requests (debug interface on) ----
    def factory(self, what, data=b'', answer=True):
        d = bytes(data)
        self.set(bytes([R_FACTORY, 0xA5, what, len(d)]) + d)
        if not answer:
            return None
        time.sleep(0.1)
        r = self.get(R_FACTORY)
        if r[0] != R_FACTORY or r[1] != 0xA5 or r[2] not in (what, 0xFF):
            raise TrackerError('no answer to factory request %d: the debug interface is off (device.py debug on)' % what)
        return r


def describe_event(k, r):
    kind = r[0]
    if kind in (0, 1, 2, 3):
        d = '0x%08x' % struct.unpack_from('<I', r, 1)[0]
    elif kind == 6:
        d = 'reset type %s, note %d/%d, on for %d s before' % (RESET[r[1] & 7], r[2], r[3], struct.unpack_from('<I', r, 4)[0])
    elif kind == 4:
        d = 'line %d of %s' % (struct.unpack_from('<H', r, 1)[0], r[3:].split(b'\0')[0].decode('latin1'))
    elif r[1:7] == b'NoData':
        d = ''
    elif kind == 7 or 11 <= kind <= 20:
        v = int.from_bytes(r[1:], 'little')
        d = 'battery %d%% %d mV, %s, route %s, on for %d s' % (v >> 7 & 127, v >> 14 & 8191, 'cable' if v >> 27 & 1 else 'no cable',
                                                              'USB' if v >> 28 & 1 else 'radio' if v >> 29 & 1 else 'none', v >> 34)
    else:
        d = r[1:].hex()
    return '%4d  %-20s %s' % (k, EVENTS.get(kind, 'kind %d' % kind), d)


def pick_serial(argv):
    """--serial SERIAL anywhere in the arguments; the rest is returned."""
    if '--serial' in argv:
        i = argv.index('--serial')
        s = argv[i + 1]
        return s, argv[:i] + argv[i + 2:]
    return None, argv
