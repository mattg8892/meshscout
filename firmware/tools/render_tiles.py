#!/usr/bin/env python3
"""Render MeshMap street-map tiles from OpenStreetMap extracts (.osm.pbf).

Output: <out>/maps/meshmap/<z>/<x>/<y>.png, 256x256 PNG tiles in the usual OSM layout,
dark style to match the MeshMap screens. Copy the "maps" folder to the root of the T-Deck's SD card.

  render_tiles.py OUT --pbf wisconsin.osm.pbf illinois.osm.pbf \
      --area "41.60,-88.70,45.75,-87.30:8-14" --area "42.45,-88.15,42.85,-87.75:15-16"

Map data (c) OpenStreetMap contributors, ODbL.
"""
import argparse, math, os, sys, time
import multiprocessing as mp

# ---------- style ----------
BG = (8, 22, 30)
WATER = (18, 46, 70)
WATER_LINE = (34, 78, 110)
GREEN = (14, 36, 30)
RAIL = (70, 70, 84)
LABEL, LABEL_STROKE = (230, 232, 236), (4, 12, 18)
STYLE_DIR = 'meshmap'
# light style (--light): paper background, blue water, soft greens, warm main roads
LIGHT = dict(BG=(242, 239, 232), WATER=(166, 204, 236), WATER_LINE=(132, 178, 222), GREEN=(206, 230, 196),
             RAIL=(150, 150, 162), LABEL=(36, 40, 48), LABEL_STROKE=(250, 250, 248),
             ROADS={'motorway': (236, 140, 60), 'trunk': (240, 176, 80), 'primary': (238, 200, 110),
                    'secondary': (196, 184, 150), 'tertiary': (178, 178, 172), 'residential': (196, 198, 200),
                    'service': (210, 210, 210), 'track': (184, 164, 132)})
ROADS = {   # class: (color, [width at z8..z16] in output pixels, min zoom)
    'motorway':    ((232, 146, 64),  [1.2, 1.4, 1.6, 2.0, 2.4, 3.0, 4.0, 5.5, 7.0], 8),
    'trunk':       ((226, 178, 82),  [1.0, 1.2, 1.4, 1.8, 2.2, 2.8, 3.6, 5.0, 6.5], 8),
    'primary':     ((214, 196, 110), [0.8, 1.0, 1.2, 1.5, 1.9, 2.4, 3.2, 4.4, 6.0], 9),
    'secondary':   ((176, 176, 150), [0.0, 0.7, 0.9, 1.1, 1.5, 2.0, 2.8, 3.8, 5.2], 10),
    'tertiary':    ((140, 146, 140), [0.0, 0.0, 0.6, 0.8, 1.1, 1.6, 2.3, 3.2, 4.4], 11),
    'residential': ((92, 108, 118),  [0.0, 0.0, 0.0, 0.0, 0.6, 0.9, 1.5, 2.4, 3.4], 12),
    'service':     ((66, 80, 90),    [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.8, 1.2, 1.8], 14),
    'track':       ((70, 66, 58),    [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.7, 1.0, 1.4], 14),
}
HW = {'motorway': 'motorway', 'motorway_link': 'motorway', 'trunk': 'trunk', 'trunk_link': 'trunk',
      'primary': 'primary', 'primary_link': 'primary', 'secondary': 'secondary', 'secondary_link': 'secondary',
      'tertiary': 'tertiary', 'tertiary_link': 'tertiary', 'unclassified': 'residential', 'residential': 'residential',
      'living_street': 'residential', 'service': 'service', 'track': 'track'}
PLACES = {'city': (8, 15), 'town': (10, 13), 'village': (12, 12), 'suburb': (13, 12), 'hamlet': (13, 11),
          'neighbourhood': (15, 11)}   # min zoom, font px
SS = 2   # supersampling for smooth lines

# ---------- tile math ----------
def lon2x(lon, z): return (lon + 180.0) / 360.0 * (1 << z)
def lat2y(lat, z):
    r = math.radians(lat)
    return (1.0 - math.log(math.tan(r) + 1.0 / math.cos(r)) / math.pi) / 2.0 * (1 << z)
def x2lon(x, z): return x / (1 << z) * 360.0 - 180.0
def y2lat(y, z): return math.degrees(math.atan(math.sinh(math.pi * (1 - 2 * y / (1 << z)))))

def tiles_for(area):
    (la0, lo0, la1, lo1), (z0, z1) = area
    for z in range(z0, z1 + 1):
        x0, x1 = int(lon2x(lo0, z)), int(lon2x(lo1, z))
        y0, y1 = int(lat2y(la1, z)), int(lat2y(la0, z))
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                yield (z, x, y)

def parse_area(s):
    box, zr = s.split(':')
    la0, lo0, la1, lo1 = [float(v) for v in box.split(',')]
    z0, z1 = [int(v) for v in zr.split('-')]
    return ((min(la0, la1), min(lo0, lo1), max(la0, la1), max(lo0, lo1)), (z0, z1))

# ---------- data ----------
G = {}   # filled before forking: layer -> (geoms, STRtree)
OPT = {'overview': False, 'classes': None, 'min_water': 0.0, 'skip_empty': False, 'ocean': None, 'extra_water': None, 'strategy': 'smart'}

def load(pbfs, bbox):
    import osmium, shapely, shapely.wkb
    from shapely.geometry import box as sbox
    la0, lo0, la1, lo1 = bbox
    clip = sbox(lo0, la0, lo1, la1)
    wkb = osmium.geom.WKBFactory()
    roads = {k: [] for k in ROADS}
    water, green, rivers, rail, places = [], [], [], [], []

    def inside(g):
        b = g.bounds
        return not (b[2] < lo0 or b[0] > lo1 or b[3] < la0 or b[1] > la1)

    class H(osmium.SimpleHandler):
        def way(self, w):
            t = w.tags
            hw = t.get('highway')
            kind = None
            if hw in HW: kind = 'road'
            elif t.get('waterway') in (('river',) if OPT['overview'] else ('river', 'canal')): kind = 'river'
            elif t.get('railway') == 'rail' and t.get('service') is None: kind = 'rail'
            if not kind: return
            try: g = shapely.wkb.loads(wkb.create_linestring(w), hex=True)
            except Exception: return
            if not inside(g): return
            if kind == 'road':
                c = HW[hw]
                if OPT['classes'] and c not in OPT['classes']: return
                roads[c].append(g)
            elif kind == 'river': rivers.append(g)
            else: rail.append(g)

        def area(self, a):
            t = a.tags
            isw = t.get('natural') == 'water' or t.get('waterway') == 'riverbank' or t.get('landuse') in ('reservoir', 'basin')
            if OPT['overview']:
                isg = t.get('boundary') == 'national_park' or t.get('leisure') == 'nature_reserve'
            else:
                isg = t.get('leisure') in ('park', 'nature_reserve', 'golf_course') or t.get('landuse') in ('forest', 'recreation_ground') or t.get('natural') == 'wood' or t.get('boundary') == 'national_park'
            if not (isw or isg): return
            try: g = shapely.wkb.loads(wkb.create_multipolygon(a), hex=True)
            except Exception: return
            if not inside(g): return
            if OPT['min_water'] and g.area < OPT['min_water']: return
            if not g.is_valid: g = g.buffer(0)
            if g.is_empty: return
            try: g = g.intersection(clip)
            except Exception: return
            if g.is_empty: return
            (water if isw else green).append(g)

        def node(self, n):
            p = n.tags.get('place')
            if p in PLACES and n.tags.get('name') and (not OPT['classes'] or p in ('city', 'town')):
                lo, la = n.location.lon, n.location.lat
                if lo0 <= lo <= lo1 and la0 <= la <= la1:
                    pop = 0
                    try: pop = int(n.tags.get('population', '0').replace(',', ''))
                    except ValueError: pass
                    places.append((lo, la, p, n.tags.get('name'), pop))

    if OPT['ocean']:   # sea: OSM coastline water polygons (osmdata.openstreetmap.de), cut to this area
        import shapefile, shapely.geometry
        t0 = time.time()
        with shapefile.Reader(OPT['ocean']) as r:
            for sh in r.iterShapes(bbox=(lo0, la0, lo1, la1)) if hasattr(r, 'iterShapes') else r.shapes(bbox=(lo0, la0, lo1, la1)):
                try:
                    g = shapely.geometry.shape(sh.__geo_interface__)
                    if not g.is_valid: g = g.buffer(0)
                    g = g.intersection(clip)
                    if not g.is_empty: water.append(g)
                except Exception: pass
        print(f'  ocean pieces in {time.time() - t0:.0f}s', flush=True)
    if OPT['extra_water']:   # big lakes saved by an earlier whole-country pass (complete even when cut into squares)
        import pickle
        for wk in pickle.load(open(OPT['extra_water'], 'rb')):
            g = shapely.wkb.loads(wk)
            if inside(g):
                g = g.intersection(clip)
                if not g.is_empty: water.append(g)
    for f in pbfs:
        t0 = time.time()
        H().apply_file(f, locations=True, idx='flex_mem')
        print(f'  read {f} in {time.time() - t0:.0f}s', flush=True)
    print('  roads:', {k: len(v) for k, v in roads.items()}, 'water', len(water), 'green', len(green),
          'rivers', len(rivers), 'rail', len(rail), 'places', len(places), flush=True)
    return roads, water, green, rivers, rail, places

def index(roads, water, green, rivers, rail):
    import shapely
    from shapely.strtree import STRtree
    def layer(name, geoms, simplify=None):
        if simplify:
            geoms = [g.simplify(simplify, preserve_topology=False) for g in geoms]
            geoms = [g for g in geoms if not g.is_empty]
        G[name] = (geoms, STRtree(geoms) if geoms else None)
    for lo, tol in (('', None), ('lo_', 0.0008)):   # lo_ = simplified copies for zoom <= 11
        layer(lo + 'water', water, tol); layer(lo + 'green', green, tol)
        layer(lo + 'rivers', rivers, tol); layer(lo + 'rail', rail, tol)
        for k, v in roads.items(): layer(lo + 'road_' + k, v, tol)

def query(name, bounds):
    geoms, tree = G.get(name, ([], None))
    if tree is None: return []
    from shapely.geometry import box as sbox
    return [geoms[i] for i in tree.query(sbox(*bounds))]

# ---------- drawing ----------
FONTS = {}
def font(px):
    from PIL import ImageFont
    if px not in FONTS:
        for f in ('DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'):
            try: FONTS[px] = ImageFont.truetype(f, px); break
            except OSError: continue
        else: FONTS[px] = ImageFont.load_default()
    return FONTS[px]

def render(task):
    z, x, y, out = task
    from PIL import Image, ImageDraw
    S = 256 * SS
    west, east = x2lon(x, z), x2lon(x + 1, z)
    north, south = y2lat(y, z), y2lat(y + 1, z)
    mx = (east - west) * 0.06; my = (north - south) * 0.06
    qb = (west - mx, south - my, east + mx, north + my)
    def P(lon, lat):
        return ((lon2x(lon, z) - x) * S, (lat2y(lat, z) - y) * S)
    im = Image.new('RGB', (S, S), BG)
    d = ImageDraw.Draw(im)
    pre = 'lo_' if z <= 11 else ''

    def polys(name, col):
        for g in query(pre + name, qb):
            for p in getattr(g, 'geoms', [g]):
                if p.geom_type != 'Polygon': continue
                ext = [P(*c) for c in p.exterior.coords]
                if len(ext) >= 3: d.polygon(ext, fill=col)
                for h in p.interiors:
                    hc = [P(*c) for c in h.coords]
                    if len(hc) >= 3: d.polygon(hc, fill=BG)
    def lines(name, col, w):
        if w <= 0: return
        wpx = max(1, int(round(w * SS)))
        for g in query(pre + name, qb):
            for l in getattr(g, 'geoms', [g]):
                if l.geom_type != 'LineString': continue
                pts = [P(*c) for c in l.coords]
                if len(pts) >= 2: d.line(pts, fill=col, width=wpx, joint='curve')

    zi = min(max(z - 8, 0), 8)
    if z >= 10: polys('green', GREEN)
    polys('water', WATER)
    if z >= 10: lines('rivers', WATER_LINE, 0.8 if z < 13 else 1.6)
    if z >= 11: lines('rail', RAIL, 0.8 if z < 14 else 1.2)
    for k in ('track', 'service', 'residential', 'tertiary', 'secondary', 'primary', 'trunk', 'motorway'):
        col, widths, zmin = ROADS[k]
        if z >= zmin: lines('road_' + k, col, widths[zi])
    if SS > 1: im = im.resize((256, 256), Image.LANCZOS)

    # place names, drawn sharp at final size; places just outside the tile still draw their part
    d = ImageDraw.Draw(im)
    pm = (east - west) * 0.5
    for lo, la, kind, name, pop in G['places']:
        zmin, px = PLACES[kind]
        if kind == 'town' and pop >= 30000: zmin, px = 9, 14
        if kind == 'city' and pop >= 500000: zmin, px = 8, 16
        if z < zmin or not (west - pm <= lo <= east + pm and south - pm * 0.7 <= la <= north + pm * 0.7): continue
        if z >= 14: px += 1
        px = max(9, px - max(0, 14 - z))   # smaller as you zoom out, so towns don't crowd each other (never gone)
        fx, fy = (lon2x(lo, z) - x) * 256, (lat2y(la, z) - y) * 256
        f = font(px)
        tw = d.textlength(name, font=f)
        d.text((fx - tw / 2, fy - px / 2), name, font=f, fill=LABEL, stroke_width=2, stroke_fill=LABEL_STROKE)

    q = im.quantize(colors=48, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    if OPT['skip_empty']:
        cols = im.getcolors(4)   # None if more than 4 colors
        if cols is not None and len(cols) == 1 and (cols[0][1] == BG or z > 10):
            return 0          # empty land, or open water past zoom 10: the device stretches a parent tile
    os.makedirs(os.path.dirname(out), exist_ok=True)
    q.save(out, optimize=False)
    return 1

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--pbf', nargs='+', default=[])
    ap.add_argument('--area', action='append', required=True, help='lat0,lon0,lat1,lon1:zmin-zmax')
    ap.add_argument('--count', action='store_true', help='only count tiles')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 2)
    ap.add_argument('--overview', action='store_true', help='country-wide style: no small streets, forests or canals')
    ap.add_argument('--resume', action='store_true', help='skip tiles already on disk (pick up where a stopped run left off)')
    ap.add_argument('--streets', action='store_true', help='with --overview: keep every street (residential), a touch wider')
    ap.add_argument('--classes', help='only these road classes, e.g. motorway,trunk,primary')
    ap.add_argument('--min-water', type=float, default=0.0, help='skip lakes smaller than this (square degrees)')
    ap.add_argument('--ocean', help='water_polygons.shp from osmdata.openstreetmap.de')
    ap.add_argument('--skip-empty', action='store_true')
    ap.add_argument('--light', action='store_true', help='light style, written to maps/meshmap-light')
    ap.add_argument('--save-water', help='save the loaded lakes (and sea) to this file for later chunked passes')
    ap.add_argument('--extra-water', help='lakes saved with --save-water, added to every chunk')
    ap.add_argument('--batch', type=int, default=12, help='chunks cut per pass over the big file')
    ap.add_argument('--chunk', type=float, default=0, help='work in squares this many degrees wide (big areas)')
    ap.add_argument('--pad', type=float, default=0.4, help='extra data around each chunk, degrees')
    a = ap.parse_args()
    OPT.update(overview=a.overview, classes=set(a.classes.split(',')) if a.classes else None,
               min_water=a.min_water, skip_empty=a.skip_empty, ocean=a.ocean, extra_water=a.extra_water)
    if a.light:
        global BG, WATER, WATER_LINE, GREEN, RAIL, LABEL, LABEL_STROKE, STYLE_DIR
        BG, WATER, WATER_LINE, GREEN, RAIL = LIGHT['BG'], LIGHT['WATER'], LIGHT['WATER_LINE'], LIGHT['GREEN'], LIGHT['RAIL']
        LABEL, LABEL_STROKE, STYLE_DIR = LIGHT['LABEL'], LIGHT['LABEL_STROKE'], 'meshmap-light'
        for k, c in LIGHT['ROADS'].items(): ROADS[k] = (c, ROADS[k][1], ROADS[k][2])
    if a.overview:
        for k in (('service', 'track') if a.streets else ('residential', 'service', 'track')): ROADS[k] = (ROADS[k][0], ROADS[k][1], 99)
    if a.streets:   # z12-13 is the most detailed level here (the radio stretches it): make side streets show up
        w = list(ROADS['residential'][1]); w[4], w[5] = 0.8, 1.2; ROADS['residential'] = (ROADS['residential'][0], w, 12)
    areas = [parse_area(s) for s in a.area]
    tiles = sorted(set(t for ar in areas for t in tiles_for(ar)))
    per = {}
    for t in tiles: per[t[0]] = per.get(t[0], 0) + 1
    print('tiles:', len(tiles), per, flush=True)
    if a.count: return
    base = os.path.join(a.out, 'maps', STYLE_DIR)
    if a.resume:
        before = len(tiles)
        tiles = [t for t in tiles if not os.path.exists(os.path.join(base, str(t[0]), str(t[1]), f'{t[2]}.png'))]
        print(f'resume: {before - len(tiles)} tiles already done, {len(tiles)} to go', flush=True)
    def run(tlist, bbox, pbfs):
        G.clear()
        roads, water, green, rivers, rail, places = load(pbfs, bbox)
        if a.save_water:
            import pickle
            pickle.dump([g.wkb for g in water], open(a.save_water, 'wb'))
            print(f'  saved {len(water)} water areas to {a.save_water}', flush=True)
        index(roads, water, green, rivers, rail)
        G['places'] = sorted(places, key=lambda p: -p[4])
        tasks = [(z, x, y, os.path.join(base, str(z), str(x), f'{y}.png')) for z, x, y in tlist]
        t0 = time.time(); done = wrote = 0
        # fork so the workers share the loaded map data (Python 3.14 defaults to forkserver)
        with mp.get_context('fork').Pool(a.jobs) as pool:
            for r in pool.imap_unordered(render, tasks, chunksize=32):
                done += 1; wrote += r
                if done % 5000 == 0: print(f'  {done}/{len(tasks)} tiles, {time.time() - t0:.0f}s', flush=True)
        print(f'  rendered {done}, wrote {wrote} tiles in {time.time() - t0:.0f}s', flush=True)
        return wrote

    la0 = min(ar[0][0] for ar in areas); lo0 = min(ar[0][1] for ar in areas)
    la1 = max(ar[0][2] for ar in areas); lo1 = max(ar[0][3] for ar in areas)
    total = 0
    if not a.chunk:
        total = run(tiles, (la0 - 0.05, lo0 - 0.05, la1 + 0.05, lo1 + 0.05), a.pbf)
    else:
        import subprocess, tempfile
        # each tile goes to the chunk holding its center; each chunk loads its own data plus a margin
        chunks = {}
        for z, x, y in tiles:
            clo = x2lon(x + 0.5, z); cla = y2lat(y + 0.5, z)
            key = (math.floor(cla / a.chunk), math.floor(clo / a.chunk))
            chunks.setdefault(key, []).append((z, x, y))
        print(f'{len(chunks)} chunks', flush=True)
        import json
        tmp = tempfile.mkdtemp()
        items = sorted(chunks.items())
        def bbox_of(ci, cj):
            cla0, clo0 = ci * a.chunk, cj * a.chunk
            return (cla0 - a.pad, clo0 - a.pad, cla0 + a.chunk + a.pad, clo0 + a.chunk + a.pad)
        # cut every chunk's data in as few passes over the big file as possible (osmium: many extracts per run)
        for b0 in range(0, len(items), a.batch):
            cfg = {'directory': tmp, 'extracts': [
                {'output': f'c_{ci}_{cj}.osm.pbf', 'bbox': [bbox_of(ci, cj)[1], bbox_of(ci, cj)[0], bbox_of(ci, cj)[3], bbox_of(ci, cj)[2]]}
                for (ci, cj), _ in items[b0:b0 + a.batch]]}
            cf = os.path.join(tmp, 'cfg.json'); json.dump(cfg, open(cf, 'w'))
            t0 = time.time()
            subprocess.run(['osmium', 'extract', '-c', cf, '--strategy=' + ('complete_ways' if a.extra_water else 'smart'), '--overwrite'] + a.pbf, check=True)
            print(f'cut {len(cfg["extracts"])} chunks in {time.time() - t0:.0f}s', flush=True)
        for n, ((ci, cj), tl) in enumerate(items):
            bb = bbox_of(ci, cj)
            part = os.path.join(tmp, f'c_{ci}_{cj}.osm.pbf')
            print(f'chunk {n + 1}/{len(items)} lat {ci * a.chunk} lon {cj * a.chunk}: {len(tl)} tiles', flush=True)
            total += run(tl, bb, [part])
            os.remove(part)
    print(f'done: wrote {total} tiles', flush=True)

if __name__ == '__main__':
    main()
