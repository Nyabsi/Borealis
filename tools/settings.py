#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""The tracker's stored settings, the JSON SteamVR reads, kept compressed in flash.

    settings.py [--serial S] show                 print them
    settings.py [--serial S] backup FILE          save them: FILE as the tracker keeps them, FILE.json readable
    settings.py [--serial S] restore FILE --yes   write FILE (from backup) back to the tracker

Restoring rewrites flash, including the page that holds the flash map: keep the cable in until it says done,
and take a backup first."""
import os, json, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves this folder out
from usb import Tracker, TrackerError, pick_serial


def main(argv):
    serial, argv = pick_serial(argv)
    yes = '--yes' in argv
    argv = [a for a in argv if a != '--yes']
    what = argv[0] if argv else 'show'
    try:
        with Tracker(serial) as t:
            if what in ('show', 'backup'):
                raw = t.settings_read()
                if not raw:
                    print('no settings stored')
                    return 1
                text = zlib.decompress(raw).decode('utf-8', 'replace')
                if what == 'show':
                    print(text)
                    return 0
                open(argv[1], 'wb').write(raw)
                open(argv[1] + '.json', 'w').write(text)
                print('saved %d bytes to %s, readable in %s.json' % (len(raw), argv[1], argv[1]))
                return 0
            if what == 'restore':
                raw = open(argv[1], 'rb').read()
                json.loads(zlib.decompress(raw))              # only compressed JSON
                if not yes:
                    print('restoring rewrites flash: add --yes to do it', file=sys.stderr)
                    return 1
                t.settings_write(raw)
                back = t.settings_read()
                print('restored %d bytes; read back %s' % (len(raw), 'the same' if back == raw else 'DIFFERENT'))
                return 0 if back == raw else 1
        print(__doc__)
        return 1
    except (TrackerError, IndexError, OSError, ValueError, zlib.error) as e:
        print(e if str(e) else 'missing or bad argument', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
