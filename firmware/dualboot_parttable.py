#!/usr/bin/env python3
"""CSV -> ESP32 partition table binary (same format as ESP-IDF's gen_esp32part.py, with MD5)."""
import hashlib, struct, sys
TYPES = {'app': 0x00, 'data': 0x01}
SUB = {'factory': 0x00, 'ota_0': 0x10, 'ota_1': 0x11, 'ota': 0x00, 'phy': 0x01, 'nvs': 0x02, 'coredump': 0x03, 'spiffs': 0x82, 'fat': 0x81}
src, dst = sys.argv[1], sys.argv[2]
out = b''
for line in open(src):
    line = line.split('#')[0].strip()
    if not line: continue
    name, t, st, off, size, *flags = [x.strip() for x in line.split(',')]
    out += b'\xaa\x50' + bytes([TYPES[t], SUB[st]]) + struct.pack('<II', int(off, 0), int(size, 0)) + name.encode().ljust(16, b'\0') + struct.pack('<I', 0)
out += b'\xeb\xeb' + b'\xff' * 14 + hashlib.md5(out).digest()
out += b'\xff' * (0xC00 - len(out))
open(dst, 'wb').write(out)
print(f'{dst}: {len(out)} bytes')
