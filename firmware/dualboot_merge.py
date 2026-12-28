#!/usr/bin/env python3
"""Merge the MeshMap dual-boot image for a 16 MB ESP32-S3.
usage: dualboot_merge.py BOOTLOADER PARTITIONS_BIN MESHTASTIC_APP MESHCORE_APP OUT [start=meshcore|meshtastic]
Layout: bootloader 0x0, partition table 0x8000, otadata 0xe000, Meshtastic 0x10000 (app0),
MeshCore 0x650000 (app1). otadata picks which one boots first.
"""
import struct, subprocess, sys, zlib, os, tempfile

bl, parts, mt, mc, out = sys.argv[1:6]
start = sys.argv[6] if len(sys.argv) > 6 else 'meshcore'

APP_MAX = 0x640000
for name, f in (('Meshtastic', mt), ('MeshCore', mc)):
    n = os.path.getsize(f)
    if n > APP_MAX: sys.exit(f'{name} image is {n} bytes, slot holds {APP_MAX}')
    print(f'{name}: {n} bytes ({100 * n // APP_MAX}% of its slot)')

# otadata: two 4 KB sectors; entry = seq u32, label[20], state u32, crc32(seq) u32.
# Boot slot = (seq - 1) % 2: seq 1 -> app0 (Meshtastic), seq 2 -> app1 (MeshCore).
seq = 2 if start == 'meshcore' else 1
entry = struct.pack('<I', seq) + b'\xff' * 20 + struct.pack('<I', 0xFFFFFFFF) + struct.pack('<I', zlib.crc32(struct.pack('<I', seq), 0xFFFFFFFF))
ota = entry + b'\xff' * (0x1000 - len(entry)) + b'\xff' * 0x1000
od = os.path.join(tempfile.mkdtemp(), 'otadata.bin'); open(od, 'wb').write(ota)

cmd = [sys.executable, '-m', 'esptool', '--chip', 'esp32s3', 'merge_bin', '-o', out,
       '--flash_mode', 'keep', '--flash_freq', 'keep', '--flash_size', '16MB',
       '0x0', bl, '0x8000', parts, '0xe000', od, '0x10000', mt, '0x650000', mc]
print(' '.join(cmd)); subprocess.check_call(cmd)

# sanity: re-read what landed where
img = open(out, 'rb').read()
assert img[0x8000:0x8002] == b'\xaa\x50', 'partition table missing at 0x8000'
assert img[0x10000] == 0xE9 and img[0x650000] == 0xE9, 'app image magic missing'
rows = []
for i in range(0x8000, 0x8C00, 32):
    e = img[i:i + 32]
    if e[:2] != b'\xaa\x50': break
    _, t, st, off, size = struct.unpack('<HBBII', e[:12])
    rows.append((e[12:28].rstrip(b'\0').decode(), t, st, hex(off), hex(size)))
for r in rows: print('  partition', r)
print('boots first:', start, '| image size', len(img))
