#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""Collects a Tundra Tracker's versions, logs and status into one file to send for diagnosis. Read-only."""
import datetime, glob, os, platform, struct, sys, time

VID, PID = 0x28DE, 0x2300                       # Valve, Tundra Tracker
COMMANDS = ['info', 'power get', 'mp2667', 'route', 'config', 'flash_info', 'lep', 'tasks']
EVENTS = {0: 'board', 1: 'bootloader version', 2: 'firmware version', 3: 'radio version', 4: 'failed check', 6: 'restart',
          7: 'debug interface on', 8: 'update started', 9: 'update received', 10: 'update', 11: 'settings saved',
          12: 'pairing started', 13: 'paired', 14: 'pairing given up', 15: 'on for 10 minutes', 16: 'on for 30 minutes',
          17: 'on for an hour', 18: 'on for 4 more hours', 19: 'switching off', 20: 'log erased'}
RESET = ['general', 'backup', 'watchdog', 'software', 'user', '5', '6', 'slow clock']


class Failed(Exception):
    pass


# ---- talking to the tracker over feature reports on its first USB interface ----
class LinuxTracker:
    """Through /dev/hidraw, with nothing to install."""

    def __init__(self, node, serial):
        self.serial, self.where = serial, node
        try:
            self.fd = os.open(node, os.O_RDWR)
        except PermissionError:
            raise Failed('may not open %s: the udev rules SteamVR installs are missing; run this once with sudo' % node)

    def _ioctl(self, data, get):
        import fcntl
        b = bytearray(data) + bytearray(64 - len(data))
        fcntl.ioctl(self.fd, 0xC0000000 | (len(b) << 16) | (ord('H') << 8) | (7 if get else 6), b, True)
        return bytes(b)

    def set(self, data):
        return self._ioctl(data, False)

    def get(self, report):
        return self._ioctl([report], True)

    def close(self):
        os.close(self.fd)


class HidapiTracker:
    """Through hidapi, for Windows, macOS, or Linux without hidraw."""

    def __init__(self, hid, path, serial):
        self.serial, self.where, self.hid = serial, path.decode('latin1') if isinstance(path, bytes) else str(path), hid
        self.size = 65 if os.name == 'nt' else 64          # Windows counts the report number in the size
        if hasattr(hid, 'device'):                          # the "hidapi" package
            self.d = hid.device()
            self.d.open_path(path)
            self.kind = 1
        else:                                               # the "hid" package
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
            r = bytes([report]) + r  # some back ends leave the number out
        return r + bytes(max(0, 64 - len(r)))

    def close(self):
        self.d.close()


def find_trackers():
    found, problems = [], []
    if sys.platform.startswith('linux') and glob.glob('/sys/class/hidraw/hidraw*'):
        for h in sorted(glob.glob('/sys/class/hidraw/hidraw*')):
            try:
                u = open(h + '/device/uevent').read()
            except OSError:
                continue
            if '%08X:%08X' % (VID, PID) not in u.upper():
                continue
            if not os.path.realpath(h + '/device/..').endswith(':1.0'):
                continue  # the first interface only
            serial = next((l.split('=', 1)[1] for l in u.splitlines() if l.startswith('HID_UNIQ=')), '?')
            try:
                found.append(LinuxTracker('/dev/' + os.path.basename(h), serial))
            except Failed as e:
                problems.append('%s: %s' % (serial, e))
        if found or problems:
            return found, problems
    try:
        import hid
    except ImportError:
        problems.append('the hidapi package is not installed: python -m pip install hidapi')
        return found, problems
    infos = hid.enumerate(VID, PID)
    for i in infos:
        if i.get('interface_number', 0) not in (0, -1):
            continue
        try:
            found.append(HidapiTracker(hid, i['path'], i.get('serial_number') or '?'))
        except Exception as e:
            problems.append('%s: could not open it (%s)' % (i.get('serial_number') or '?', e))
    return found, problems


def get(t, report, tries=60):
    """The tracker refuses a request while it prepares the answer, so retry for up to 1.5 s."""
    for _ in range(tries):
        try:
            return t.get(report)
        except OSError:
            time.sleep(0.025)
    raise Failed('no answer to report 0x%02x' % report)


def put(t, data, tries=60):
    for _ in range(tries):
        try:
            return t.set(data)
        except OSError:
            time.sleep(0.025)
    raise Failed('report 0x%02x not taken' % data[0])


# ---- what is read ----
def kept_text(t, from_oldest):
    if from_oldest:
        put(t, [0x22, 2, 0])  # from the oldest text it still has
        time.sleep(0.05)
    text = b''
    for _ in range(400):
        b = get(t, 0x21)
        if b[0] != 0x21:
            break
        if b[1]:
            n, at = b[1], 2  # older Borealis builds send count, text
        elif b[2]:
            n, at = b[2], 3  # 0, count, text
        else:
            break
        text += b[at:at + n]
    return text.decode('latin1').replace('\r', '')


def command(t, line):
    kept_text(t, False)                                         # skip what is already there
    k = (line + '\r').encode()[:61]
    put(t, bytes([0x21, 0, len(k)]) + k)
    time.sleep(0.8)
    return kept_text(t, False)


def event_log(t):
    put(t, [0x24])
    time.sleep(0.05)
    lines, raw = [], []
    for _ in range(200):
        b = get(t, 0x24)
        if b[0] != 0x24 or not b[1]:
            break
        for i in range(min(b[1], 6)):
            k = struct.unpack_from('<H', b, 2 + 10 * i)[0]
            r = bytes(b[4 + 10 * i:12 + 10 * i])
            kind = r[0]
            raw.append('%d %s' % (k, r.hex()))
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
            lines.append('%4d  %-20s %s' % (k, EVENTS.get(kind, 'kind %d' % kind), d))
    return lines, raw


def collect(t, out):
    def section(title):
        out.append('\n==== %s: %s ====' % (t.serial, title))

    section('version report (0x05)')
    try:
        out.append(get(t, 0x05)[:53].hex())
    except Failed as e:
        out.append('-- %s' % e)
    section('text log (read first, before the commands below add to it)')
    try:
        out.append(kept_text(t, True))
    except Failed as e:
        out.append('-- %s' % e)
    section('event log')
    try:
        lines, raw = event_log(t)
        out.extend(lines)
        out.append('%d records of 960' % len(lines))
        section('event log, raw')
        out.extend(raw)
    except Failed as e:
        out.append('-- %s' % e)
    for c in COMMANDS:
        section('console: ' + c)
        try:
            out.append(command(t, c))
        except Failed as e:
            out.append('-- %s' % e)


def main():
    now = datetime.datetime.now()
    out = ['Tundra Tracker diagnostics', 'taken %s' % now.isoformat(timespec='seconds'),
           'computer: %s %s, Python %s' % (platform.system(), platform.release(), platform.python_version())]
    trackers, problems = find_trackers()
    out += ['problem: ' + p for p in problems]
    if not trackers:
        print('\n'.join(out[3:]) or 'No Tundra Tracker found. Plug it in with its USB cable and close SteamVR.')
        if not problems:
            print('No Tundra Tracker found. Plug it in with its USB cable and close SteamVR.')
        return 1
    for t in trackers:
        print('reading %s (%s) ...' % (t.serial, t.where))
        out.append('\ntracker %s at %s' % (t.serial, t.where))
        try:
            collect(t, out)
        except Exception as e:
            out.append('-- stopped: %r' % e)
        finally:
            t.close()
    name = 'tracker-diagnostics-%s.txt' % now.strftime('%Y%m%d-%H%M%S')
    with open(name, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out) + '\n')
    print('written: %s\nPlease send this file.' % os.path.abspath(name))
    return 0


if __name__ == '__main__':
    sys.exit(main())
