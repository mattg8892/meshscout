// Coverage heatmap drawn as map tiles, so it stays sharp at every zoom.
// Each tile samples a 64x64 grid with inverse-distance weighting over the
// points near it, then gets smoothed up to 256px.

import L from 'leaflet';
import { pointValue } from './db.js';

// Coverage palettes, weakest to strongest. `dead` colors the dot for a ping nobody heard.
const P = (name, dead, cols, at = [0, 0.3, 0.5, 0.72, 1]) => ({ name, dead, stops: cols.map((c, i) => [at[i], c]) });
export const PALETTES = {
  classic: P('Meshscout', '#e8452c', [[75, 42, 140], [176, 71, 155], [240, 138, 93], [247, 228, 99], [143, 227, 107]]),
  traffic: P('Traffic', '#c4162a', [[120, 14, 30], [220, 50, 40], [245, 150, 40], [245, 225, 70], [60, 210, 95]]),
  radar: P('Radar', '#3a6fd8', [[40, 90, 200], [40, 185, 90], [240, 220, 50], [245, 130, 40], [230, 35, 50]]),
  thermal: P('Thermal', '#5b2bb8', [[25, 12, 70], [125, 25, 165], [230, 60, 70], [250, 170, 40], [255, 248, 205]]),
  ocean: P('Ocean', '#5560d6', [[35, 35, 100], [40, 95, 185], [35, 170, 210], [90, 220, 200], [205, 255, 240]]),
  viridis: P('Viridis', '#8a3aa8', [[68, 1, 84], [59, 82, 139], [33, 145, 140], [94, 201, 98], [253, 231, 37]]),
  mono: P('Mono', '#64656b', [[50, 58, 96], [100, 110, 150], [160, 168, 200], [210, 215, 235], [255, 255, 255]]),
};
let STOPS = PALETTES.classic.stops, DEAD = PALETTES.classic.dead;
export function setPalette(key) { const p = PALETTES[key] || PALETTES.classic; STOPS = p.stops; DEAD = p.dead; }
export const deadColor = () => DEAD;
export const paletteCss = key => { const p = PALETTES[key] || PALETTES.classic; return `linear-gradient(90deg, ${p.stops.map(([t, c]) => `rgb(${c.join(',')}) ${t * 100}%`).join(', ')})`; };
export function ramp(t) {
  t = Math.max(0, Math.min(1, t));
  for (let i = 1; i < STOPS.length; i++) {
    const [b, cb] = STOPS[i];
    if (t <= b) {
      const [a, ca] = STOPS[i - 1];
      const f = (t - a) / (b - a);
      return ca.map((v, j) => v + (cb[j] - v) * f);
    }
  }
  return STOPS[STOPS.length - 1][1];
}
export const snrToT = v => (v + 14) / 26; // -14 dB = dead, +12 dB = strong
export const rampCss = v => { const c = ramp(snrToT(v)).map(Math.round); return `rgb(${c[0]},${c[1]},${c[2]})`; };

export const HeatLayer = L.GridLayer.extend({
  options: { tileSize: 256, opacity: 0.85, radiusM: 800, updateWhenZooming: false, keepBuffer: 2 },

  // joinM: back-to-back pings from the same drive closer than this are joined
  // along the road between them, so the coverage reads as one band instead of
  // beads. Only along the path you drove, never sideways. 0 = off.
  setPoints(points, joinM = 0) {
    this._pts = points.map(p => ({ lat: p.lat, lon: p.lon, v: pointValue(p) })).filter(p => p.v !== null && isFinite(p.lat));
    const segs = [];
    if (joinM > 0) {
      const tx = points.filter(p => p.kind !== 'rx' && p.session && pointValue(p) !== null).sort((a, b) => (a.session < b.session ? -1 : a.session > b.session ? 1 : a.t - b.t));
      for (let i = 1; i < tx.length; i++) {
        const a = tx[i - 1], b = tx[i];
        if (a.session !== b.session || b.t - a.t > 6 * 60000) continue;
        const d = Math.hypot((a.lat - b.lat) * 110540, (a.lon - b.lon) * 111320 * Math.cos(a.lat * Math.PI / 180));
        if (d < 1 || d > joinM) continue;
        segs.push({ a, b, va: pointValue(a), vb: pointValue(b) });
      }
    }
    this._segs = segs;
    this.redraw();
  },

  setRadius(m) { this.options.radiusM = m; this.redraw(); },

  createTile(coords) {
    const size = this.getTileSize();
    const tile = document.createElement('canvas');
    tile.width = size.x; tile.height = size.y;
    const pts = this._pts || [];
    if (!pts.length || !this._map) return tile;

    const z = coords.z;
    const map = this._map;
    const ox = coords.x * size.x, oy = coords.y * size.y;
    const nw = map.unproject([ox, oy], z), se = map.unproject([ox + size.x, oy + size.y], z);
    const midLat = (nw.lat + se.lat) / 2;
    const mpp = 156543.03392 * Math.cos(midLat * Math.PI / 180) / Math.pow(2, z);
    const real = this.options.radiusM / mpp; // true radius in tile pixels: coverage stays to scale at every zoom
    const R = Math.max(real, 6), thin = real < 24;
    const boost = thin ? 2.6 : 1.5; // zoomed out: keep thin trails bright instead of faint
    const padLat = (R + 10 * size.x / 64) * mpp / 111320, padLon = padLat / Math.cos(midLat * Math.PI / 180);

    const near = [];
    for (const p of pts) {
      if (p.lat > nw.lat + padLat || p.lat < se.lat - padLat || p.lon < nw.lon - padLon || p.lon > se.lon + padLon) continue;
      const pp = map.project([p.lat, p.lon], z);
      near.push([pp.x - ox, pp.y - oy, p.v]);
    }
    // joined stretches between pings: [ax, ay, bx, by, va, vb]
    const nearS = [];
    for (const sg of this._segs || []) {
      const la1 = Math.max(sg.a.lat, sg.b.lat), la0 = Math.min(sg.a.lat, sg.b.lat), lo1 = Math.max(sg.a.lon, sg.b.lon), lo0 = Math.min(sg.a.lon, sg.b.lon);
      if (la0 > nw.lat + padLat || la1 < se.lat - padLat || lo1 < nw.lon - padLon || lo0 > se.lon + padLon) continue;
      const pa = map.project([sg.a.lat, sg.a.lon], z), pb = map.project([sg.b.lat, sg.b.lon], z);
      nearS.push([pa.x - ox, pa.y - oy, pb.x - ox, pb.y - oy, sg.va, sg.vb]);
    }
    if (!near.length && !nearS.length) return tile;

    // Sample a grid that runs past the tile edges, blur it, then crop: the blur
    // softens blotches and edges without leaving seams between tiles.
    const N = 64, PAD = 10, M = N + PAD * 2, step = size.x / N, R2 = R * R, soft = (R * 0.22) ** 2;
    const small = document.createElement('canvas');
    small.width = M; small.height = M;
    const sctx = small.getContext('2d');
    const img = sctx.createImageData(M, M);
    for (let j = 0; j < M; j++) {
      const y = (j - PAD + 0.5) * step;
      for (let i = 0; i < M; i++) {
        const x = (i - PAD + 0.5) * step;
        let sw = 0, sv = 0, dmin = Infinity;
        for (let k = 0; k < near.length; k++) {
          const q = near[k];
          const d2 = (x - q[0]) ** 2 + (y - q[1]) ** 2;
          if (d2 > R2) continue;
          const w = 1 / (d2 + soft);
          sw += w; sv += w * q[2];
          if (d2 < dmin) dmin = d2;
        }
        for (let k = 0; k < nearS.length; k++) {
          const q = nearS[k], vx = q[2] - q[0], vy = q[3] - q[1], L2 = vx * vx + vy * vy;
          const t = L2 ? Math.max(0, Math.min(1, ((x - q[0]) * vx + (y - q[1]) * vy) / L2)) : 0;
          const d2 = (x - q[0] - vx * t) ** 2 + (y - q[1] - vy * t) ** 2;
          if (d2 > R2) continue;
          const w = 1 / (d2 + soft);
          sw += w; sv += w * (q[4] + (q[5] - q[4]) * t);
          if (d2 < dmin) dmin = d2;
        }
        if (!sw) continue;
        const c = ramp(snrToT(sv / sw));
        const f = Math.max(0, 1 - Math.sqrt(dmin) / R), a = f * f * (3 - 2 * f); // smoothstep fade-out
        const o = (j * M + i) * 4, al = Math.round(240 * Math.min(1, a * boost)) / 255;
        img.data[o] = c[0] * al; img.data[o + 1] = c[1] * al; img.data[o + 2] = c[2] * al;
        img.data[o + 3] = al * 255;
      }
    }
    const br = thin ? 1 : 2; boxBlur(img.data, M, br); if (!thin) boxBlur(img.data, M, br); // soften blotches, cheap and in-place
    for (let o = 0; o < img.data.length; o += 4) { // back from premultiplied
      const al = img.data[o + 3]; if (!al) continue;
      img.data[o] = Math.min(255, img.data[o] * 255 / al); img.data[o + 1] = Math.min(255, img.data[o + 1] * 255 / al); img.data[o + 2] = Math.min(255, img.data[o + 2] * 255 / al);
    }
    sctx.putImageData(img, 0, 0);
    const ctx = tile.getContext('2d');
    ctx.imageSmoothingEnabled = true;
    ctx.imageSmoothingQuality = 'high';
    ctx.drawImage(small, PAD, PAD, N, N, 0, 0, size.x, size.y);
    small.width = small.height = 0; // free it now instead of waiting for GC
    return tile;
  },
});

// Separable box blur on RGBA bytes (premultiplied), radius r, size M x M.
function boxBlur(d, M, r) {
  const tmp = new Float32Array(M * 4), w = 2 * r + 1;
  for (let pass = 0; pass < 2; pass++) {
    for (let line = 0; line < M; line++) {
      const idx = k => pass === 0 ? (line * M + k) * 4 : (k * M + line) * 4;
      for (let c = 0; c < 4; c++) {
        let sum = 0;
        for (let k = -r; k <= r; k++) sum += d[idx(Math.min(M - 1, Math.max(0, k))) + c];
        for (let k = 0; k < M; k++) {
          tmp[k * 4 + c] = sum / w;
          sum += d[idx(Math.min(M - 1, k + r + 1)) + c] - d[idx(Math.max(0, k - r)) + c];
        }
      }
      for (let k = 0; k < M; k++) for (let c = 0; c < 4; c++) d[idx(k) + c] = tmp[k * 4 + c];
    }
  }
}
