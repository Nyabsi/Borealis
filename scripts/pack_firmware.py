#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

"""Pack a raw image into Valve's .fw format, as in  pack_firmware.py firmware.bin firmware.fw"""
import struct, sys, time, zlib
raw = open(sys.argv[1], 'rb').read()
if len(raw) > 0x32000: sys.exit('Too big for the application area.')
p = zlib.compress(raw, 9)
f = struct.pack('<5I20s12sI', 0xC0DEA1DE, 2, len(p), zlib.crc32(p), 1,
                time.strftime('%Y-%m-%d %H:%M:%S').encode(), b'recovery', 0)
f = f[:52] + struct.pack('<I', zlib.crc32(f))
open(sys.argv[2], 'wb').write(p + f)
print(f'{sys.argv[2]}: {len(p) + 56} bytes')
