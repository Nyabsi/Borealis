#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""The tracker's factory requests (report 0x75). Turn the debug interface on first (device.py debug on).

Reading, safe:
    factory.py [--serial S] vendor                      the 256 bytes of vendor data kept with the hardware ID
    factory.py [--serial S] store-read BLOCK            one 128-byte block of the data store (blocks 0..55)
    factory.py [--serial S] mem-read ADDRESS [COUNT]    memory, up to 48 bytes (addresses in hex)
    factory.py [--serial S] resend-text                 send the kept text to the debug interface again

Showing, until the tracker restarts:
    factory.py [--serial S] led RRGGBB                  set the LED colour until a restart

Radio test (Nordic's direct test mode, until a restart):
    factory.py [--serial S] radio-test start
    factory.py [--serial S] radio-test CMD              CMD: the 4 bytes of a direct test mode command, in hex

Changing things, asked for with --yes:
    factory.py [--serial S] store-write BLOCK AT HEXBYTES --yes   bytes into a block of the data store (flash)
    factory.py [--serial S] forget-dongles --yes                  forget every paired dongle
    factory.py [--serial S] mem-write ADDRESS HEXBYTES --yes      memory, up to 48 bytes
    factory.py [--serial S] erase-event-log --yes                 erase the event log (its flash page also holds the
                                                                  flash map: don't cut the power during it)

For other products' battery chips (not on a tracker): gauge, charger."""
import os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves this folder out
from usb import Tracker, TrackerError, pick_serial


def ask(t, what, data=b''):
    r = t.factory(what, data)
    if r[2] == 0xFF:
        raise TrackerError('the tracker does not know request %d' % what)
    return r[3], r[4:]


def main(argv):
    serial, argv = pick_serial(argv)
    yes = '--yes' in argv
    argv = [a for a in argv if a != '--yes']
    if not argv:
        print(__doc__)
        return 1
    what, rest = argv[0], argv[1:]
    changes = {'store-write', 'forget-dongles', 'mem-write', 'erase-event-log'}
    if what in changes and not yes:
        print('"%s" changes the tracker: add --yes to do it' % what, file=sys.stderr)
        return 1
    try:
        with Tracker(serial) as t:
            try:
                if what == 'vendor':
                    out = b''
                    for at in range(0, 256, 60):
                        n, d = ask(t, 3, [min(60, 256 - at), at])
                        out += d[:n]
                    print(out.hex(' ', 16) if hasattr(bytes, 'hex') else out.hex())
                elif what == 'store-read':
                    block, out = int(rest[0]), b''
                    for at in range(0, 128, 60):
                        n, d = ask(t, 12, [min(60, 128 - at), at, block])
                        out += d[:n]
                    print('block %d:' % block, out.hex(' ', 16) if out else '(empty, or not there)')
                elif what == 'mem-read':
                    addr, n = int(rest[0], 16), int(rest[1]) if len(rest) > 1 else 4
                    q = [1, 0, 0, min(n, 48)] + list(struct.pack('<II', addr, 0x7DB6))
                    r = t.factory(16, q)
                    print('0x%08x:' % addr, bytes(r[16:16 + min(n, 48)]).hex(' '))
                elif what == 'mem-write':
                    addr, b = int(rest[0], 16), bytes.fromhex(rest[1])[:48]
                    q = [1, 0, len(b), 0] + list(struct.pack('<II', addr, 0x7DB6)) + list(b)
                    t.factory(16, q)
                    print('written: %d bytes at 0x%08x' % (len(b), addr))
                elif what == 'resend-text':
                    t.factory(15, answer=False)
                    print('sent again to the debug interface')
                elif what == 'led':
                    c = int(rest[0], 16)
                    t.factory(1, [c & 0xFF, c >> 8 & 0xFF, c >> 16 & 0xFF], answer=False)
                    print('LED 0x%06X until the tracker restarts' % c)
                elif what == 'radio-test' and rest[:1] == ['start']:
                    t.factory(4, answer=False)
                    print('radio in direct test mode, until a restart')
                elif what == 'radio-test':
                    t.factory(14, bytes.fromhex(rest[0])[:4], answer=False)
                    for _ in range(40):
                        time.sleep(0.05)
                        n, d = ask(t, 14)
                        if d[0]:
                            print('radio answered:', d[:4].hex(' '))
                            break
                    else:
                        print('no answer from the radio')
                elif what == 'store-write':
                    block, at, b = int(rest[0]), int(rest[1]), bytes.fromhex(rest[2])
                    t.factory(13, bytes([block, at]) + b, answer=False)
                    print('written to block %d' % block)
                elif what == 'forget-dongles':
                    t.factory(5, answer=False)
                    print('paired dongles forgotten')
                elif what == 'erase-event-log':
                    t.factory(18, [1], answer=False)
                    print('event log erased')
                elif what in ('gauge', 'charger'):
                    n, d = ask(t, 0 if what == 'gauge' else 11, [0x3C if what == 'gauge' else 0x3A])
                    print(d[:n].hex(' '))
                else:
                    print(__doc__)
                    return 1
            except TrackerError as e:
                raise TrackerError(str(e) if 'debug interface' in str(e) else '%s (is the debug interface on? device.py debug on)' % e)
        return 0
    except (TrackerError, IndexError, ValueError) as e:
        print(e if str(e) else 'missing or bad argument', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
