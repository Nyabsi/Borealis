#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""The tracker as a USB device.

    device.py list                         trackers plugged in, with their versions
    device.py [--serial S] restart         restart the firmware
    device.py [--serial S] bootloader      restart into the bootloader
    device.py [--serial S] replug          Linux: reset the USB port (when the tracker is listed but doesn't answer)
    device.py [--serial S] debug on|off    the debug interface, needed by factory.py; "on" lasts until a restart,
                                           "off" restarts the tracker

The debug interface gives full memory access to the tracker: leave it off when not needed."""
import glob, os, struct, sys, time
import os as _os
sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))  # usb.py, next to this
from usb import Tracker, TrackerError, pick_serial, serials


def version_text(v):
    fw, = struct.unpack_from('<I', v, 1)
    hwid, = struct.unpack_from('<I', v, 41)
    return 'firmware 0x%08x (%s), hardware ID 0x%08x' % (fw, time.strftime('%Y-%m-%d %H:%M', time.gmtime(fw)), hwid)


def replug(serial):
    import fcntl
    for d in glob.glob('/sys/bus/usb/devices/*/serial'):
        if open(d).read().strip() != serial:
            continue
        d = os.path.dirname(d)
        node = '/dev/bus/usb/%03d/%03d' % (int(open(d + '/busnum').read()), int(open(d + '/devnum').read()))
        fd = os.open(node, os.O_WRONLY)
        try:
            fcntl.ioctl(fd, 0x5514, 0)  # USBDEVFS_RESET
        except OSError as e:
            if e.errno != 19:
                raise  # ENODEV: it reconnected, as intended
        finally:
            os.close(fd)
        print('USB port reset for', serial)
        return 0
    print('tracker not found', file=sys.stderr)
    return 1


def main(argv):
    serial, argv = pick_serial(argv)
    what = argv[0] if argv else 'list'
    try:
        if what == 'list':
            ss = serials()
            if not ss:
                print('no Tundra Tracker plugged in')
                return 1
            for s in ss:
                with Tracker(s) as t:
                    print(s, ' ', version_text(t.version()))
            return 0
        if what == 'replug':
            if not sys.platform.startswith('linux'):
                print('replug is for Linux only', file=sys.stderr)
                return 1
            if serial is None:
                ss = serials()
                if len(ss) != 1:
                    print('say which tracker: --serial SERIAL', file=sys.stderr)
                    return 1
                serial = ss[0]
            return replug(serial)
        with Tracker(serial) as t:
            if what == 'restart':
                t.restart()
                print('restarting', t.serial)
            elif what == 'bootloader':
                t.restart(bootloader=True)
                print(t.serial, 'restarting into the bootloader')
            elif what == 'debug' and argv[1:2] in (['on'], ['off']):
                t.debug_interface(argv[1] == 'on')
                print('debug interface', argv[1], 'on', t.serial, '(until it restarts)')
            else:
                print(__doc__)
                return 1
        return 0
    except TrackerError as e:
        print(e, file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
