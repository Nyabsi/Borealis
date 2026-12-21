#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""The tracker's logs.

    logs.py [--serial S] text            the text log: the last 8100 characters, kept across restarts but not power-off
    logs.py [--serial S] new             only what was printed since the last read
    logs.py [--serial S] events          the event log in flash: starts, restarts, switching off, pairing, updates
    logs.py [--serial S] events --raw    the same, as raw records

diagnostics.py collects everything into one file."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves this folder out
from usb import Tracker, TrackerError, pick_serial, describe_event


def main(argv):
    serial, argv = pick_serial(argv)
    what = argv[0] if argv else 'text'
    try:
        with Tracker(serial) as t:
            if what in ('text', 'new'):
                s = t.text(from_oldest=what == 'text')
                print(s, end='' if s.endswith('\n') else '\n')
            elif what == 'events':
                ev = t.events()
                for k, r in ev:
                    print('%4d %s' % (k, r.hex()) if '--raw' in argv else describe_event(k, r))
                print('%d records of 960' % len(ev))
            else:
                print(__doc__)
                return 1
        return 0
    except TrackerError as e:
        print(e, file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
