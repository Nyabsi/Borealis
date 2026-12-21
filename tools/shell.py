#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""The tracker's debug console.

    shell.py [--serial SERIAL]            interactive; Ctrl-D or "exit" leaves
    shell.py [--serial SERIAL] -c CMD...  run each command, print the output, and leave
    shell.py [--serial SERIAL] --follow   only show the output as it comes (Ctrl-C leaves)

Commands go in through report 0x21, and the output is read back from the text log, so the debug
interface is not needed. "help" lists the commands."""
import os, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves this folder out
from usb import Tracker, TrackerError, pick_serial


def main(argv):
    serial, argv = pick_serial(argv)
    try:
        t = Tracker(serial)
    except TrackerError as e:
        print(e, file=sys.stderr)
        return 1
    lock = threading.Lock()

    if argv[:1] == ['-c']:
        for c in argv[1:]:
            with lock:
                out = t.command(c)
            print(out, end='' if out.endswith('\n') else '\n')
        return 0

    with lock:
        t.text()  # skip the old text
    stop = threading.Event()

    def follow():
        while not stop.is_set():
            try:
                with lock:
                    s = t.text()
            except TrackerError:
                s = ''
            if s:
                sys.stdout.write(s)
                sys.stdout.flush()
            stop.wait(0.15)

    th = threading.Thread(target=follow, daemon=True)
    th.start()
    print('console of %s (%s); "exit" or Ctrl-D leaves' % (t.serial, t.where))
    if argv[:1] == ['--follow']:
        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            pass
    else:
        try:
            import readline  # noqa: F401  (line editing and history)
        except ImportError:
            pass
        try:
            while True:
                line = input()
                if line.strip() in ('exit', 'quit'):
                    break
                with lock:
                    t.keys(line + '\r')
        except (EOFError, KeyboardInterrupt):
            pass
    stop.set()
    th.join(1)
    t.close()
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
