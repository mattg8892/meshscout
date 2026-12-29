#!/usr/bin/env python3
"""Pack a tile folder into numbered zips, each under 1.9 GB (GitHub release files must be < 2 GB).
usage: zip_parts.py ROOT SUBDIR OUTDIR NAME [MAXZOOM]  ->  OUTDIR/NAME-part01.zip, -part02.zip, ...
MAXZOOM: leave out zoom levels above it (the Lite pack is the same tiles, up to zoom 13).
Tiles are already compressed PNGs, so the zips are stored (no compression): fast."""
import os, sys, zipfile
root, sub, outdir, name = sys.argv[1:5]
maxz = int(sys.argv[5]) if len(sys.argv) > 5 else 99
LIMIT = 1900 * 1024 * 1024
os.makedirs(outdir, exist_ok=True)
files = []
for d, _, fs in os.walk(os.path.join(root, sub)):
    for f in fs:
        p = os.path.join(d, f)
        files.append((os.path.relpath(p, root), os.path.getsize(p)))
# zoom, then x, then y order: each part covers whole zoom levels / strips of the map
def key(e):
    parts = e[0].replace('\\', '/').split('/')
    try: return (int(parts[-3]), int(parts[-2]), int(parts[-1].split('.')[0]))
    except (ValueError, IndexError): return (-1, 0, 0)
files = [e for e in files if key(e)[0] <= maxz]
files.sort(key=key)
readme = os.path.join(root, 'maps', 'README.txt')
part, size, z = 0, LIMIT, None
for rel, n in files:
    if size + n + 200 > LIMIT:
        if z: z.close(); print(f'  {zname}: {size / 1048576:.0f} MB', flush=True)
        part += 1; size = 0
        zname = os.path.join(outdir, f'{name}-part{part:02d}.zip')
        z = zipfile.ZipFile(zname, 'w', zipfile.ZIP_STORED, allowZip64=True)
        if os.path.exists(readme): z.write(readme, 'maps/README.txt')
    z.write(os.path.join(root, rel), rel.replace('\\', '/'))
    size += n + 100 + len(rel)
if z: z.close(); print(f'  {zname}: {size / 1048576:.0f} MB')
print(f'{part} zip parts, {len(files)} tiles')
