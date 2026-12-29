import L from './lglobal.js';
import 'leaflet-rotate';   // lets the map turn with the phone's compass (🧭)
import { Capacitor, registerPlugin, CapacitorHttp } from '@capacitor/core';
import { KeepAwake } from '@capacitor-community/keep-awake';
import { Filesystem, Directory, Encoding } from '@capacitor/filesystem';
import { Share } from '@capacitor/share';
import { LocalNotifications } from '@capacitor/local-notifications';
import { db, uid, exportAll, importJson, importMeshMapper, toKml, pointValue } from './db.js';
import { createHub } from './hub.js';
import { BleClient } from '@capacitor-community/bluetooth-le';
import { GUIDE } from './guide.js';
import { downloadAirports, airportCard, airportRow, LISTEN_INTRO, LISTEN_FIXED } from './listen.js';
import { plantsHtml, REGIONS as PLANT_REGIONS, regionFor } from './plants.js';
import { downloadHam, hamCard, hamRow, EMERGENCY_HTML, band as hamBand, isDigital as hamDigital, dist as hamDist } from './ham.js';
import { HeatLayer, rampCss, PALETTES, setPalette, paletteCss, deadColor } from './heat.js';
import { createLive } from './live.js';
import { createWaterfall } from './waterfall.js';
import { renderMap } from './widgets.js';
import qrcode from 'qrcode-generator';
import { App as CapApp } from '@capacitor/app';
import { Clipboard } from '@capacitor/clipboard';

const BackgroundGeolocation = registerPlugin('BackgroundGeolocation');
const Native = registerPlugin('MeshMapNative');
const native = Capacitor.isNativePlatform();
const $ = s => document.querySelector(s);
const $$ = s => [...document.querySelectorAll(s)];
const esc = s => String(s ?? '').replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const FT = 3.28084;

// Public CoreScope servers run by local meshes (list from MESHtop, checked Dec 2026).
const REGIONS = [
  { url: 'https://corescope.chicagolandmesh.org', name: 'Chicagoland', area: 'Chicago, IL · SE Wisconsin', us: true },
  { url: 'https://corescope.timmins.net', name: 'Michigan', area: 'Detroit, Grand Rapids, Flint, Saginaw', us: true },
  { url: 'https://corescope.mspmesh.org', name: 'MSP Mesh', area: 'Minneapolis–St. Paul, MN', us: true },
  { url: 'https://mqtt.nodakmesh.org', name: 'NodakMesh', area: 'North Dakota', us: true },
  { url: 'https://analyzer.nashme.sh', name: 'NashMesh', area: 'Nashville, TN', us: true },
  { url: 'https://analyzer.mc.flmesh.us', name: 'Florida Mesh', area: 'Florida', us: true },
  { url: 'https://analyzer.cascadiamesh.org', name: 'CascadiaMesh', area: 'Pacific Northwest: Portland, Eugene', us: true },
  { url: 'https://analyzer.meshcore.cz', name: 'MeshCore CZ', area: 'Czech Republic' },
  { url: 'https://corescope.mayomesh.net', name: 'Mayo Mesh', area: 'Ireland, Scotland, Isle of Man' },
  { url: 'https://corescope.meshrheinland.de', name: 'Mesh Rheinland', area: 'Germany: Cologne, Düsseldorf, Ruhr' },
  { url: 'https://core.eastmesh.au', name: 'EastMesh', area: 'East Coast Australia' },
];
const regionName = u => { const r = REGIONS.find(x => x.url === String(u).replace(/\/+$/, '')); return r ? r.name : String(u).replace(/^https?:\/\//, '').split('/')[0]; };

// ================= state =================
const DEFAULTS = {
  pingEvery: 30, minMoveFt: 500, listenSec: 8, heatMi: 0.5, joinMi: 1, palette: 'classic', heatOpacity: 0.85,
  keepAwake: true, logRx: true, autoReconnect: true, notify: true, txPower: null, syncLoc: false, discovery: true, onlineLookup: true, liveSource: 'both', leaveOnRadio: false, newestWins: false, spotKeep: 4, spotFt: 500, triangulate: true, shotZoom: true, mtTarget: null, scopeUrls: ['https://corescope.chicagolandmesh.org'], quietHours: 6,
  base: 'dark', show: { heat: true, tx: true, rx: false, reps: true, est: true, people: true, hills: false, ham: false }, scope: 'all',
};
const S = {
  settings: { ...DEFAULTS },
  points: [], reps: new Map(), sessions: [],
  messages: [], msgByKey: new Map(), routeBuf: new Map(),
  channels: [], contacts: [],
  mapping: false, session: null, viewSession: null,
  fix: null, lastPingAt: 0, lastPingPos: null, lastRxAt: 0, pinging: false,
  follow: true, watcher: null, watcherBg: false,
  radioName: null, savedDevice: null, secretHex: null, reconnectTimer: null,
  tab: 'dash', conv: null,
  feed: [], heard: new Map(), snrHist: [], noiseHist: [], stats: {}, pktTimes: [],
};
const radio = createHub();

// ================= network mode =================
// The whole app shows one network at a time: MeshCore or Meshtastic.
// It follows whichever radio you connect, and you can flip it by hand.
S.net = 'meshcore';
const NET_NAME = { meshcore: 'MeshCore', meshtastic: 'Meshtastic' };
const netOfId = id => String(id || '').startsWith('mt:') || String(id || '').includes('MT/') ? 'meshtastic' : 'meshcore';
const inNet = {
  conv: c => netOfId(c) === S.net,
  contact: c => (c.net || 'meshcore') === S.net,
  rep: r => netOfId(r.id) === S.net,
  point: p => (p.net || 'meshcore') === S.net,
  session: x => (x.net || 'meshcore') === S.net,
  msg: m => netOfId(m.conv) === S.net,
  pkt: p => (p.net === 'mt' ? 'meshtastic' : 'meshcore') === S.net,
};


// ================= helpers =================
const meters = (a, b) => {
  const r = Math.PI / 180, x = Math.sin((b.lat - a.lat) * r / 2) ** 2 + Math.cos(a.lat * r) * Math.cos(b.lat * r) * Math.sin((b.lon - a.lon) * r / 2) ** 2;
  return 2 * 6371000 * Math.asin(Math.sqrt(x));
};
const fmtDist = m => m * FT < 1000 ? Math.round(m * FT) + ' ft' : (m / 1609.34).toFixed(2) + ' mi';
const fmtTime = t => new Date(t).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
const fmtTimeS = t => new Date(t).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false });
const fmtDate = t => new Date(t).toLocaleDateString([], { month: 'short', day: 'numeric', year: 'numeric' });
const ago = t => { const s = Math.round((Date.now() - t) / 1000); return s < 60 ? s + 's' : s < 3600 ? Math.round(s / 60) + 'm' : Math.round(s / 3600) + 'h'; };
let toastT;
function toast(msg, ms = 2800) {
  const el = $('#toast'); el.textContent = msg; el.classList.add('show');
  clearTimeout(toastT); toastT = setTimeout(() => el.classList.remove('show'), ms);
}
const saveSettings = () => db.setMeta('settings', S.settings);
const fixFresh = () => S.fix && Date.now() - S.fix.t < 20000 && S.fix.acc < 150;

function findRep(idHex) {
  if (!idHex) return null;
  idHex = String(idHex).toLowerCase();
  const c = [];
  for (const r of S.reps.values()) {
    if (r.hidden) continue;
    const rid = String(r.id).toLowerCase();
    if (rid === idHex) return r;
    if (rid.startsWith(idHex) || idHex.startsWith(rid)) c.push(r);
  }
  if (c.length < 2) return c[0] || null;
  // Short IDs collide (only 256 one-byte IDs). Pick the likeliest one: a
  // repeater your own radio has heard, then the nearest to you, then the newest.
  const here = S.fix || (map && { lat: map.getCenter().lat, lon: map.getCenter().lng });
  const mine = r => { for (const k of radio.contacts.keys()) if (k.startsWith(String(r.id).toLowerCase()) || String(r.id).toLowerCase().startsWith(k)) return 1; return 0; };
  const dist = r => here && r.lat != null ? meters(here, r) : 9e9;
  c.sort((a, b) => (mine(b) - mine(a)) || (dist(a) - dist(b)) || ((b.seen || 0) - (a.seen || 0)));
  return c[0];
}
// ---------- repeater location guesses (triangulation) ----------
// For repeaters nobody has published a location for. Each ping a repeater heard
// (and each packet we heard it repeat) gives a rough distance from SNR: strong =
// close, weak = far. We solve for the spot that best fits all those distances and
// report how far off it might be. LoRa signal vs distance is noisy, so this is a
// guess that firms up as you drive past from more sides.
const SNR_REF = 10, D_REF = 500, PL_N = 2.2; // ~500 m at +10 dB, path-loss exponent
const snrToMeters = snr => D_REF * Math.pow(10, (SNR_REF - Math.max(-20, Math.min(15, snr))) / (10 * PL_N));
const estCache = { n: -1, map: new Map() };
function estimateRep(id) {
  if (!id || !S.settings.triangulate) return null;
  if (estCache.n !== S.points.length) { estCache.n = S.points.length; estCache.map.clear(); }
  if (estCache.map.has(id)) return estCache.map.get(id);
  const e = solveRep(id); estCache.map.set(id, e); return e;
}
function solveRep(id) {
  const obs = [];
  const match = h => h && h.length >= 2 && (h.startsWith(id) || id.startsWith(h));
  for (const p of S.points) {
    if (!inNet.point(p)) continue;
    for (const h of (p.heard || [])) if (match(h.full || h.first)) { const snr = h.snrUs != null ? (h.snr + h.snrUs) / 2 : h.snr; if (isFinite(snr)) obs.push({ lat: p.lat, lon: p.lon, snr }); }
    if (p.kind === 'rx' && p.lastHop && p.lastHop.length >= 4 && match(p.lastHop) && isFinite(p.snr)) obs.push({ lat: p.lat, lon: p.lon, snr: p.snr });
  }
  // merge readings taken at nearly the same spot
  const spots = [];
  for (const o of obs) { const q = spots.find(x => meters(x, o) < 120); if (q) { q.snr = Math.max(q.snr, o.snr); } else spots.push({ ...o }); }
  if (spots.length < 3) return null;
  const lat0 = spots[0].lat, lon0 = spots[0].lon, kx = Math.cos(lat0 * Math.PI / 180) * 111320, ky = 110540;
  const P = spots.map(o => ({ x: (o.lon - lon0) * kx, y: (o.lat - lat0) * ky, d: snrToMeters(o.snr) }));
  const span = Math.max(...P.map(a => Math.max(...P.map(b => Math.hypot(a.x - b.x, a.y - b.y)))));
  if (span < 300) return null;
  // weighted centroid as a start, and how "line-like" the drive was (PCA)
  let sw = 0, cx = 0, cy = 0;
  for (const q of P) { const w = 1 / q.d; sw += w; cx += q.x * w; cy += q.y * w; }
  cx /= sw; cy /= sw;
  let sxx = 0, syy = 0, sxy = 0;
  for (const q of P) { sxx += (q.x - cx) ** 2; syy += (q.y - cy) ** 2; sxy += (q.x - cx) * (q.y - cy); }
  const tr = sxx + syy, det = sxx * syy - sxy * sxy, l1 = tr / 2 + Math.sqrt(Math.max(0, tr * tr / 4 - det)), l2 = tr / 2 - Math.sqrt(Math.max(0, tr * tr / 4 - det));
  const lineLike = l2 / Math.max(1, l1) < 0.03;
  const cost = (x, y) => { let c = 0; for (const q of P) { const r = Math.hypot(x - q.x, y - q.y) - q.d; c += r * r / q.d; } return c; };
  // coarse-to-fine grid search around the start
  let bx = cx, by = cy, bc = cost(cx, cy), R = Math.max(2000, Math.max(...P.map(q => q.d)) * 1.5);
  for (let it = 0; it < 7; it++, R /= 3) {
    const step = R / 6; let nx = bx, ny = by;
    for (let i = -6; i <= 6; i++) for (let j = -6; j <= 6; j++) { const x = bx + i * step, y = by + j * step, c = cost(x, y); if (c < bc) { bc = c; nx = x; ny = y; } }
    bx = nx; by = ny;
  }
  // a straight drive can't tell which side of the road it's on: stay on the route then
  if (lineLike) { const ax = sxx >= syy ? 1 : sxy / Math.max(1e-9, l1 - syy), ay = sxx >= syy ? sxy / Math.max(1e-9, l1 - sxx) : 1, n = Math.hypot(ax, ay) || 1; const t = ((bx - cx) * ax + (by - cy) * ay) / (n * n); bx = cx + ax * t; by = cy + ay * t; }
  let rss = 0; for (const q of P) rss += (Math.hypot(bx - q.x, by - q.y) - q.d) ** 2;
  const radius = Math.min(8000, Math.max(300, Math.sqrt(rss / P.length) * 1.5 + (lineLike ? 800 : 0) + 2000 / Math.sqrt(P.length)));
  return { lat: lat0 + by / ky, lon: lon0 + bx / kx, n: P.length, radius, lineLike, est: true };
}
const repName = id => { const r = findRep(id); return r && r.name ? r.name : null; };
const repLabel = id => { const n = repName(id); return n ? `${id} (${n})` : id; };
const snrColor = v => v == null ? '#9da0a8' : rampCss(v);
const HEARD_GREEN = '#35d46a'; // heard pings are always green, whatever the palette
const pointColor = p => {
  if (p.kind === 'rx') return '#a07cff';
  if (p.kind === 'disc') return p.heard && p.heard.length ? '#4fc1c6' : '#9da0a8';
  return p.heard && p.heard.length ? HEARD_GREEN : deadColor();
};
const contactByName = name => name ? S.contacts.find(c => c.name === name) : null;
const contactById = id => S.contacts.find(c => c.id === id);
function spark(arr, lo, hi, color) {
  if (arr.length < 2) return '<svg viewBox="0 0 100 22"></svg>';
  const n = arr.length, pts = arr.map((v, i) => `${(i / (n - 1) * 100).toFixed(1)},${(21 - (Math.max(lo, Math.min(hi, v)) - lo) / (hi - lo) * 20).toFixed(1)}`).join(' ');
  return `<svg viewBox="0 0 100 22" preserveAspectRatio="none"><polyline points="${pts}" fill="none" stroke="${color}" stroke-width="1.6" vector-effect="non-scaling-stroke"/></svg>`;
}
const battPct = mv => mv ? Math.max(0, Math.min(100, Math.round((mv - 3300) / (4150 - 3300) * 100))) : null;

// ================= maps =================
const E = 'https://server.arcgisonline.com/ArcGIS/rest/services/';
const EA = { maxZoom: 19, attribution: 'Esri, HERE, Garmin, OSM' };
const darkBase = () => L.layerGroup([
  L.tileLayer(E + 'Canvas/World_Dark_Gray_Base/MapServer/tile/{z}/{y}/{x}', { ...EA, maxNativeZoom: 16 }),
  L.tileLayer(E + 'Canvas/World_Dark_Gray_Reference/MapServer/tile/{z}/{y}/{x}', { ...EA, maxNativeZoom: 16, pane: 'labels' }),
]);

function makeMap(el, opts) {
  const m = L.map(el, { zoomControl: false, preferCanvas: true, ...opts }).setView([42.72, -87.85], 12);
  m.createPane('heat').style.zIndex = 350;
  m.createPane('labels').style.zIndex = 380;
  m.getPane('labels').style.pointerEvents = 'none';
  return m;
}
const map = makeMap('map', { rotate: true, rotateControl: false, touchRotate: false, bearing: 0 });
const mini = makeMap('miniMap', { dragging: false, touchZoom: false, scrollWheelZoom: false, doubleClickZoom: false, boxZoom: false, keyboard: false, attributionControl: false });

const bases = {
  dark: darkBase(),
  streets: L.tileLayer(E + 'World_Street_Map/MapServer/tile/{z}/{y}/{x}', EA),
  topo: L.tileLayer(E + 'World_Topo_Map/MapServer/tile/{z}/{y}/{x}', EA),
  sat: L.layerGroup([
    L.tileLayer(E + 'World_Imagery/MapServer/tile/{z}/{y}/{x}', EA),
    L.tileLayer(E + 'Reference/World_Transportation/MapServer/tile/{z}/{y}/{x}', { ...EA, opacity: 0.8, pane: 'labels' }),
    L.tileLayer(E + 'Reference/World_Boundaries_and_Places/MapServer/tile/{z}/{y}/{x}', { ...EA, pane: 'labels' }),
  ]),
};
darkBase().addTo(mini);
let baseLayer = null;
// Terrain shading you can lay over any map (Topo already has it built in)
map.createPane('hills'); map.getPane('hills').style.zIndex = 250; map.getPane('hills').style.pointerEvents = 'none';
const hills = {
  light: L.tileLayer(E + 'Elevation/World_Hillshade/MapServer/tile/{z}/{y}/{x}', { ...EA, pane: 'hills', opacity: 0.5, className: 'hillsLight' }),
  dark: L.tileLayer(E + 'Elevation/World_Hillshade_Dark/MapServer/tile/{z}/{y}/{x}', { ...EA, pane: 'hills', opacity: 0.55, className: 'hillsDark' }),
};
function applyHills() {
  for (const l of Object.values(hills)) map.removeLayer(l);
  if (!S.settings.show.hills || S.settings.base === 'topo') return;
  (S.settings.base === 'dark' ? hills.dark : hills.light).addTo(map);
}
function setBase(v) {
  if (baseLayer) map.removeLayer(baseLayer);
  baseLayer = bases[v] || bases.dark; baseLayer.addTo(map);
  S.settings.base = v;
  $$('#baseSeg button').forEach(b => b.classList.toggle('on', b.dataset.v === v));
  applyHills();
}

const heat = new HeatLayer({ pane: 'heat', radiusM: DEFAULTS.heatMi * 1609.34 });
const heatMini = new HeatLayer({ pane: 'heat', radiusM: DEFAULTS.heatMi * 1609.34, opacity: 0.75 }).addTo(mini);
const estLayer = L.layerGroup(), hamLayer = L.layerGroup();
const ptsLayer = L.layerGroup(), rxLayer = L.layerGroup(), repLayer = L.layerGroup(), contactLayer = L.layerGroup();
const repMini = L.layerGroup().addTo(mini);
const ringLayer = L.layerGroup().addTo(map), routeLayer = L.layerGroup().addTo(map), whereLayer = L.layerGroup().addTo(map);
const pulseMain = L.layerGroup().addTo(map), pulseMini = L.layerGroup().addTo(mini);
const trackLine = L.polyline([], { color: '#c6c9cf', weight: 2, opacity: 0.7 }).addTo(map);
const meIcon = () => L.divIcon({ className: '', html: '<div class="me"></div>', iconSize: [18, 18], iconAnchor: [9, 9] });
const meMarker = L.marker([0, 0], { icon: meIcon(), interactive: false });
const meMini = L.marker([0, 0], { icon: meIcon(), interactive: false });
const accCircle = L.circle([0, 0], { radius: 10, color: '#3aa0ff', weight: 1, fillOpacity: 0.08, interactive: false });
const renderer = L.canvas({ padding: 0.3 });
const repMarkers = new Map(); // id -> [markers]

$('#miniWrap').onclick = () => showTab('map');

function visiblePoints() {
  const list = visiblePointsAll().filter(inNet.point);
  return S.settings.newestWins ? newestOnly(list) : list;
}
// A newer ping replaces older pings within this distance: if a repeater goes up
// where you used to get nothing, the dead spots turn into coverage instead of
// the new result being stacked on top of the old one.
const REPLACE_M = 250; // pings from the same drive never replace each other
function replacesOld(p) {
  return S.points.some(q => q !== p && q.kind !== 'rx' && q.session !== p.session && q.t < p.t && Math.abs(q.lat - p.lat) < 0.003 && meters(q, p) < REPLACE_M);
}
function newestOnly(list) {
  const cell = REPLACE_M / 111320, grid = new Map(), out = [];
  const key = (a, b) => a + ',' + b;
  const pings = list.filter(p => p.kind !== 'rx').sort((a, b) => b.t - a.t);
  for (const p of pings) {
    const cx = Math.floor(p.lon * Math.cos(p.lat * Math.PI / 180) / cell), cy = Math.floor(p.lat / cell);
    let covered = false;
    for (let dx = -1; dx <= 1 && !covered; dx++) for (let dy = -1; dy <= 1 && !covered; dy++) {
      const g = grid.get(key(cx + dx, cy + dy));
      if (g) covered = g.some(q => q.session !== p.session && meters(q, p) < REPLACE_M);
    }
    if (covered) continue;
    out.push(p);
    const k = key(cx, cy); (grid.get(k) || grid.set(k, []).get(k)).push(p);
  }
  return out.concat(list.filter(p => p.kind === 'rx'));
}
// Keep at most spotKeep pings within spotFt of each other: a new ping deletes the oldest ones
// around it, so a spot you drive past every day doesn't pile up hundreds of pings.
async function thinAround(p) {
  const keep = S.settings.spotKeep || 0, R = (S.settings.spotFt || 500) / FT;
  if (!keep || p.kind === 'rx') return 0;
  const near = S.points.filter(q => q !== p && q.kind !== 'rx' && Math.abs(q.lat - p.lat) < R / 90000 && meters(q, p) < R).sort((a, b) => b.t - a.t);
  const drop = near.slice(Math.max(0, keep - 1));
  if (!drop.length) return 0;
  const ids = new Set(drop.map(q => q.id));
  S.points = S.points.filter(q => !ids.has(q.id));
  await Promise.all(drop.map(q => db.del('points', q.id)));
  return drop.length;
}
async function deletePing(id) {
  S.points = S.points.filter(q => q.id !== id);
  await db.del('points', id);
  map.closePopup(); drawPoints(); renderStats && renderStats();
  toast('Ping deleted');
}
// one-time tidy of pings saved before the limit existed: newest first, keep spotKeep per spot
async function thinAll() {
  const keep = S.settings.spotKeep || 0, R = (S.settings.spotFt || 500) / FT;
  if (!keep) return 0;
  const cell = R / 111320, grid = new Map(), drop = [];
  for (const p of S.points.filter(q => q.kind !== 'rx').sort((a, b) => b.t - a.t)) {
    const cx = Math.floor(p.lon * Math.cos(p.lat * Math.PI / 180) / cell), cy = Math.floor(p.lat / cell);
    let n = 0;
    for (let dx = -1; dx <= 1; dx++) for (let dy = -1; dy <= 1; dy++) for (const q of grid.get((cx + dx) + ',' + (cy + dy)) || []) if (meters(q, p) < R) n++;
    if (n >= keep) { drop.push(p); continue; }
    const k = cx + ',' + cy; (grid.get(k) || grid.set(k, []).get(k)).push(p);
  }
  if (!drop.length) return 0;
  const ids = new Set(drop.map(q => q.id));
  S.points = S.points.filter(q => !ids.has(q.id));
  for (const q of drop) await db.del('points', q.id);
  drawPoints(); renderStats && renderStats();
  return drop.length;
}
function visiblePointsAll() {
  if (S.settings.scope === 'session') {
    const first = S.sessions.find(inNet.session);
    const sid = S.viewSession || (S.session && S.session.id) || (first && first.id);
    return S.points.filter(p => p.session === sid);
  }
  return S.points;
}

function popupHtml(p) {
  const rows = [`<b>${p.kind === 'tx' ? 'Ping' : p.kind === 'rx' ? 'Heard traffic' : 'Discovery'}</b> <span class="dim">${fmtDate(p.t)} ${fmtTime(p.t)}</span>`];
  if (p.kind === 'rx') {
    rows.push(`From ${p.lastHop ? esc(repLabel(p.lastHop)) : 'a node directly'} at <b>${p.snr} dB</b>${p.rssi != null ? ` · ${p.rssi} dBm` : ''}`);
    if (p.ptype) rows.push(`<span class="dim">${esc(p.ptype)}${p.hops ? ` · ${p.hops} hop${p.hops > 1 ? 's' : ''}` : ''}</span>`);
  } else if (p.heard && p.heard.length) {
    for (const h of p.heard) {
      const r = findRep(h.first);
      const d = r && r.lat != null ? ` · ${fmtDist(meters(p, r))} away` : '';
      rows.push(`${esc(repLabel(h.first))} heard you · <b>${h.snr} dB</b>${h.snrUs != null ? ` · you heard it ${h.snrUs} dB` : ''}${h.via === 'disc' ? ' <span class="dim">(discovery)</span>' : ''}${h.hops > 1 ? ` <span class="dim">(${h.hops} hops)</span>` : ''}${d}`);
    }
  } else rows.push('<b style="color:#ff8f7e">No repeater heard this ping</b>');
  if (p.noise != null) rows.push(`<span class="dim">Noise floor ${p.noise} dBm</span>`);
  if (p.acc != null) rows.push(`<span class="dim">GPS ±${Math.round(p.acc * FT)} ft</span>`);
  rows.push(`<button class="popDel" data-delping="${p.id}">🗑 Delete this ping</button>`);
  return `<div class="pop">${rows.join('<br>')}</div>`;
}
document.addEventListener('click', e => {
  const b = e.target.closest('[data-delping]');
  if (b) { e.preventDefault(); deletePing(b.dataset.delping); }
});

// Dots shrink as you zoom out (full size from zoom 15 in) so a whole drive stays readable.
const ptScale = () => { const z = map.getZoom(); return Math.max(0.3, Math.min(1, 0.3 + (z - 9) * 0.117)); };
function addPointMarker(p) {
  const isRx = p.kind === 'rx', k = ptScale(), base = isRx ? 4 : 7;
  L.circleMarker([p.lat, p.lon], { renderer, base, radius: base * k, color: '#33363c', weight: k < 0.6 ? 0.6 : 1.5, fillColor: pointColor(p), fillOpacity: 1 })
    .bindPopup(() => popupHtml(p)).addTo(isRx ? rxLayer : ptsLayer);
}
map.on('zoomend', () => {
  const k = ptScale();
  for (const lg of [ptsLayer, rxLayer]) lg.eachLayer(m => { if (m.options.base) { m.setRadius(m.options.base * k); m.setStyle({ weight: k < 0.6 ? 0.6 : 1.5 }); } });
});
function heatPoints() { return visiblePoints().filter(p => p.kind !== 'rx' || S.settings.show.rx); }
function drawPoints() {
  ptsLayer.clearLayers(); rxLayer.clearLayers();
  for (const p of visiblePoints()) addPointMarker(p);
  heat.setPoints(heatPoints(), S.settings.joinMi * 1609.34);
  heatMini.setPoints(S.points.filter(p => p.kind !== 'rx' && inNet.point(p)), S.settings.joinMi * 1609.34);
}

const estSvg = '<svg width="24" height="22" viewBox="0 0 24 22"><path d="M12 2L22 20H2Z" fill="rgba(255,159,67,.25)" stroke="#ff9f43" stroke-width="2.2" stroke-dasharray="3.5 2.5"/><text x="12" y="17" text-anchor="middle" font-size="10" font-weight="700" fill="#ffcf99" font-family="sans-serif">?</text></svg>';
const repSvg = '<svg width="22" height="20" viewBox="0 0 22 20"><path d="M11 1L21 19H1Z" fill="#fff" stroke="#33363c" stroke-width="2"/></svg>';
function drawReps() {
  repLayer.clearLayers(); repMini.clearLayers(); repMarkers.clear();
  for (const r of S.reps.values()) {
    if (r.hidden || r.lat == null || r.lon == null || !inNet.rep(r)) continue;
    const icon = () => L.divIcon({ className: 'repIcon', html: repSvg, iconSize: [22, 20], iconAnchor: [11, 12] });
    const m1 = L.marker([r.lat, r.lon], { icon: icon() })
      .bindTooltip(esc(r.name ? (r.name.length > 22 ? r.name.slice(0, 21) + '…' : r.name) : r.id.slice(0, 6)), { permanent: true, direction: 'right', className: 'rlab', offset: [8, 0] })
      .bindPopup(() => {
        const n = S.points.filter(p => (p.heard || []).some(h => r.id.startsWith(h.first)) || (p.lastHop && r.id.startsWith(p.lastHop))).length;
        const h = [...S.heard.values()].find(x => r.id.startsWith(x.id));
        return `<div class="pop"><b>${esc(r.name || 'Repeater')}</b><br><span class="dim">${esc(r.id.slice(0, 12))}</span><br>On ${n} of your points${h ? `<br>Last heard ${ago(h.t)} ago at ${h.snr} dB` : ''}${S.fix ? `<br>${fmtDist(meters(S.fix, r))} from you` : ''}${pingBtn(r.id, r.name)}</div>`;
      })
      .on('popupopen', () => showRings(r)).addTo(repLayer);
    const m2 = L.marker([r.lat, r.lon], { icon: icon(), interactive: false }).addTo(repMini);
    repMarkers.set(r.id, [m1, m2]);
  }
  requestAnimationFrame(declutterReps);
  // repeaters you've hit but nobody published a location for: show a rough guess
  const unplaced = new Set();
  for (const p of S.points) if (inNet.point(p)) for (const h of (p.heard || [])) { const r = findRep(h.full || h.first); if (!r || r.lat == null) unplaced.add((r && r.id) || h.full || h.first); }
  estLayer.clearLayers();
  for (const id of unplaced) {
    const e = estimateRep(id); if (!e) continue;
    const pm = e.radius >= 800 ? (e.radius / 1609.34).toFixed(1) + ' mi' : Math.round(e.radius * FT / 50) * 50 + ' ft';
    L.marker([e.lat, e.lon], { icon: L.divIcon({ className: 'repIcon est', html: estSvg, iconSize: [24, 22], iconAnchor: [12, 13] }) })
      .bindTooltip('? ' + esc(id.slice(0, 6)), { permanent: true, direction: 'right', className: 'rlab est', offset: [10, 0] })
      .bindPopup(`<div class="pop"><b>Guessed spot · ${esc(id.slice(0, 6))}</b><br><span class="dim">Not an exact location. Nobody has published where this repeater is, so Meshscout worked it out from signal strength at ${e.n} spots you were heard. Could be off by about ${pm}${e.lineLike ? ', and it can\'t tell which side of your route it\'s on yet: drive past from another direction' : ''}. Moves as you collect more pings.</span>${pingBtn(id, '')}</div>`)
      .on('popupopen', () => { ringLayer.clearLayers(); L.circle([e.lat, e.lon], { radius: e.radius, color: '#ff9f43', weight: 1.5, dashArray: '5 6', fillColor: '#ff9f43', fillOpacity: 0.08, interactive: false }).addTo(ringLayer); })
      .addTo(estLayer);
  }
}
// Keep the map readable: no labels when zoomed out, and when zoomed in drop any
// label that would overlap one already drawn (repeaters you've heard win).
function declutterReps() {
  const z = map.getZoom(), el = map.getContainer();
  el.classList.toggle('zLow', z < 10); el.classList.toggle('zMid', z >= 10 && z < 12);
  if (z < 10) return;
  const heardT = id => { let t = 0; for (const h of S.heard.values()) if (id.startsWith(h.id)) t = Math.max(t, h.t || 1); return t; };
  const items = [];
  for (const [id, [m1]] of repMarkers) { const tt = m1.getTooltip && m1.getTooltip(); const e = tt && tt.getElement && tt.getElement(); if (e) items.push({ e, t: heardT(id) }); }
  items.sort((a, b) => b.t - a.t);
  const kept = [];
  for (const it of items) {
    it.e.style.visibility = '';
    const r = it.e.getBoundingClientRect();
    if (!r.width) continue;
    if (kept.some(k => r.left < k.right + 2 && r.right > k.left - 2 && r.top < k.bottom + 1 && r.bottom > k.top - 1)) it.e.style.visibility = 'hidden';
    else kept.push(r);
  }
}
map.on('zoomend moveend', () => requestAnimationFrame(declutterReps));
function showRings(r) {
  ringLayer.clearLayers();
  for (const mi of [0.5, 1, 2]) L.circle([r.lat, r.lon], { radius: mi * 1609.34, color: '#6f83ff', weight: 1.2, dashArray: '4 6', fill: false, interactive: false }).addTo(ringLayer);
}
map.on('popupclose', () => ringLayer.clearLayers());

function applyShow() {
  const sh = S.settings.show;
  const tog = (layer, on) => on ? layer.addTo(map) : map.removeLayer(layer);
  tog(heat, sh.heat); tog(ptsLayer, sh.tx); tog(rxLayer, sh.rx); applyHills(); tog(hamLayer, sh.ham); if (sh.ham) drawHamMap(); tog(repLayer, sh.reps); tog(estLayer, sh.est && S.settings.triangulate); tog(contactLayer, sh.people);
  $$('#showToggles button').forEach(b => b.classList.toggle('on', !!sh[b.dataset.k]));
  $$('#scopeSeg button').forEach(b => b.classList.toggle('on', b.dataset.v === S.settings.scope));
}
map.on('dragstart', () => { S.follow = false; $('#followBtn').classList.remove('on'); });

// live pulse: a line from the repeater we just heard to us
function pulse(repId, snr, mine) {
  const r = findRep(repId);
  if (!r || r.lat == null || !S.fix || meters(S.fix, r) > 150000) return;
  const ll = [[r.lat, r.lon], [S.fix.lat, S.fix.lon]];
  const opt = { color: mine ? '#f7e463' : snrColor(snr), weight: 4, className: 'pulse', interactive: false };
  const a = L.polyline(ll, opt).addTo(pulseMain), b = L.polyline(ll, opt).addTo(pulseMini);
  setTimeout(() => { pulseMain.removeLayer(a); pulseMini.removeLayer(b); }, 2700);
  for (const m of repMarkers.get(r.id) || []) {
    const el = m.getElement && m.getElement();
    if (el) { el.classList.remove('flash'); void el.offsetWidth; el.classList.add('flash'); }
  }
}

// ================= dashboard =================
function renderTiles() {
  const st = S.stats || {};
  const now = Date.now();
  S.pktTimes = S.pktTimes.filter(t => now - t < 60000);
  const recentReps = [...S.heard.values()].filter(h => now - h.t < 15 * 60000).length;
  const drive = S.session ? S.points.filter(p => p.session === S.session.id && p.kind === 'tx') : [];
  const dOk = drive.filter(p => p.heard && p.heard.length).length;
  const lastSnr = S.snrHist.length ? S.snrHist[S.snrHist.length - 1] : null;
  const bp = battPct(radio.battery);
  const tiles = [
    ['Battery', bp != null ? bp + '%' : '–', radio.battery ? `<div class="meta">${(radio.battery / 1000).toFixed(2)} V</div>` : ''],
    ['Noise', st.noiseFloor != null ? st.noiseFloor : '–', spark(S.noiseHist, -125, -90, '#c6c9cf')],
    ['Last SNR', lastSnr != null ? lastSnr.toFixed(1) : '–', spark(S.snrHist, -15, 15, '#f7e463')],
    ['Pkts/min', radio.connected ? S.pktTimes.length : '–', ''],
    ['Repeaters', recentReps, '<div class="meta">heard 15m</div>'],
    ['Drive', drive.length ? Math.round(dOk / drive.length * 100) + '%' : '–', `<div class="meta">${drive.length ? drive.length + ' pings' : 'not mapping'}</div>`],
  ];
  if ($('#tiles')) $('#tiles').innerHTML = tiles.map(([k, v, x]) => `<div class="tile"><span>${k}</span><b>${esc(v)}</b>${x}</div>`).join('');
}

function bars(snr) {
  const lvl = snr == null ? 0 : snr >= 8 ? 4 : snr >= 3 ? 3 : snr >= -3 ? 2 : snr >= -9 ? 1 : 0;
  return `<div class="bars">${[6, 10, 14, 18].map((h, i) => `<i style="height:${h}px" class="${i < lvl ? 'on' : ''}"></i>`).join('')}</div>`;
}
function renderHeard() {
  const now = Date.now();
  const list = [...S.heard.values()].filter(h => now - h.t < 15 * 60000 && netOfId(h.id) === S.net).sort((a, b) => b.t - a.t).slice(0, 8);
  if (!$('#heardList')) return;
  $('#heardList').innerHTML = list.length ? list.map(h => {
    const r = findRep(h.id);
    const d = r && r.lat != null && S.fix ? ' · ' + fmtDist(meters(S.fix, r)) : '';
    const cn = !r || !r.name ? contactById(h.id) : null;
    return `<div class="hrow${now - h.t < 1500 ? ' flash' : ''}" data-rep="${esc(h.id)}">${bars(h.snr)}<div><b>${esc(r && r.name ? r.name : cn ? cn.name : h.id)}</b><div class="meta">${esc(h.id)} · ${h.count} pkts${d}</div></div><div class="val" style="color:${snrColor(h.snr)}">${h.snr.toFixed(1)} dB<div class="meta">${ago(h.t)} ago</div></div></div>`;
  }).join('') : `<p class="dim small">${radio.connected ? 'Listening… repeaters show up here as your radio hears them.' : 'Connect your radio to see live traffic.'}</p>`;
}
if ($('#heardList')) $('#heardList').onclick = e => {
  const row = e.target.closest('[data-rep]'); if (!row) return;
  const r = findRep(row.dataset.rep);
  if (r && r.lat != null) { showTab('map'); map.setView([r.lat, r.lon], 13); showRings(r); }
  else toast(`${row.dataset.rep}: location unknown. Add it under Setup → Repeaters.`);
};

function renderFeed() {
  $('#feed').innerHTML = S.feed.filter(inNet.pkt).slice(0, 40).map(p => {
    const who = p.mine ? 'your packet repeated' : p.sender ? p.sender + (p.channel ? ' ' + (String(p.channel).startsWith('#') ? p.channel : '#' + p.channel) : '') : p.toMe ? 'DM to you' : '';
    const via = p.lastHop ? `via ${p.lastHop}` : p.route === 'direct' ? 'direct' : 'zero-hop';
    return `<div class="frow"><span class="t">${fmtTimeS(p.t)}</span><span class="tag ${p.mine ? 'mine' : esc(p.ptype)}">${esc(p.ptype === 'TXT_MSG' ? 'DM' : p.ptype.replace('_TXT', ''))}</span><span class="who">${esc(who || via)}${who ? ` <span class="meta">${esc(via)}</span>` : ''}</span><span style="color:${snrColor(p.snr)}">${p.snr.toFixed(1)}</span></div>`;
  }).join('') || `<p class="dim small">${radio.connected ? 'Waiting for packets…' : 'No radio connected.'}</p>`;
  $('#feedRate').textContent = radio.connected ? `${S.pktTimes.length}/min` : '';
}

function renderStats() {
  const vis = S.mapping && S.session ? S.points.filter(p => p.session === S.session.id) : visiblePoints();
  const tx = vis.filter(p => p.kind === 'tx' || p.kind === 'disc');
  const ok = tx.filter(p => p.heard && p.heard.length);
  const best = ok.length ? Math.max(...ok.map(pointValue)) : null;
  const reps = new Set(vis.flatMap(p => (p.heard || []).map(h => h.first).concat(p.lastHop ? [p.lastHop] : [])));
  const html = [[tx.length, 'pings'], [tx.length ? Math.round(ok.length / tx.length * 100) + '%' : '–', 'heard'],
    [best != null ? (+best.toFixed(1)) + ' dB' : '–', 'best SNR'], [reps.size, 'repeaters']].map(([b, s]) => `<div><b>${esc(b)}</b><span>${esc(s)}</span></div>`).join('');
  $('#liveStats').innerHTML = html; $('#liveStats2').innerHTML = html;
  $('#mapCardState').textContent = S.mapping ? 'Mapping · this drive' : S.settings.scope === 'session' ? 'Idle · shown drive' : 'Idle · all drives';
  renderTiles();
}

function renderDashMsgs() {
  const list = S.messages.filter(inNet.msg).slice(-4).reverse();
  $('#dashMsgs').innerHTML = list.length ? list.map(m => `<div class="mrow" data-conv="${esc(m.conv)}">
    <div class="top"><span><b class="nm ${m.dir === 'out' ? 'me' : ''}" ${hueStyle(m.dir === 'out' ? 'You' : m.sender || m.convName)}>${esc(m.dir === 'out' ? 'You' : m.sender || '?')}</b> · ${esc(m.conv.startsWith('dm:') ? 'DM' : m.convName)}</span><span>${fmtTime(m.t)}</span></div>
    <div class="txt">${esc(m.text)}</div>${m.dir === 'in' ? routeHtml(m.routes && m.routes[0], m) : outStatus(m)}</div>`).join('')
    : '<p class="dim small">No messages yet.</p>';
}
$('#dashMsgs').onclick = e => { const r = e.target.closest('[data-conv]'); if (r) { showTab('chat'); openConv(r.dataset.conv); } };
$$('[data-go]').forEach(b => b.onclick = () => showTab(b.dataset.go));

setInterval(() => { if (S.tab === 'dash') { renderTiles(); renderHeard(); } }, 5000);

// ================= GPS =================
async function startGps(background) {
  if (S.watcher != null && S.watcherBg === background) return;
  await stopGps();
  S.watcherBg = background;
  const onFix = (loc, err) => {
    if (err) {
      if (err.code === 'NOT_AUTHORIZED') {
        $('#gpsText').textContent = 'Location off';
        if (confirm('Meshscout needs location permission to map coverage. Open settings?')) BackgroundGeolocation.openSettings();
      }
      return;
    }
    if (!loc) return;
    S.fix = { lat: loc.latitude, lon: loc.longitude, acc: loc.accuracy, t: loc.time || Date.now() };
    onFixUpdate();
  };
  if (native) {
    const opts = { requestPermissions: true, stale: false, distanceFilter: 0 };
    if (background) Object.assign(opts, { backgroundTitle: 'Meshscout is mapping', backgroundMessage: 'Logging coverage pings. Stop mapping in the app to end.' });
    S.watcher = await BackgroundGeolocation.addWatcher(opts, onFix);
  } else if (navigator.geolocation) {
    S.watcher = navigator.geolocation.watchPosition(
      p => onFix({ latitude: p.coords.latitude, longitude: p.coords.longitude, accuracy: p.coords.accuracy, time: p.timestamp }),
      e => onFix(null, { code: e.code === 1 ? 'NOT_AUTHORIZED' : 'ERR' }), { enableHighAccuracy: true });
  }
}
async function stopGps() {
  if (S.watcher == null) return;
  if (native) await BackgroundGeolocation.removeWatcher({ id: S.watcher });
  else navigator.geolocation.clearWatch(S.watcher);
  S.watcher = null;
}
let firstFix = true;
function onFixUpdate() {
  const f = S.fix;
  $('#gpsText').textContent = `⌖ ±${Math.round(f.acc * FT)}′`;
  meMarker.setLatLng([f.lat, f.lon]).addTo(map);
  meMini.setLatLng([f.lat, f.lon]).addTo(mini);
  accCircle.setLatLng([f.lat, f.lon]).setRadius(f.acc).addTo(map);
  if (!(S.bg && S.bg.hiddenAt)) mini.setView([f.lat, f.lon], Math.max(mini.getZoom(), 12), { animate: false });
  if (firstFix && !S.points.length) { map.setView([f.lat, f.lon], 14); firstFix = false; }
  const hid = S.bg && S.bg.hiddenAt;
  if (S.follow && S.mapping && !shot.saved) map.panTo([f.lat, f.lon], { animate: !hid });
  radio.checkPing();
  if (live) live.onFix(f);
  if (S.bg && S.bg.hiddenAt) S.bg.fixesHidden++;
  if (S.mapping) { trackLine.addLatLng([f.lat, f.lon]); maybePing(); }
}

// ================= pinging =================
function maybePing() {
  if (!S.mapping || S.pinging || !radio.connected || !fixFresh()) return;
  const due = Date.now() - S.lastPingAt >= S.settings.pingEvery * 1000;
  const moved = !S.lastPingPos || meters(S.lastPingPos, S.fix) >= S.settings.minMoveFt / FT;
  if (due && moved) doPing();
}
// ---------- ping "shot" effect ----------
// When a ping is heard: a line shoots out to the repeater, comes back to you,
// then everything fades away over about 15 seconds.
const fxRenderer = L.svg({ padding: 0.5 });
const FX_MS = 15000;
function arc(a, b, bend) {
  const pts = [], dx = b.lon - a.lon, dy = b.lat - a.lat;
  for (let i = 0; i <= 24; i++) {
    const t = i / 24, k = Math.sin(Math.PI * t) * bend;
    pts.push([a.lat + dy * t + dx * k, a.lon + dx * t - dy * k]);
  }
  return pts;
}
function draw(line, delay, ms) {
  const el = line.getElement(); if (!el) return;
  el.setAttribute('pathLength', '100');
  el.style.strokeDasharray = '100'; el.style.strokeDashoffset = '100';
  el.style.transition = `stroke-dashoffset ${ms}ms ease-out ${delay}ms`;
  requestAnimationFrame(() => requestAnimationFrame(() => { el.style.strokeDashoffset = '0'; }));
}
function pingShot(pos, heard) {
  if (document.hidden || (S.bg && S.bg.hiddenAt)) return; // nobody's watching
  const g = L.layerGroup().addTo(map);
  const hits = heard.map(h => { let r = findRep(h.full || h.first); if ((!r || r.lat == null) && S.settings.show.est) r = estimateRep((r && r.id) || h.full || h.first); return { h, r }; }).filter(x => x.r && x.r.lat != null && meters(pos, x.r) < 150000).slice(0, 4); // nothing hears a ping 90+ mi away
  hits.forEach(({ h, r }, i) => {
    const rp = { lat: r.lat, lon: r.lon }, col = snrColor(h.snr), d = i * 150;
    const est = r.est ? ' est' : '';
    const out = L.polyline(arc(pos, rp, 0.12), { renderer: fxRenderer, color: '#fff7c2', weight: 3, opacity: 0.95, interactive: false, className: 'shot' + est }).addTo(g);
    const back = L.polyline(arc(rp, pos, 0.12), { renderer: fxRenderer, color: col, weight: 4, opacity: 0.95, interactive: false, className: 'shot' + est }).addTo(g);
    const ring = L.circleMarker([rp.lat, rp.lon], { renderer: fxRenderer, radius: 6, color: col, weight: 3, fill: false, interactive: false, className: 'shotRing' }).addTo(g);
    draw(out, d, 600); draw(back, d + 650, 700);
    const re = ring.getElement(); if (re) re.style.animationDelay = (d + 550) + 'ms';
  });
  // heard by a repeater we can't place at all yet: show how far away it probably is
  const unplacedHits = heard.filter(h => { const r = findRep(h.full || h.first); return (!r || r.lat == null) && !(S.settings.show.est && estimateRep((r && r.id) || h.full || h.first)); }).slice(0, 3);
  const rings = [];
  for (const h of unplacedHits) {
    const d = snrToMeters(h.snr), lab = d >= 800 ? (d / 1609.34).toFixed(1) + ' mi' : Math.round(d * FT / 50) * 50 + ' ft';
    const c = L.circle([pos.lat, pos.lon], { renderer: fxRenderer, radius: d, color: snrColor(h.snr), weight: 2, dashArray: '6 7', fill: false, interactive: false, className: 'rangeRing' }).addTo(g);
    c.bindTooltip(`${esc(h.first)} · about ${lab} away`, { permanent: true, direction: 'top', className: 'rlab est', offset: [0, 0] });
    c.openTooltip(L.latLng(pos.lat + d / 110540, pos.lon));
    rings.push(c);
  }
  const meRing = L.circleMarker([pos.lat, pos.lon], { renderer: fxRenderer, radius: 8, color: heard.length ? HEARD_GREEN : deadColor(), weight: 3, fill: false, interactive: false, className: 'shotRing' }).addTo(g);
  const me = meRing.getElement(); if (me) me.style.animationDelay = (hits.length ? 1300 : 0) + 'ms';
  const pane = g.getLayers().map(l => l.getElement && l.getElement()).concat(rings.map(c => c.getTooltip() && c.getTooltip().getElement())).filter(Boolean);
  setTimeout(() => pane.forEach(el => { el.style.transition = (el.style.transition ? el.style.transition + ', ' : '') + `opacity ${FX_MS - 3000}ms linear`; el.style.opacity = '0'; }), 2500);
  setTimeout(() => map.removeLayer(g), FX_MS);
  const zoomTo = hits.map(x => x.r).concat(rings.flatMap(c => { const b = c.getBounds(); return [{ lat: b.getNorth(), lon: b.getWest() }, { lat: b.getSouth(), lon: b.getEast() }]; }));
  if (zoomTo.length && S.settings.shotZoom) shotZoom(pos, zoomTo);
}
// If a repeater that heard you is off screen, zoom out to show the lines, then
// go back to where you were once they fade. Touching the map cancels the return.
const shot = { saved: null, timer: null, moving: false };
function shotZoom(pos, reps) {
  if (S.tab !== 'map') return;
  const b = L.latLngBounds([[pos.lat, pos.lon], ...reps.map(r => [r.lat, r.lon])]);
  const inner = map.getBounds().pad(-0.12);
  if (reps.every(r => inner.contains([r.lat, r.lon]))) return; // already in view
  if (!shot.saved) shot.saved = { zoom: map.getZoom(), center: map.getCenter(), follow: S.follow };
  shot.moving = true;
  map.flyToBounds(b, { padding: [60, 60], maxZoom: map.getZoom(), duration: 0.8 });
  map.once('moveend', () => { setTimeout(() => { shot.moving = false; }, 50); });
  clearTimeout(shot.timer);
  shot.timer = setTimeout(shotReturn, FX_MS - 1500);
}
function shotReturn() {
  const sv = shot.saved; shot.saved = null; clearTimeout(shot.timer);
  if (!sv) return;
  shot.moving = true;
  const c = sv.follow && S.fix ? [S.fix.lat, S.fix.lon] : sv.center;
  map.flyTo(c, sv.zoom, { duration: 0.8 });
  map.once('moveend', () => { setTimeout(() => { shot.moving = false; }, 50); });
}
const shotCancel = () => { if (shot.saved && !shot.moving) { shot.saved = null; clearTimeout(shot.timer); } };
map.on('dragstart', shotCancel); map.on('zoomstart', () => { if (!shot.moving) shotCancel(); });

// Countdown under the stats: when the next ping goes out, or what it's waiting for.
function renderNextPing() {
  const els = $$('.nextPing');
  if (!S.mapping) { els.forEach(e => e.hidden = true); return; }
  const now = Date.now(), every = S.settings.pingEvery * 1000;
  let txt, frac = 0, cls = '';
  if (!radio.connected) { txt = 'Radio disconnected · reconnecting…'; cls = 'wait'; }
  else if (S.pinging) {
    const left = Math.max(0, Math.ceil((S.lastPingAt + S.settings.listenSec * 1000 - now) / 1000));
    txt = `Pinging · listening for repeaters <b>${left}s</b>`; frac = 1 - left / S.settings.listenSec; cls = 'busy';
  } else if (!fixFresh()) { txt = 'Waiting for a GPS fix'; cls = 'wait'; }
  else {
    const left = Math.max(0, Math.ceil((S.lastPingAt + every - now) / 1000));
    const need = S.lastPingPos ? S.settings.minMoveFt - meters(S.lastPingPos, S.fix) * FT : 0;
    frac = S.lastPingAt ? Math.min(1, (now - S.lastPingAt) / every) : 1;
    if (left > 0) txt = `Next ping in <b>${left >= 60 ? Math.floor(left / 60) + 'm ' + (left % 60) + 's' : left + 's'}</b>${need > 0 ? ` · then after ${Math.round(need)} ft more` : ''}`;
    else if (need > 0) { txt = `Ready · pings once you move <b>${need >= 1000 ? (need / 5280).toFixed(2) + ' mi' : Math.round(need) + ' ft'}</b> more`; cls = 'wait'; }
    else txt = 'Pinging now…';
  }
  for (const e of els) {
    e.hidden = false; e.className = 'nextPing ' + cls;
    e.querySelector('.npTxt').innerHTML = txt;
    e.querySelector('.npBar i').style.width = Math.round(frac * 100) + '%';
  }
}
setInterval(() => { if (S.mapping && !(S.bg && S.bg.hiddenAt)) renderNextPing(); }, 1000);
const setLast = html => { $('#lastResult').innerHTML = html; };

async function doPing() {
  if (S.pinging) return;
  if (!radio.connected) return toast('Connect your radio first');
  if (!fixFresh()) return toast('Waiting for a GPS fix');
  S.pinging = true;
  $$('.pingBtn').forEach(b => b.disabled = true);
  const pos = { ...S.fix };
  S.lastPingAt = Date.now(); S.lastPingPos = pos;
  setLast('Pinging… listening for repeaters');
  $('#radioChip .dot').className = 'dot busy';
  try {
    radio.windowMs = S.settings.listenSec * 1000;
    radio.discovery = S.settings.discovery;
    const res = await radio.ping(pos);
    if (!res) return;
    if (!S.session) await newSession();
    // discovery replies are two-way links too: count them as heard
    const heard = res.heard.slice();
    for (const d of res.disc || []) {
      if (!heard.some(h => d.id.startsWith(h.first))) heard.push({ first: d.id.slice(0, 6), full: d.id, last: d.id.slice(0, 6), hops: 1, snr: d.snrThem, snrUs: d.snrUs, rssi: d.rssi, via: 'disc' });
      else { const h = heard.find(h => d.id.startsWith(h.first)); h.full = d.id; h.snrThem = d.snrThem; }
    }
    heard.sort((a, b) => b.snr - a.snr);
    res.heard = heard;
    const p = { id: uid(), t: res.t, kind: 'tx', lat: pos.lat, lon: pos.lon, acc: pos.acc, heard, disc: res.disc || [], session: S.session.id, radio: S.radioName, net: radio.kind, bg: !!(S.bg && S.bg.hiddenAt) };
    if (S.bg && S.bg.hiddenAt) S.bg.pingsHidden++;
    try { pingShot(pos, heard); } catch (e) { console.warn(e); }
    await db.put('points', p);
    const thinned = await thinAround(p);
    S.points.push(p);
    S.session.end = p.t; db.put('sessions', S.session); db.setMeta('activeMap', { session: S.session.id, t: Date.now() });
    if (thinned || (S.settings.newestWins && S.settings.scope === 'all' && replacesOld(p))) drawPoints();
    else if (S.settings.scope === 'all' || visiblePoints().includes(p)) { addPointMarker(p); heat.setPoints(heatPoints(), S.settings.joinMi * 1609.34); }
    heatMini.setPoints(S.points.filter(q => q.kind !== 'rx' && inNet.point(q)), S.settings.joinMi * 1609.34);
    setLast(res.heard.length
      ? `<b style="color:var(--good)">Heard</b> by ${res.heard.map(h => `${esc(repLabel(h.first))} (${h.snr} dB${h.snrUs != null ? ' / ' + h.snrUs + ' back' : ''})`).join(', ')} · ${fmtTime(p.t)}`
      : `<b style="color:#ff8f7e">No repeater heard it</b> · ${fmtTime(p.t)}`);
    const unk = res.heard.filter(h => { const r = findRep(h.full || h.first); return !r || r.lat == null; });
    if (unk.length) $('#lastResult').insertAdjacentHTML('beforeend', `<br><span class="meta">${unk.map(h => esc(h.first)).join(', ')}: location not published online${unk.some(h => estimateRep(h.full || h.first)) ? ' · orange ? marker is a guessed spot' : ' · a guessed spot appears once it hears you from 3 places'}</span>`);
    renderStats();
    widgetsSoon();
    if (heard.some(h => { const r = findRep(h.full || h.first); return !r || r.lat == null; })) { queueLookup(); drawReps(); }
  } catch (e) {
    setLast('Ping failed: ' + esc(e.message || e));
  } finally {
    S.pinging = false;
    $$('.pingBtn').forEach(b => b.disabled = false);
    $('#radioChip .dot').className = radio.connected ? 'dot on' : 'dot';
  }
}

async function newSession() {
  S.session = { id: uid(), start: Date.now(), end: Date.now(), radio: S.radioName, source: 'app', net: radio.kind };
  S.sessions.unshift(S.session);
  await db.put('sessions', S.session);
}

async function startMapping(resume) {
  if (!radio.connected) { if (resume) return; await connectRadio(); if (!radio.connected) return; }
  if (radio.isMt && !S.settings.mtTarget) {
    toast('Pick a node to ping first: your home node works best.', 4500);
    showTab('setup'); $('#setupSeg button[data-v="radio"]').click(); return;
  }
  S.mapping = true;
  if (resume) S.session = resume; else await newSession();
  db.setMeta('activeMap', { session: S.session.id, t: Date.now() });
  S.viewSession = null;
  trackLine.setLatLngs([]);
  S.lastPingAt = 0; S.lastPingPos = null;
  S.follow = true; $('#followBtn').classList.add('on');
  $$('.mapBtn').forEach(b => { b.textContent = 'Stop mapping'; b.classList.add('stop'); });
  $('#mapChip').hidden = false;
  await startGps(true);
  if (S.settings.keepAwake && native) KeepAwake.keepAwake().catch(() => {});
  if (native) {
    Native.keepAlive({ on: true }).catch(e => console.warn(e));
    try {
      const b = await Native.batteryStatus();
      if (!b.unrestricted && !S.askedBattery) {
        S.askedBattery = true;
        if (confirm('To keep mapping while you use other apps, allow Meshscout to run in the background without battery limits. Open that setting now?')) Native.requestUnrestricted();
      }
    } catch (e) { /* ignore */ }
  }
  S.bg = { hiddenAt: null, pingsHidden: 0, fixesHidden: 0 };
  S.loop = setInterval(maybePing, 1000);
  updateWidgets(true);
  setLast('Mapping. First ping goes out as soon as GPS locks.');
  renderStats();
}

async function stopMapping() {
  S.mapping = false;
  renderNextPing();
  db.setMeta('activeMap', null);
  clearInterval(S.loop);
  $$('.mapBtn').forEach(b => { b.textContent = 'Start mapping'; b.classList.remove('stop'); });
  $('#mapChip').hidden = true;
  if (native) { KeepAwake.allowSleep().catch(() => {}); Native.keepAlive({ on: false }).catch(() => {}); }
  await startGps(false);
  if (S.session) {
    const n = S.points.filter(p => p.session === S.session.id).length;
    if (!n) { await db.del('sessions', S.session.id); S.sessions = S.sessions.filter(s => s !== S.session); }
    else toast(`Drive saved: ${n} points`);
  }
  S.session = null;
  renderStats(); renderSessions();
  updateWidgets(true);
}

// ================= radio =================
async function connectRadio(silent = false, opts = {}) {
  if (radio.connected) return;
  $('#radioText').textContent = 'Connecting…'; $('#radioBatt').hidden = true;
  $('#radioChip .dot').className = 'dot busy';
  try {
    applyRadioPrefs();
    radio.target = S.settings.mtTarget;
    const isNet = (S.savedDevice || '').startsWith('tcp:');
    const r = opts.net ? await radio.connectNet(opts.net.host, opts.net.port, S.secretHex)
      : await radio.connect(S.secretHex, silent || (isNet && !opts.ble) ? S.savedDevice : null);
    S.radioKind = r.kind;
    setNet(r.kind, S.net !== r.kind ? `${NET_NAME[r.kind]} radio connected · switched to ${NET_NAME[r.kind]}` : null);
    S.radioName = r.name; if (r.secretHex) S.secretHex = r.secretHex; S.savedDevice = r.deviceId;
    await db.setMeta('radio', { deviceId: r.deviceId, name: r.name, secretHex: r.secretHex || S.secretHex, kind: r.kind });
    // remember the radio per network, so a dual-boot switch can go straight to the other side
    S.radioBy = S.radioBy || {}; S.radioBy[r.kind] = { deviceId: r.deviceId, name: r.name };
    db.setMeta('radioBy', S.radioBy);
    if (r.secretHex == null) S.secretHex = (await db.getMeta('radio', {})).secretHex || S.secretHex;
    if (!silent) toast(`Connected to ${r.name}`);
    for (const rep of radio.repeaterContacts()) await upsertRep(rep, false);
    drawReps(); renderReps();
    if (native && S.settings.notify) LocalNotifications.requestPermissions().catch(() => {});
    queueLookup();
  } catch (e) {
    const msg = String(e.message || e);
    if (!silent && /descriptor|bond|auth|pair/i.test(msg)) pairingHelp(S.net, S.radioName || 'your radio');
    else if (!silent) toast('Could not connect: ' + msg, 5000);
    await radio.disconnect().catch(() => {});
  }
  updateRadioChip(); renderFeed(); renderHeard();
}

function updateRadioChip() {
  const on = radio.connected;
  $('#radioChip .dot').className = on ? 'dot on' : 'dot';
  const bp = battPct(radio.battery);
  $('#radioText').title = radio.kind;
  $('#radioText').textContent = on ? `${radio.isMt ? 'Ⓜ ' : ''}${S.radioName}` : (S.savedDevice ? 'Radio offline · tap to connect' : 'Connect radio');
  $('#radioBatt').hidden = !(on && bp != null); $('#radioBatt').textContent = bp != null ? bp + '%' : '';
  $('#radioInfo').textContent = on
    ? (radio.isMt ? `Connected to ${S.radioName} (Meshtastic).` : `Connected to ${S.radioName} (MeshCore). Pings use a private ping channel ("Meshscout") (slot ${radio.mapChannel ? radio.mapChannel.idx : '?'}). While connected, new messages come here instead of the MeshCore app.`)
    : S.savedDevice ? `Saved radio: ${S.radioName || 'unknown'}. Not connected.` : 'No radio saved yet.';
  renderTiles();
}

// Chats follow the radio you're connected to: each radio has its own channels and contacts.
radio.addEventListener('connected', ({ detail }) => {
  S.radioKey = radio.kind + ':' + ((detail && detail.deviceId) || S.savedDevice || (radio.self && radio.self.name) || '');
  db.setMeta('radioKey', S.radioKey); S.showOtherChats = false; renderConvs();
});
radio.addEventListener('connected', () => { S.customVars = undefined; $('#rsNet').dataset.done = ''; updateRadioChip(); if (S.tab === 'setup') renderRadioSettings(); });
// Pings made on the radio's own screen (MeshMap V4 screen firmware): pull them into the
// app's coverage map the first time we see each one. Each drive (30 min gap) is its own session.
async function syncScreenPings() {
  if (!radio.connected || radio.isMt) return;
  let list;
  try { list = await radio.screenPings(); } catch (e) { return; }
  if (!list || !list.length) return;
  const metaKey = 'screenPings:' + S.radioKey;
  const seen = new Set(await db.getMeta(metaKey, []));
  const sig = q => `${q.ts}|${q.lat.toFixed(5)}|${q.lon.toFixed(5)}|${q.heard}|${q.snr}`;
  const fresh = list.filter(q => !seen.has(sig(q)) && (q.lat || q.lon));
  if (!fresh.length) return;
  fresh.sort((a, b) => a.ts - b.ts);
  let sess = null, lastT = 0, added = 0;
  for (const q of fresh) {
    const t = q.ts ? q.ts * 1000 : Date.now();
    if (!sess || t - lastT > 30 * 60000) {
      sess = { id: uid(), start: t, end: t, radio: (S.radioName || 'Radio') + ' screen', source: 'screen', net: 'meshcore' };
      S.sessions.unshift(sess);
    }
    lastT = t; sess.end = t;
    const heard = q.heard ? [{ first: q.key || '??', full: null, last: q.key || '??', hops: 1, snr: q.snr, via: 'screen', count: q.heard }] : [];
    const p = { id: uid(), t, kind: 'tx', lat: q.lat, lon: q.lon, acc: null, heard, disc: [], session: sess.id, radio: S.radioName, net: 'meshcore', screen: true };
    await db.put('points', p);
    await thinAround(p);
    S.points.push(p);
    await db.put('sessions', sess);
    seen.add(sig(q)); added++;
  }
  await db.setMeta(metaKey, [...seen].slice(-1000));
  drawPoints();
  heatMini.setPoints(S.points.filter(q => q.kind !== 'rx' && inNet.point(q)), S.settings.joinMi * 1609.34);
  renderStats();
  toast(`Added ${added} ping${added === 1 ? '' : 's'} from the radio's screen to your map`, 4000);
}
radio.addEventListener('connected', () => setTimeout(syncScreenPings, 4000));
// Contacts: only the ones you add. The first time each radio connects, switch it to "add manually"
// (it otherwise saves everyone who adverts). The Auto-add switch in radio settings turns it back on.
radio.addEventListener('connected', ({ detail }) => setTimeout(async () => {
  const k = 'msManualAdd:' + ((detail && (detail.deviceId || detail.name)) || 'radio');
  let done = null; try { done = localStorage.getItem(k); } catch (e) { }
  if (done || !radio.self || radio.self.manualAddContacts) { try { localStorage.setItem(k, '1'); } catch (e) { } return; }
  try { await radio.setAutoAdd(false); localStorage.setItem(k, '1'); toast('Contacts: only the ones you add (change in radio settings)'); } catch (e) { }
}, 3000));
setInterval(() => { if (radio.connected && !radio.isMt && !S.pinging) syncScreenPings(); }, 120000);

radio.addEventListener('stats', ({ detail }) => {
  S.stats = detail;
  if (detail.noiseFloor != null) { S.noiseHist.push(detail.noiseFloor); if (S.noiseHist.length > 40) S.noiseHist.shift(); }
  updateRadioChip();
});
radio.addEventListener('disconnected', () => {
  updateRadioChip(); renderFeed(); renderRadioSettings();
  if (S.mapping) { toast('Radio disconnected. Trying to reconnect…', 4000); scheduleReconnect(); }
});
function scheduleReconnect() {
  if (!S.settings.autoReconnect || !S.savedDevice) return;
  clearTimeout(S.reconnectTimer);
  S.reconnectTimer = setTimeout(async () => {
    if (radio.connected || !S.mapping) return;
    await connectRadio(true);
    if (!radio.connected) scheduleReconnect(); else toast('Radio reconnected');
  }, 8000);
}
setInterval(() => radio.connected && radio.refreshStats(), 20000);

radio.addEventListener('packet', ({ detail: p }) => {
  S.pktTimes.push(p.t);
  S.feed.unshift(p); if (S.feed.length > 80) S.feed.pop();
  S.snrHist.push(p.snr); if (S.snrHist.length > 40) S.snrHist.shift();
  // which repeater did we hear directly?
  let hid = p.lastHop;
  if (!hid && p.ptype === 'ADVERT' && p.advType === 'REPEATER' && p.hops === 0) {
    const r = [...S.reps.values()].find(x => x.name === p.sender);
    hid = r ? r.id.slice(0, 6) : null;
  }
  if (hid) {
    // Same repeater can show up as a 1-byte (A5) or 3-byte (A51D1D) path hash,
    // depending on the sender's path-hash setting. Fold them into one row.
    const lh = String(hid).toLowerCase();
    for (const k of S.heard.keys()) {
      const lk = String(k).toLowerCase();
      if (k === hid || !(lk.startsWith(lh) || lh.startsWith(lk))) continue;
      const old = S.heard.get(k);
      if (lh.length > lk.length) { S.heard.delete(k); S.heard.set(hid, { ...old, id: hid }); } else hid = k;
      break;
    }
    const h = S.heard.get(hid) || { id: hid, count: 0 };
    Object.assign(h, { snr: p.snr, rssi: p.rssi, t: p.t, count: h.count + 1 });
    S.heard.set(hid, h);
    pulse(hid, p.snr, p.mine);
    if (!findRep(hid) || findRep(hid).lat == null) queueLookup();
  }
  if (S.tab === 'dash') { renderFeed(); renderHeard(); renderTiles(); }
  logRxPoint(p);
});

async function logRxPoint(d) {
  if (!S.mapping || !S.settings.logRx || !fixFresh() || d.mine) return;
  if (Date.now() - S.lastRxAt < 2000) return;
  S.lastRxAt = Date.now();
  const f = S.fix;
  const p = { id: uid(), t: Date.now(), kind: 'rx', lat: f.lat, lon: f.lon, acc: f.acc, snr: d.snr, rssi: d.rssi, lastHop: d.lastHop, hops: d.hops, path: d.path, ptype: d.ptype, session: S.session.id, radio: S.radioName, net: radio.kind };
  await db.put('points', p);
  S.points.push(p);
  if (S.settings.show.rx) addPointMarker(p);
}

radio.addEventListener('repeater', ({ detail }) => upsertRep(detail));
radio.addEventListener('channels', ({ detail }) => {
  const net = radio.kind;
  S.channelsBy = S.channelsBy || {}; S.channelsBy[net] = detail.map(c => ({ ...c, net }));
  S.channels = [...(S.channelsBy.meshcore || []), ...(S.channelsBy.meshtastic || [])];
  db.setMeta('channelsBy', S.channelsBy); renderConvs();
});
radio.addEventListener('contacts', ({ detail }) => {
  const net = radio.kind;
  S.contactsBy = S.contactsBy || {}; S.contactsBy[net] = detail.map(({ pubKey, ...c }) => ({ ...c, net }));
  S.contacts = [...(S.contactsBy.meshcore || []), ...(S.contactsBy.meshtastic || [])];
  db.setMeta('contactsBy', S.contactsBy);
  drawContacts();
  if (S.tab === 'chat' && !S.conv) renderConvs();
  if (S.tab === 'nodes') { renderContacts(); updSelBar(); }
  if (S.tab === 'chat' && S.conv && S.conv.startsWith('dm:')) openConv(S.conv);
});

async function upsertRep(r, redraw = true) {
  const old = S.reps.get(r.id);
  const merged = { ...old, ...r };
  if (r.lat == null && old) { merged.lat = old.lat; merged.lon = old.lon; }
  if (!r.name && old) merged.name = old.name;
  if (old && old.hidden) merged.hidden = true;
  if (old && old.source === 'manual' && r.source !== 'manual' && old.lat != null) { merged.lat = old.lat; merged.lon = old.lon; }
  const changed = !old || old.lat !== merged.lat || old.lon !== merged.lon || old.name !== merged.name;
  S.reps.set(r.id, merged);
  await db.put('repeaters', merged);
  if (changed && redraw) { drawReps(); renderReps(); }
}

// ================= messages =================
const routeKey = r => (r.path || []).join('>') + '|' + r.route;
function addRoute(msg, r) {
  msg.routes = msg.routes || [];
  if (msg.routes.some(x => routeKey(x) === routeKey(r))) return false;
  msg.routes.push(r);
  return true;
}

radio.addEventListener('route', ({ detail }) => {
  const m = S.msgByKey.get(detail.key);
  if (m) {
    if (addRoute(m, detail)) { db.put('messages', m); if (S.conv === m.conv) renderThread(); }
  } else {
    const list = S.routeBuf.get(detail.key) || [];
    list.push(detail);
    S.routeBuf.set(detail.key, list);
  }
  const now = Date.now();
  for (const [k, v] of S.routeBuf) if (now - v[0].t > 180000) S.routeBuf.delete(k);
});

let notifId = 1;
// When the message was sent: the radio holds messages while the app is in the background, so
// "when the app got it" can be minutes or hours late. Use the sender's time when it looks sane.
function msgTime(senderTs) {
  const now = Date.now(), t = senderTs ? senderTs * 1000 : 0;
  return t > now - 7 * 86400000 && t < now + 120000 ? Math.min(t, now) : now;
}
radio.addEventListener('message', async ({ detail: d }) => {
  if (S.msgByKey.has(d.key)) return;
  const m = {
    id: uid(), key: d.key, conv: d.conv, convName: d.chName ? chanLabel(d.chName) : d.dmName, dir: 'in', t: msgTime(d.senderTs),
    senderTs: d.senderTs, sender: d.sender, text: d.text, hops: d.hops, snr: d.snr, direct: !!d.direct, routes: [],
    lat: S.fix ? S.fix.lat : null, lon: S.fix ? S.fix.lon : null, read: S.tab === 'chat' && S.conv === d.conv, radio: S.radioKey || null,
  };
  for (const r of (S.routeBuf.get(d.key) || [])) addRoute(m, r);
  for (const r of (d.routes || [])) addRoute(m, r);
  S.routeBuf.delete(d.key);
  S.messages.push(m); S.msgByKey.set(m.key, m);
  await db.put('messages', m);
  renderDashMsgs(); renderBadge();
  if (S.tab === 'chat') { if (S.conv === m.conv) renderThread(); else if (!S.conv) renderConvs(); }
  if (native && S.settings.notify && (document.hidden || S.conv !== m.conv || S.tab !== 'chat')) {
    LocalNotifications.schedule({ notifications: [{ id: notifId++, title: `${m.sender || 'Message'} · ${m.convName}`, body: m.text }] }).catch(() => {});
  }
});

radio.addEventListener('sendRepeat', ({ detail }) => {
  const m = S.messages.find(x => x.sendId === detail.id);
  if (!m) return;
  m.repeats = m.repeats || [];
  const prev = m.repeats.find(r => r.first === detail.first);
  if (!prev) m.repeats.push({ first: detail.first, snr: detail.snr, hops: detail.hops });
  else if (detail.snr > prev.snr) prev.snr = detail.snr;
  m.status = 'heard';
  db.put('messages', m);
  if (S.conv === m.conv) renderThread();
  renderDashMsgs();
});

function routeHtml(r, m) {
  if (!r) {
    const h = m && m.hops != null ? (m.direct ? 'direct' : `${m.hops} hop${m.hops === 1 ? '' : 's'}`) : '';
    return `<div class="route">${h ? `<span>${h}</span>` : ''}${m && m.snr != null ? `<span class="snrPill" style="background:${snrColor(m.snr)}">${m.snr} dB</span>` : ''}${!h && !(m && m.snr != null) ? '<span>route not captured</span>' : ''}</div>`;
  }
  const hops = (r.path || []).map(id => `<span class="hop${findRep(id) ? ' known' : ''}">${esc(repName(id) || id)}</span>`);
  const chain = hops.length ? hops.join('<span class="arrow">›</span>') + '<span class="arrow">›</span><span>you</span>' : '<span>direct to you</span>';
  return `<div class="route">${chain}<span class="snrPill" style="background:${snrColor(r.snr)}">${r.snr} dB</span>${r.approx ? '<span>≈</span>' : ''}</div>`;
}
function outStatus(m) {
  if (m.status === 'sending') return `<div class="route"><span>${esc(m.note || 'Sending…')}</span></div>`;
  const resend = `<button class="resend" data-resend="${m.id}">↻ Resend</button>`;
  if (m.status === 'failed') return `<div class="route" style="color:#ff8f7e">Failed to send ${resend}</div>`;
  if (m.conv.startsWith('dm:')) {
    if (m.status === 'delivered') return `<div class="route" style="color:var(--good)">Delivered ✓ ${m.rtt ? '· ' + (m.rtt / 1000).toFixed(1) + ' s' : ''}${m.via === 'via' ? ' · through repeater' : m.via === 'flood' ? ' · as flood' : ''}</div>`;
    if (m.status === 'noack') return `<div class="route" style="color:#ff8f7e">No delivery confirmation ${resend}</div>`;
    return '<div class="route"><span>Sent · waiting for ACK</span></div>';
  }
  if (m.repeats && m.repeats.length) return `<div class="route"><span>Repeated by</span>${m.repeats.map(r => `<span class="hop${findRep(r.first) ? ' known' : ''}">${esc(repName(r.first) || r.first)}</span>${r.snr != null ? `<span class="snrPill" style="background:${snrColor(r.snr)}">${r.snr}</span>` : ''}`).join('')}</div>`;
  return '<div class="route"><span>Sent · no repeater heard yet</span></div>';
}

const chanLabel = n => n ? (n.startsWith('MT/') ? n.slice(3) : n) : 'Channel';
const netOf = s => String(s || '').includes('MT/') || String(s || '').includes('mt:') ? 'meshtastic' : 'meshcore';
const netTag = s => netOf(s) === 'meshtastic' ? '<span class="netTag mt">Meshtastic</span>' : '<span class="netTag mc">MeshCore</span>';
// other: true lists the chats that belong to other radios (channels this radio
// doesn't have, DMs with people it doesn't know) instead of this radio's.
function convList(other) {
  const all = new Map();
  for (const c of S.channels) if (c.name !== 'MeshMap' && (c.net || 'meshcore') === S.net) all.set('ch:' + c.name, { conv: 'ch:' + c.name, name: chanLabel(c.name), idx: c.idx, last: null, unread: 0, n: 0 });
  const myContacts = new Set(((S.contactsBy && S.contactsBy[S.net]) || []).map(c => 'dm:' + c.id));
  for (const m of S.messages) {
    if (!inNet.msg(m)) continue;
    let c = all.get(m.conv);
    if (!c) { c = { conv: m.conv, name: m.conv.startsWith('ch:') ? chanLabel(m.conv.slice(3)) : m.convName, last: null, unread: 0, n: 0, gone: m.conv.startsWith('ch:'), mine: false }; all.set(m.conv, c); }
    if (m.conv.startsWith('dm:') && (m.radio === S.radioKey || (!m.radio && myContacts.has(m.conv)) || myContacts.has(m.conv))) c.mine = true;
    c.last = m; c.n++; if (m.dir === 'in' && !m.read) c.unread++;
  }
  const ours = c => c.conv.startsWith('ch:') ? !c.gone : (c.mine || !S.radioKey);
  return [...all.values()].filter(c => other ? !ours(c) : ours(c)).sort((a, b) => (b.last ? b.last.t : 0) - (a.last ? a.last.t : 0));
}
function renderBadge() {
  const list = convList(), n = list.reduce((a, c) => a + c.unread, 0);  // this radio's chats only
  $('#chatBadge').hidden = !n; $('#chatBadge').textContent = n > 99 ? '99+' : n;
  // and a count on each Chat tab, so you know where they are
  const per = { direct: 0, channels: 0, rooms: 0 };
  for (const c of list) {
    if (!c.unread) continue;
    if (c.conv.startsWith('ch:')) per.channels += c.unread;
    else if (c.conv.startsWith('dm:')) { const k = contactById(c.conv.slice(3)); if (k && k.type === 3) per.rooms += c.unread; else per.direct += c.unread; }
  }
  for (const [k, v] of Object.entries(per)) { const b = $('#bd-' + k); if (b) { b.hidden = !v; b.textContent = v > 99 ? '99+' : v; } }
}
const PUBLIC_KEY = '8B3387E9C5CDEA6AC9E5EDBAA115CD72';
// Every name gets its own color, the same on every screen.
function hueOf(name) { let h = 2166136261; for (const ch of String(name || '?')) { h ^= ch.codePointAt(0); h = Math.imul(h, 16777619); } return ((h >>> 0) % 360); }
const hueStyle = name => `style="--h:${hueOf(name)}"`;
function convRow(c) {
  const isCh = c.conv.startsWith('ch:');
  const nm = c.name || '?';
  const cls = !isCh ? '' : nm === 'Public' ? '' : nm.startsWith('#') ? ' hash' : ' priv';
  const av = isCh ? (nm.startsWith('#') || nm === 'Public' ? '#' : '🔒') : esc((nm.trim()[0] || '?').toUpperCase());
  const prev = c.last ? esc((c.last.dir === 'out' ? 'You: ' : c.last.sender ? c.last.sender + ': ' : '') + c.last.text) : (c.gone ? 'Removed from radio' : 'No messages yet');
  return `<div class="conv chanRow" data-conv="${esc(c.conv)}"><div class="av${isCh ? ' ch' : ''}${cls} tint" ${hueStyle(nm)}>${av}</div>
    <div><b>${esc(nm)}</b> ${netTag(c.conv)}<div class="meta">${prev}</div></div>
    <div class="cr">${c.last ? `<span class="meta">${whenShort(c.last.t)}</span>` : ''}${c.unread ? `<span class="unread">${c.unread}</span>` : S.pins.has(c.conv) ? '<span class="pin">📌</span>' : ''}</div></div>`;
}
function whenShort(t) {
  const d = new Date(t), now = new Date();
  if (d.toDateString() === now.toDateString()) return fmtTime(t);
  if (now - d < 6 * 864e5) return d.toLocaleDateString([], { weekday: 'short' });
  return d.toLocaleDateString([], { month: 'short', day: 'numeric' });
}
S.pins = new Set(); S.chatFilter = 'all';
db.getMeta('pins', []).then(p => { S.pins = new Set(p || []); renderConvs(); }).catch(() => {});
async function togglePin(conv) {
  if (S.pins.has(conv)) S.pins.delete(conv); else S.pins.add(conv);
  await db.setMeta('pins', [...S.pins]); renderConvs(); toast(S.pins.has(conv) ? 'Pinned to top' : 'Unpinned');
}
function renderChats() {
  if (!$('#chatList')) return;
  const q = ($('#chatSearch').value || '').trim().toLowerCase(), f = S.chatFilter;
  let list = convList().filter(c => {
    if (f === 'unread' && !c.unread) return false;
    if (f === 'ch' && !c.conv.startsWith('ch:')) return false;
    if (f === 'dm' && !c.conv.startsWith('dm:')) return false;
    if (q && !(c.name || '').toLowerCase().includes(q) && !(c.last && (c.last.text || '').toLowerCase().includes(q))) return false;
    return true;
  });
  list.sort((a, b) => (S.pins.has(b.conv) - S.pins.has(a.conv)) || ((b.last ? b.last.t : 0) - (a.last ? a.last.t : 0)));
  $('#chatSearch').placeholder = `Search ${convList().length} chats`;
  const others = convList(true);
  $('#chatList').innerHTML = (list.length ? list.map(convRow).join('')
    : `<p class="dim">${!radio.connected && !convList().length ? 'Connect your radio to load your chats.' : f === 'unread' ? 'All caught up.' : 'Nothing here yet. Tap ＋ to start a chat.'}</p>`)
    + (others.length ? `<button class="link otherChats" id="otherChats">${S.showOtherChats ? '▾' : '▸'} ${others.length} chat${others.length > 1 ? 's' : ''} from other radios</button>` + (S.showOtherChats ? `<div class="otherList">${others.map(convRow).join('')}</div>` : '') : '');
  const oc = $('#otherChats'); if (oc) oc.onclick = e => { e.stopPropagation(); S.showOtherChats = !S.showOtherChats; renderChats(); };
}
function renderConvs() {
  renderChats();
  const list = convList();
  const fq = (($('#chatFind') && $('#chatFind').value) || '').trim().toLowerCase();
  const hit = c => !fq || (c.name || '').toLowerCase().includes(fq) || (c.last && (c.last.text || '').toLowerCase().includes(fq));
  const byTime = (a, b) => (S.pins.has(b.conv) - S.pins.has(a.conv)) || ((b.last ? b.last.t : 0) - (a.last ? a.last.t : 0));
  const chans = list.filter(c => c.conv.startsWith('ch:') && hit(c)).sort(byTime);
  const dms = list.filter(c => c.conv.startsWith('dm:') && hit(c) && !((contactById(c.conv.slice(3)) || {}).type === 3)).sort(byTime);
  $('#chanList').innerHTML = chans.length ? chans.map(convRow).join('') : `<p class="dim">${radio.connected ? 'No channels on the radio yet.' : 'Connect your radio to load your channels.'}</p>`;
  $('#dmList').innerHTML = dms.length ? dms.map(convRow).join('') : (fq ? '<p class="dim small">No matches.</p>' : '<p class="dim small">No direct chats yet. Tap ＋ New message.</p>');
  const have = new Set(dms.map(c => c.conv));
  const q = ($('#dmSearch').value || '').trim().toLowerCase();
  const people = S.contacts.filter(c => inNet.contact(c) && (c.type === 1 || c.type === 3 || c.net === 'meshtastic') && !have.has('dm:' + c.id) && (!q || c.name.toLowerCase().includes(q)))
    .sort((a, b) => (b.lastAdvert || 0) - (a.lastAdvert || 0));
  $('#dmPick').innerHTML = people.length ? people.slice(0, 60).map(c => `<div class="conv" data-dm="${esc(c.id)}"><div class="av tint" ${hueStyle(c.name)}>${esc((c.name || '?')[0].toUpperCase())}</div><div><b>${esc(c.name)}</b> ${netTag(c.id)}<div class="meta"><i class="fresh ${freshCls(c.lastAdvert)}"></i>${c.type === 3 ? 'Room server' : 'Companion'}${c.lastAdvert ? ' · seen ' + ago(c.lastAdvert) + ' ago' : ''}</div></div><span class="meta">Chat ›</span></div>`).join('')
    : '<p class="dim small">People in your radio\'s contacts show up here.</p>';
}
$('#chatSearch').oninput = renderChats;
$('#chatFind').oninput = () => { $('#cSearch').value = $('#chatFind').value; if (S.chatPane === 'contacts') renderContacts(); else if (S.chatPane === 'rooms') renderRooms(); else renderConvs(); };
$('#newDm').onclick = () => $('#newChat').click();
$('#chatChips').onclick = e => { const b = e.target.closest('button'); if (!b) return; S.chatFilter = b.dataset.f; $$('#chatChips button').forEach(x => x.classList.toggle('on', x === b)); renderChats(); };
{ // tap opens, long-press pins
  let timer = null, longed = false;
  const el = $('#chatList');
  el.addEventListener('pointerdown', e => { const r = e.target.closest('[data-conv]'); if (!r) return; longed = false; timer = setTimeout(() => { longed = true; togglePin(r.dataset.conv); }, 550); });
  ['pointerup', 'pointerleave', 'pointercancel', 'scroll'].forEach(ev => el.addEventListener(ev, () => clearTimeout(timer), true));
  el.addEventListener('contextmenu', e => e.preventDefault());
  el.onclick = e => { const r = e.target.closest('[data-conv]'); if (!r || longed) return; openConv(r.dataset.conv); };
}
$('#newChat').onclick = () => {
  const box = modal(`<h3>New chat</h3><input id="ncSearch" placeholder="Search people" autocomplete="off"><div id="ncList" class="ncList"></div>
    <div class="row" style="margin-top:10px"><button id="ncChan">＃ Add a channel</button><button data-close>Close</button></div>`);
  const draw = () => {
    const q = box.querySelector('#ncSearch').value.trim().toLowerCase();
    const people = S.contacts.filter(c => inNet.contact(c) && (c.type === 1 || c.type === 3 || c.net === 'meshtastic') && (!q || c.name.toLowerCase().includes(q)))
      .sort((a, b) => (b.lastAdvert || 0) - (a.lastAdvert || 0)).slice(0, 80);
    box.querySelector('#ncList').innerHTML = people.length ? people.map(c => `<div class="conv" data-dm="${esc(c.id)}"><div class="av tint" ${hueStyle(c.name)}>${esc((c.name || '?')[0].toUpperCase())}</div><div><b>${esc(c.name)}</b><div class="meta"><i class="fresh ${freshCls(c.lastAdvert)}"></i>${c.type === 3 ? 'Room server' : 'Companion'}${c.lastAdvert ? ' · seen ' + ago(c.lastAdvert) + ' ago' : ''}</div></div><span class="meta">›</span></div>`).join('')
      : '<p class="dim small">No people in your radio\'s contacts yet. They show up after their adverts are heard.</p>';
  };
  box.querySelector('#ncSearch').oninput = draw; draw();
  box.querySelector('#ncList').onclick = e => { const r = e.target.closest('[data-dm]'); if (r) { closeModal(); openConv('dm:' + r.dataset.dm); } };
  box.querySelector('#ncChan').onclick = () => { closeModal(); $('#addChannel').click(); };
};
$('#chanList').onclick = $('#dmList').onclick = e => { const r = e.target.closest('[data-conv]'); if (r) openConv(r.dataset.conv); };
$('#dmPick').onclick = e => { const r = e.target.closest('[data-dm]'); if (r) openConv('dm:' + r.dataset.dm); };
$('#dmSearch').oninput = renderConvs;

function convTitle(conv) {
  if (conv.startsWith('ch:')) return chanLabel(conv.slice(3));
  if (conv.startsWith('rg:')) return chanLabel(S.region && S.region.name || conv.slice(3));
  const c = contactById(conv.slice(3));
  const m = S.messages.find(x => x.conv === conv);
  return c ? c.name : m ? m.convName : conv.slice(3, 9);
}
function openConv(conv) {
  S.conv = conv;
  if (S.tab !== 'chat') showTab('chat');
  $('#convList').hidden = true; $('#thread').hidden = false;
  $('#threadTitle').textContent = convTitle(conv);
  const isDm = conv.startsWith('dm:'), isReg = conv.startsWith('rg:');
  const c = isDm ? contactById(conv.slice(3)) : null;
  $('#threadInfo').hidden = !(c && c.lat != null);
  $('#threadMenu').hidden = isReg;
  $('#composer').hidden = isReg; $('#readOnlyBar').hidden = !isReg;
  $('#locBtn').hidden = !(isDm && netOf(conv) === 'meshcore');   // send / ask location: MeshCore DMs
  let nb = $('#netThread');
  if (!nb) { nb = document.createElement('div'); nb.id = 'netThread'; nb.className = 'netThread'; $('#thread').insertBefore(nb, $('#msgs')); }
  nb.hidden = !isReg;
  nb.textContent = '🌐 Internet view from CoreScope. These were heard by other stations, not your radio.';
  if (isDm) $('#threadSub').innerHTML = c ? `<i class="fresh ${freshCls(c.lastAdvert)}"></i>${c.lat != null && S.fix ? fmtDist(meters(S.fix, c)) + ' away · ' : ''}${c.path ? (c.path.length ? c.path.length + ' hop route' : 'direct') : 'no route yet (flood)'}` : 'Direct message';
  else if (isReg) $('#threadSub').textContent = '🌐 Internet · from CoreScope';
  else { const ch = S.channels.find(x => 'ch:' + x.name === conv); $('#threadSub').textContent = ch ? `Channel · slot ${ch.idx}${S.chanRegion[conv] ? ` · 📍 region ${S.chanRegion[conv]}` : ''} · tap Route on a message to see how it got to you` : 'Not on this radio' + (/^ch:(#|Public$)/.test(conv) ? ' · tap ⋯ › Add to this radio' : ''); }
  let changed = false;
  for (const m of S.messages) if (m.conv === conv && m.dir === 'in' && !m.read) { m.read = true; db.put('messages', m); changed = true; }
  if (changed) renderBadge();
  renderRoomBar();
  if (isReg) loadRegionThread(); else renderThread(true);
}
function closeConvView() { S.conv = null; $('#thread').hidden = true; $('#convList').hidden = false; renderConvs(); if (S.chatPane === 'regional') renderRegions(); }
$('#backConv').onclick = () => closeConvView();   // a chat's ‹ always goes to the messages list
$('#msgInput').oninput = () => { const n = $('#msgInput').value.length; $('#charCount').textContent = n > 100 ? 140 - n : ''; };

const dayKey = t => new Date(t).toDateString();
function dayLabel(t) {
  const d = new Date(t), today = new Date();
  if (d.toDateString() === today.toDateString()) return 'Today';
  const y = new Date(Date.now() - 86400000); if (d.toDateString() === y.toDateString()) return 'Yesterday';
  return fmtDate(t);
}
// a message body; a shared location becomes a tappable "view on map" card
function msgBody(m) {
  const g = LOC_RE.exec(m.text || '');
  if (!g) return `<div class="body">${esc(m.text)}</div>`;
  const lat = +g[1], lon = +g[2], who = m.dir === 'out' ? 'You' : (m.sender || convTitle(m.conv));
  const d = S.fix ? `${fmtDist(meters(S.fix, { lat, lon }))} ${bearing(S.fix, { lat, lon })} of you` : `${lat.toFixed(5)}, ${lon.toFixed(5)}`;
  return `<button class="body locCard" data-loc="${lat},${lon}" data-lwho="${esc(who)}" data-when="${esc(ago(m.t) + ' ago')}"><b>📍 ${m.dir === 'out' ? 'My location' : 'Location'}</b><span>${esc(d)}</span><em>View on map</em></button>`;
}
function renderThread(scroll) {
  const box = $('#msgs');
  const atBottom = box.scrollHeight - box.scrollTop - box.clientHeight < 80;
  const list = S.messages.filter(m => m.conv === S.conv).slice(-200);
  let lastDay = '';
  box.innerHTML = list.length ? list.map(m => {
    const dk = dayKey(m.t), div = dk !== lastDay ? `<div class="dayDiv">${dayLabel(m.t)}</div>` : ''; lastDay = dk;
    if (m.dir === 'out') return div + `<div class="msg out">${msgBody(m)}<div class="foot">${outStatus(m)}<span class="meta">${fmtTime(m.t)}</span></div></div>`;
    const extra = (m.routes || []).length > 1 ? `<button data-routes="${m.id}">${m.routes.length} routes</button>` : '';
    const open = S.openRoutes === m.id ? (m.routes || []).slice(1).map(r => routeHtml(r, m)).join('') : '';
    return div + `<div class="msg tint" ${hueStyle(m.sender || S.conv)}>${S.conv.startsWith('ch:') ? `<button class="who" data-who="${esc(m.sender || '')}">${esc(m.sender || '?')}${contactByName(m.sender) ? '' : ' <span class="addHint">+</span>'}</button>` : ''}${msgBody(m)}
      <div class="foot">${routeHtml(m.routes && m.routes[0], m)}${open}
      <div class="acts"><span class="meta" style="flex:1">${fmtTime(m.t)}${m.hops != null && !m.direct ? ` · ${m.hops} hop${m.hops === 1 ? '' : 's'}` : ''}</span>${extra}<button data-route="${m.id}">Route ›</button></div></div></div>`;
  }).join('') : `<p class="dim" style="text-align:center;margin-top:30px">No messages here yet.${S.conv.startsWith('ch:') ? '<br>Messages on this channel will show up as your radio hears them.' : ''}</p>`;
  if (scroll || atBottom) box.scrollTop = box.scrollHeight;
}
$('#msgs').addEventListener('click', e => { if (e.target.closest('[data-loc]')) return; const w = e.target.closest('[data-who]'); if (w) { e.stopPropagation(); senderSheet(w.dataset.who); } }, true);
// Tap a name in a channel: DM them, or add them as a contact. Channel messages
// carry only the sender's name, so we match it to a public key from adverts the
// radio has heard (or, labeled, from the Live regions).
function senderSheet(name) {
  if (!name) return;
  const c = contactByName(name);
  if (c) {
    const box = modal(`<h3>${esc(name)}</h3><p class="dim small">Already in your contacts.</p><div class="optList">
      <button class="opt" data-a="dm"><b>✉ Message ${esc(name)}</b><span>Direct message over the radio</span></button>
      ${c.lat != null ? `<button class="opt" data-a="map"><b>◎ Show on map</b><span>Last advertised spot</span></button>` : ''}</div><button data-close class="wide link">Close</button>`);
    box.onclick = e => { const a = e.target.closest('[data-a]'); if (!a) return; closeModal(); if (a.dataset.a === 'dm') openConv('dm:' + c.id); else showContact(c); };
    return;
  }
  const cands = [];
  const ha = (radio.heardAdverts && [...radio.heardAdverts.values()]) || [];
  for (const a of ha) if (a.name === name) cands.push({ key: a.id, name: a.name, type: a.type || 1, from: `heard by your radio ${ago(a.t)}`, web: false });
  if (live && live.st && live.st.nodes) for (const n of live.st.nodes.values()) if (n.name === name && n.key && n.key.length === 64 && !cands.some(x => x.key.toUpperCase() === n.key.toUpperCase())) cands.push({ key: n.key, name: n.name, type: /room/i.test(n.role || '') ? 3 : 1, from: '🌐 from Live region data (internet)', web: true });
  const box = modal(`<h3>Add ${esc(name)}</h3>
    ${cands.length ? `<p class="dim small">Pick the match to add as a contact on your radio.</p><div class="optList">${cands.map((x, i) => `<button class="opt" data-i="${i}"><b>+ Add ${esc(x.name)} · ${esc(x.key.slice(0, 6).toUpperCase())}</b><span>${esc(x.from)}</span></button>`).join('')}</div>`
      : `<p class="dim small">Channel messages only include the sender's name, not their key, and your radio hasn't heard an advert from ${esc(name)} yet. Two ways to get it:</p>
         <div class="optList"><button class="opt" data-a="ask"><b>Ask them to advert</b><span>Puts "@[${esc(name)}] could you send a flood advert so I can add you?" in the message box</span></button>
         <button class="opt" data-a="code"><b>Paste their contact link or key</b><span>A meshcore:// link, QR or 64-character public key they send you</span></button></div>
         <p class="dim small">Their advert also adds them automatically if <b>Auto-add contacts</b> is on in Setup → Radio.</p>`}
    <button data-close class="wide link">Close</button>`);
  box.onclick = async e => {
    const o = e.target.closest('[data-i]'), a = e.target.closest('[data-a]');
    if (o) {
      const x = cands[+o.dataset.i]; closeModal();
      try { await radio.addContactKey(x.key, x.name, x.type); toast(`${x.name} added to contacts`); } catch (err) { toast('Could not add: ' + (err.message || err)); }
    } else if (a && a.dataset.a === 'ask') { closeModal(); const inp = $('#msgInput'); inp.value = `@[${name}] could you send a flood advert so I can add you?`; inp.focus(); }
    else if (a && a.dataset.a === 'code') { closeModal(); $('#addContact').click(); }
  };
}
// ---- location: send mine, ask theirs, show a shared one on the map ----
const LOC_RE = /(?:Location:\s*|geo:)(-?\d{1,2}\.\d+)\s*,\s*(-?\d{1,3}\.\d+)/;
function showWhere(name, lat, lon, note) {
  const back = S.conv ? { conv: S.conv } : null;
  whereLayer.clearLayers();
  showTab('map');
  S.returnTo = back;
  setTimeout(() => {
    L.circleMarker([lat, lon], { radius: 9, color: '#fff', weight: 2, fillColor: '#e0457b', fillOpacity: 1 }).addTo(whereLayer)
      .bindTooltip(`${esc(name)}${note ? ' · ' + esc(note) : ''}`, { permanent: true, direction: 'right', offset: [10, 0] });
    const pts = [[lat, lon]]; if (S.fix) pts.push([S.fix.lat, S.fix.lon]);
    pts.length > 1 ? map.fitBounds(pts, { padding: [80, 80], maxZoom: 15 }) : map.setView(pts[0], 14);
  }, 80);
}
$('#locBtn').onclick = () => {
  if (!S.conv || !S.conv.startsWith('dm:')) return;
  const id = S.conv.slice(3), c = contactById(id), name = c ? c.name : 'them';
  const box = modal(`<h3>Location</h3><p class="dim small">${S.fix ? `Your GPS: ${S.fix.lat.toFixed(5)}, ${S.fix.lon.toFixed(5)}` : 'No GPS fix on this phone yet.'}</p>
    <div class="menuList"><button data-m="send" class="primary"${S.fix ? '' : ' disabled'}>Send my location</button></div><button data-close class="wide">Close</button>`);
  box.querySelector('[data-m="send"]').onclick = () => {
    if (!S.fix) return toast('No GPS fix yet');
    closeModal();
    $('#msgInput').value = `Location: ${S.fix.lat.toFixed(5)},${S.fix.lon.toFixed(5)}`;
    $('#composer').requestSubmit();
  };
};
$('#msgs').onclick = e => {
  const lb = e.target.closest('[data-loc]');
  if (lb) { const [la, lo] = lb.dataset.loc.split(',').map(Number); showWhere(lb.dataset.lwho || 'Location', la, lo, lb.dataset.when || ''); return; }
  const rs = e.target.closest('[data-resend]');
  if (rs) {   // send the same text again; the failed copy is replaced by the new one
    const old = S.messages.find(m => m.id === rs.dataset.resend);
    if (!old) return;
    if (!radio.connected) return toast('Connect your radio first');
    S.messages = S.messages.filter(m => m !== old); db.del('messages', old.id);
    $('#msgInput').value = old.text;
    $('#composer').requestSubmit();
    return;
  }
  const a = e.target.closest('[data-routes]'), b = e.target.closest('[data-route]');
  if (a) { S.openRoutes = S.openRoutes === a.dataset.routes ? null : a.dataset.routes; renderThread(); }
  if (b) showRoute(S.messages.find(m => m.id === b.dataset.route));
};

$('#composer').addEventListener('submit', async e => {
  e.preventDefault();
  const text = $('#msgInput').value.trim();
  if (!text || !S.conv) return;
  if (!radio.connected) return toast('Connect your radio first');
  if (netOf(S.conv) !== radio.kind) return toast(`This chat is on ${netOf(S.conv) === 'meshtastic' ? 'Meshtastic' : 'MeshCore'}. Connect that radio to send here.`);
  const m = { id: uid(), conv: S.conv, convName: convTitle(S.conv), dir: 'out', t: Date.now(), text, status: 'sending', repeats: [], radio: S.radioKey || null };
  S.messages.push(m); $('#msgInput').value = ''; $('#charCount').textContent = ''; renderThread(true);
  try {
    if (S.conv.startsWith('ch:')) {
      const ch = S.channels.find(c => 'ch:' + c.name === S.conv && c.net === radio.kind);
      if (!ch) throw new Error('This channel is no longer on your radio');
      m.sendId = await radio.sendChannel(ch.idx, text, S.chanRegion[S.conv] || '');
      if (m.status === 'sending') m.status = 'sent';
    } else {
      await sendDmSmart(m, S.conv.slice(3), text);
    }
  } catch (err) { m.status = 'failed'; toast('Send failed: ' + (err.message || err)); }
  db.put('messages', m); renderThread(true); renderDashMsgs();
});


// ---------- smart DM sending ----------
// MeshCore keeps using the last path it learned for a contact, even after they move or the
// link goes weak, and the radio doesn't fall back on its own. So: try the preferred route
// (a chosen repeater, else the learned path); no ACK in time -> try through the repeater,
// then as a flood, which reaches them anywhere and teaches the radio the new path.
S.viaPrefs = {}; S.viaFail = {};
db.getMeta('viaPrefs', {}).then(v => { S.viaPrefs = v || {}; }).catch(() => {});
const viaFor = id => S.viaPrefs[id] || S.settings.dmVia || null;
const ackOnce = (id, text, attempt = 0, ts = null) => new Promise((resolve, reject) => {
  radio.sendDm(id, text, rt => resolve(rt), attempt, ts).catch(reject);
});
async function sendDmSmart(m, id, text) {
  if (radio.isMt || !radio.setPathVia || !radio.contacts) {   // Meshtastic: one plain send
    const rt = await ackOnce(id, text);
    m.status = rt == null ? 'noack' : 'delivered'; m.rtt = rt;
    db.put('messages', m); if (S.conv === m.conv) renderThread(); renderDashMsgs();
    return;
  }
  // Same as the MeshCore app: the first try plus up to 3 retries on the saved route (or a flood when
  // there's none), a short random wait before each retry, and the last retry forgets the route and
  // floods, which reaches them anywhere on the mesh and teaches the radio the new route.
  const via = viaFor(id);
  const pathNow = () => { const c = radio.contacts.get(id); return c ? c.path : null; };
  const isVia = p => Array.isArray(p) && p.length === 1 && via && p[0].toUpperCase() === via.slice(0, p[0].length).toUpperCase();
  const viaFresh = via && !(S.viaFail[id] && Date.now() - S.viaFail[id] < 30 * 60000);
  const rep = via ? (repName(via) || via.slice(0, 6)) : '';
  const show = st => { m.status = 'sending'; m.note = st; db.put('messages', m); if (S.conv === m.conv) renderThread(); };
  const ts = Math.floor(Date.now() / 1000);
  for (let attempt = 0; attempt <= 3; attempt++) {
    if (attempt === 0 && viaFresh && !isVia(pathNow())) await radio.setPathVia(id, [via]);   // your chosen repeater first
    if (attempt === 3 && pathNow() !== null) await radio.resetPath(id);
    const p = pathNow();
    const key = p === null ? 'flood' : isVia(p) ? 'via' : 'learned';
    if (attempt) {
      await new Promise(r => setTimeout(r, 500 + Math.random() * 2000));
      show(key === 'flood' ? `No reply · retry ${attempt} of 3 as a flood (whole mesh)…` : key === 'via' ? `No reply · retry ${attempt} of 3 through ${rep}…` : `No reply · retry ${attempt} of 3…`);
    } else { m.status = 'sent'; db.put('messages', m); if (S.conv === m.conv) renderThread(); }
    const rt = await ackOnce(id, text, attempt, ts);
    if (rt != null) {
      m.status = 'delivered'; m.rtt = rt; m.via = key; delete m.note;
      if (key === 'via') delete S.viaFail[id];
      db.put('messages', m); if (S.conv === m.conv) renderThread(); renderDashMsgs();
      return;
    }
    if (key === 'via') S.viaFail[id] = Date.now();
  }
  m.status = 'noack'; delete m.note;
  db.put('messages', m); if (S.conv === m.conv) renderThread(); renderDashMsgs();
}

// ---------- modal sheet ----------
let modalAt = 0;
function modal(html, rerender) {
  if (!rerender) modalAt = Date.now(); $('#modalBox').onclick = null;
  $('#modalBox').className = 'modalBox'; $('#modalBox').innerHTML = html;
  $('#modal').hidden = false;
  return $('#modalBox');
}
const closeModal = () => { $('#modal').hidden = true; $('#modalBox').innerHTML = ''; };

// ---------- Back: up to the screen this one belongs to ----------
// ‹ and Android's back: close a popup or overlay, then go up (chat -> messages list, a Tools page -> Tools,
// Drives -> Map), then to Home; on Home, leave the app. The one remembered detour: contact -> Show on map.
const NAV = { restoring: false };
function backToReturn() {
  const r = S.returnTo; if (!r) return false;
  S.returnTo = null; NAV.restoring = true;
  try { if (S.card) closeContactCard(); whereLayer.clearLayers(); if (r.conv) { openConv(r.conv); return true; } if (r.nodes) showTab('nodes'); else { showTab('chat'); if (r.pane) setChatPane(r.pane); } const c = contactById(r.contact); if (c) contactSheet(c); }
  finally { NAV.restoring = false; }
  return true;
}
function setBigMap(on) {
  document.body.classList.toggle('bigmap', on);
  $('#bigMapBtn').classList.toggle('on', on);
  setTimeout(() => { try { map.invalidateSize(); } catch (e) { } }, 60);
}
function goBack() {
  if (!$('#modal').hidden) { closeModal(); return true; }
  if (document.body.classList.contains('bigmap')) { setBigMap(false); return true; }   // back: leave the big map first
  if (typeof wf !== 'undefined' && wf.isOpen && wf.isOpen()) { wf.close(); return true; }
  if (backToReturn()) return true;
  if (S.card) { closeContactCard(); return true; }
  if (S.tab === 'chat' && S.conv) { closeConvView(); return true; }
  const up = $(`#view-${S.tab} [data-back]`);
  if (up) { showTab(up.dataset.back); return true; }
  if (S.tab !== 'dash') { showTab('dash'); return true; }
  return false;
}
try { CapApp.addListener('backButton', () => { if (!goBack()) CapApp.minimizeApp(); }); } catch (e) { }
// A tap that opens a new sheet can land a second time on the new sheet (Android
// WebView); ignore Cancel/backdrop taps for a moment after a sheet opens.
$('#modal').addEventListener('click', e => { if (Date.now() - modalAt < 450) { e.stopPropagation(); e.preventDefault(); } }, true);
$('#modal').onclick = e => { if (e.target.id === 'modal' || e.target.closest('[data-close]')) closeModal(); };
// Pick a repeater to force a DM route through (My repeaters first, then the closest heard ones)
function viaSheet(c) {
  const reps = [...S.reps.values()].filter(r => r.id && !r.mt);
  const mine = reps.filter(r => S.myReps && S.myReps.has(r.id));
  const others = reps.filter(r => !(S.myReps && S.myReps.has(r.id)))
    .sort((a, b) => (S.fix && a.lat != null ? meters(S.fix, a) : 1e12) - (S.fix && b.lat != null ? meters(S.fix, b) : 1e12)).slice(0, 12);
  const row = r => `<button class="opt" data-via="${esc(r.id)}"><b>${S.myReps && S.myReps.has(r.id) ? '★ ' : ''}${esc(r.name || r.id)}</b><span>${esc(r.id.slice(0, 6))}${r.lat != null && S.fix ? ' · ' + fmtDist(meters(S.fix, r)) + ' away' : ''}</span></button>`;
  const now = c.path ? (c.path.length ? 'via ' + c.path.map(h => repName(h) || h).join(' › ') : 'direct (no repeater)') : 'not learned yet (floods)';
  const box = modal(`<h3>Route to ${esc(c.name)}</h3><p class="dim small">Right now: <b>${esc(now)}</b>. Pick a repeater both of you can usually reach. Messages try it first; if they can't get an answer that way, they retry as a flood, which reaches ${esc(c.name)} anywhere on the mesh. Their replies use their own route, so they may want to do the same for you.</p>
    <label class="sw" style="margin:6px 0 10px"><input type="checkbox" id="viaAll"> <span>Use it for <b>all</b> my contacts</span></label>
    <div class="optList">${mine.map(row).join('')}${others.map(row).join('')}</div>
    ${reps.length ? '' : '<p class="dim small">No repeaters known yet. Map a bit or wait for adverts.</p>'}
    ${S.viaPrefs[c.id] || S.settings.dmVia ? '<button class="wide" data-viaoff>Back to automatic routing</button>' : ''}<button data-close class="wide link">Cancel</button>`);
  box.onclick = async e => {
    if (e.target.closest('[data-viaoff]')) {
      delete S.viaPrefs[c.id]; db.setMeta('viaPrefs', S.viaPrefs);
      if (S.settings.dmVia) { S.settings.dmVia = ''; saveSettings(); }
      try { if (radio.connected) await radio.resetPath(c.id); } catch (err) { }
      closeModal(); toast('Back to automatic routing'); return;
    }
    const b = e.target.closest('[data-via]'); if (!b) return;
    if (needRadio()) return;
    const r = S.reps.get(b.dataset.via);
    const all = box.querySelector('#viaAll') && box.querySelector('#viaAll').checked;
    try {
      await radio.setPathVia(c.id, [b.dataset.via]);
      if (all) { S.settings.dmVia = b.dataset.via; saveSettings(); } else { S.viaPrefs[c.id] = b.dataset.via; db.setMeta('viaPrefs', S.viaPrefs); }
      delete S.viaFail[c.id];
      closeModal(); toast(`${all ? 'Direct messages' : 'Messages to ' + c.name} go through ${r && r.name || b.dataset.via} first. If it can't reach them, it retries as a flood.`, 5000);
      if (S.conv === 'dm:' + c.id) openConv(S.conv);
    }
    catch (err) { toast('Could not set route: ' + (err.message || err)); }
  };
}
function qrSvg(text) {
  const q = qrcode(0, 'M'); q.addData(text); q.make();
  return q.createSvgTag({ cellSize: 4, margin: 2, scalable: true });
}
async function copyText(t) {
  try { await Clipboard.write({ string: t }); toast('Copied'); }
  catch (e) { try { await navigator.clipboard.writeText(t); toast('Copied'); } catch (e2) { toast('Could not copy'); } }
}
function shareSheet(title, sub, link) {
  const box = modal(`<h3>${esc(title)}</h3><p class="dim small">${esc(sub)}</p><div class="qr">${qrSvg(link)}</div><div class="linkBox">${esc(link)}</div>
    <div class="row" style="margin-top:10px"><button data-copy>Copy link</button><button data-share>Share…</button></div><button data-close class="wide" style="margin-top:8px">Done</button>`);
  box.querySelector('[data-copy]').onclick = () => copyText(link);
  box.querySelector('[data-share]').onclick = () => Share.share({ title, text: link }).catch(() => {});
}
const needRadio = () => { if (!radio.connected) { toast('Connect your radio first'); return true; } return false; };

// ---------- channels ----------
$('#addChannel').onclick = () => {
  if (needRadio()) return;
  if (radio.isMt) return toast('Add Meshtastic channels in the Meshtastic app for now. They show up here automatically.');
  const box = modal(`<h3>Add a channel</h3><p class="dim small">${radio.freeSlot() == null ? '<b style="color:#ff8f7e">Your radio has no free channel slots. Remove one first.</b>' : 'Channels live on your radio, so they work in the MeshCore app too.'}</p>
    <button class="opt" data-a="hash"><b># Join a hashtag channel</b><span>Public topic channels anyone can join by name, like #test or #wardriving.</span></button>
    <button class="opt" data-a="new"><b>🔒 Create a private channel</b><span>Makes a secret key. Share the QR code so friends can join.</span></button>
    <button class="opt" data-a="join"><b>🔑 Join with a link or key</b><span>Paste a meshcore:// channel link, or a name and 32-character key.</span></button>
    ${S.channels.some(c => c.name === 'Public') ? '' : '<button class="opt" data-a="public"><b>Public</b><span>The default channel everyone shares.</span></button>'}
    <button data-close class="wide" style="margin-top:6px">Cancel</button>`);
  box.querySelector('[data-a="hash"]').onclick = () => {
    const b = modal(`<h3>Join a hashtag channel</h3><input id="hName" placeholder="#channel" autocomplete="off" autocapitalize="none"><p class="dim small">Lowercase, no spaces. Anyone who knows the name can read it.</p><div class="row"><button data-close>Cancel</button><button class="primary" id="hGo">Join</button></div>`);
    b.querySelector('#hName').focus();
    b.querySelector('#hGo').onclick = async () => {
      try { const r = await radio.addHashtag(b.querySelector('#hName').value); closeModal(); toast(`Joined ${r.name}`); renderConvs(); openConv('ch:' + r.name); }
      catch (e) { toast(e.message || 'Could not add'); }
    };
  };
  box.querySelector('[data-a="new"]').onclick = () => {
    const b = modal(`<h3>Create a private channel</h3><input id="pName" placeholder="Channel name, like Family" autocomplete="off" maxlength="31"><div class="row" style="margin-top:10px"><button data-close>Cancel</button><button class="primary" id="pGo">Create</button></div>`);
    b.querySelector('#pGo').onclick = async () => {
      const name = b.querySelector('#pName').value.trim(); if (!name) return toast('Give it a name');
      try { const r = await radio.addPrivate(name); renderConvs(); shareSheet(`${name} created`, 'Friends scan this with their phone camera (or the MeshCore app) to join. Anyone with this code can read the channel.', radio.channelLink(r.idx)); }
      catch (e) { toast(e.message || 'Could not create'); }
    };
  };
  box.querySelector('[data-a="join"]').onclick = () => {
    const b = modal(`<h3>Join with a link or key</h3><input id="jLink" placeholder="meshcore://channel/add?… or channel name" autocomplete="off" autocapitalize="none"><input id="jKey" placeholder="32-character key (if not using a link)" autocomplete="off" autocapitalize="none" style="margin-top:8px"><div class="row" style="margin-top:10px"><button data-close>Cancel</button><button class="primary" id="jGo">Join</button></div>`);
    b.querySelector('#jGo').onclick = async () => {
      const l = b.querySelector('#jLink').value.trim(), k = b.querySelector('#jKey').value.trim();
      try {
        if (/^meshcore:/i.test(l)) { closeModal(); await handleMeshcoreLink(l); return; }
        if (!l || !k) return toast('Enter a name and key, or paste a link');
        const r = await radio.addPrivate(l, k); closeModal(); toast(`Joined ${l}`); renderConvs(); openConv('ch:' + radio.channels.find(c => c.idx === r.idx).name);
      } catch (e) { toast(e.message || 'Could not join'); }
    };
  };
  const pub = box.querySelector('[data-a="public"]');
  if (pub) pub.onclick = async () => { try { await radio.addPrivate('Public', PUBLIC_KEY); closeModal(); toast('Public added'); renderConvs(); } catch (e) { toast(e.message); } };
};

$('#threadMenu').onclick = () => {
  const conv = S.conv; if (!conv) return;
  if (conv.startsWith('ch:')) {
    const ch = netOf(conv) === 'meshcore' && !radio.isMt ? S.channels.find(c => 'ch:' + c.name === conv && c.net === 'meshcore') : null;
    const box = modal(`<h3>${esc(convTitle(conv))}</h3><div class="menuList">
      <button data-m="pin">${S.pins.has(conv) ? 'Unpin from top' : '📌 Pin to top'}</button>
      ${netOf(conv) === 'meshcore' ? `<button data-m="region">📍 Region for this channel: ${esc(S.chanRegion[conv] || 'radio default')}</button>` : ''}
      ${ch ? '<button data-m="share">Share channel (QR code)</button>' : ''}
      ${!ch && !radio.isMt && /^ch:(#|Public$)/.test(conv) && !S.channels.some(c => 'ch:' + c.name === conv && c.net === radio.kind) ? '<button data-m="addhere">➕ Add to this radio</button>' : ''}
      <button data-m="clear">Clear messages on this phone</button>
      ${ch ? '<button data-m="leave" class="danger">Remove channel from radio</button>' : ''}
      </div><button data-close class="wide">Close</button>`);
    const q = s => box.querySelector(`[data-m="${s}"]`);
    q('pin').onclick = () => { closeModal(); togglePin(conv); };
    if (q('region')) q('region').onclick = () => { closeModal(); chanRegionSheet(conv); };
    if (q('addhere')) q('addhere').onclick = async () => {
      if (needRadio()) return;
      try { const name = conv.slice(3); const r = name === 'Public' ? await radio.addPrivate('Public', PUBLIC_KEY) : await radio.addHashtag(name); closeModal(); toast(`Added ${r.name} to this radio`); renderConvs(); renderThread(); } catch (e) { toast(e.message || 'Could not add'); }
    };
    if (q('share')) q('share').onclick = () => shareSheet(convTitle(conv), ch.name.startsWith('#') ? 'A hashtag channel: anyone can also join by typing its name.' : 'Anyone with this code can read and post in the channel.', radio.channelLink(ch.idx));
    q('clear').onclick = async () => { if (!confirm('Delete these messages from this phone?')) return; await clearConv(conv); closeModal(); };
    if (q('leave')) q('leave').onclick = async () => {
      if (!confirm(`Remove ${convTitle(conv)} from your radio? You'll stop getting its messages.`)) return;
      try { await radio.removeChannel(ch.idx); closeModal(); toast('Channel removed'); $('#backConv').onclick(); } catch (e) { toast(e.message || 'Could not remove'); }
    };
  } else {
    const id = conv.slice(3), c0 = contactById(id), c = c0 && c0.net !== 'meshtastic' && !radio.isMt ? c0 : null;
    const box = modal(`<h3>${esc(convTitle(conv))}</h3><div class="menuList">
      <button data-m="pin">${S.pins.has(conv) ? 'Unpin from top' : '📌 Pin to top'}</button>
      ${c0 && !c ? '<button data-m="info">Contact info and map</button>' : ''}
      ${c ? '<button data-m="info">Contact info and map</button><button data-m="share">Share contact (QR code)</button><button data-m="via">Route through a repeater…</button><button data-m="path">Reset route (automatic)</button>' : ''}
      <button data-m="clear">Clear messages on this phone</button>
      ${c ? '<button data-m="remove" class="danger">Remove contact from radio</button>' : ''}</div><button data-close class="wide">Close</button>`);
    const q = s => box.querySelector(`[data-m="${s}"]`);
    q('pin').onclick = () => { closeModal(); togglePin(conv); };
    if (c) {
      q('info').onclick = () => { closeModal(); showContact(c); };
      q('share').onclick = () => shareSheet(c.name, 'Scan with the MeshCore app or Meshscout to add this contact.', radio.contactLink(id) || `meshcore://contact/add?name=${encodeURIComponent(c.name)}&public_key=${c.id.toLowerCase()}&type=${c.type}`);
      q('via').onclick = () => { closeModal(); viaSheet(c); };
      q('path').onclick = async () => { try { await radio.resetPath(id); closeModal(); toast('Route reset. The next message will find a fresh path.'); } catch (e) { toast(e.message || 'Could not reset'); } };
      q('remove').onclick = async () => { if (!confirm(`Remove ${c.name} from your radio's contacts?`)) return; try { await radio.removeContact(id); closeModal(); toast('Contact removed'); } catch (e) { toast(e.message || 'Could not remove'); } };
    }
    if (c0 && !c) q('info').onclick = () => { closeModal(); showContact(c0); };
    q('clear').onclick = async () => { if (!confirm('Delete these messages from this phone?')) return; await clearConv(conv); closeModal(); };
  }
};
async function clearConv(conv) {
  const gone = S.messages.filter(m => m.conv === conv);
  for (const m of gone) { await db.del('messages', m.id); if (m.key) S.msgByKey.delete(m.key); }
  S.messages = S.messages.filter(m => m.conv !== conv);
  renderThread(true); renderBadge(); renderDashMsgs();
}

// ---------- contacts: add / share ----------
$('#addContact').onclick = () => {
  if (needRadio()) return;
  if (radio.isMt) return toast('Meshtastic adds nodes automatically as your radio hears them.');
  const b = modal(`<h3>Add a contact</h3><p class="dim small">Paste a meshcore:// link from the MeshCore app, the MeshCore map or a friend. Or scan their QR code with your phone camera and choose Meshscout.</p>
    <input id="aLink" placeholder="meshcore://…" autocomplete="off" autocapitalize="none">
    <div class="row" style="margin-top:10px"><button data-close>Cancel</button><button class="primary" id="aGo">Add</button></div>`);
  b.querySelector('#aGo').onclick = async () => { const l = b.querySelector('#aLink').value.trim(); if (!l) return; closeModal(); await handleMeshcoreLink(l); };
};
$('#shareMe').onclick = async () => {
  if (needRadio()) return;
  if (radio.isMt) return toast('Share your Meshtastic node from the Meshtastic app for now.');
  try { shareSheet(`Add ${S.radioName}`, 'Friends scan this to add you as a contact, in Meshscout or the MeshCore app.', await radio.myLink()); }
  catch (e) { toast('Could not export your contact'); }
};

// meshcore:// links: contacts (advert or key) and channels
async function handleMeshcoreLink(link) {
  if (needRadio()) return;
  try {
    const u = new URL(link.replace(/^meshcore:\/\//i, 'https://x/'));
    const parts = u.pathname.split('/').filter(Boolean);
    if (parts[0] === 'channel') {
      const name = u.searchParams.get('name') || 'Channel', secret = u.searchParams.get('secret') || '';
      if (!confirm(`Join channel "${name}" on your radio?`)) return;
      const r = name.startsWith('#') && !secret ? await radio.addHashtag(name) : await radio.addPrivate(name, secret);
      const ch = radio.channels.find(c => c.idx === r.idx);
      toast(`Joined ${ch ? chanLabel(ch.name) : name}`); renderConvs(); if (ch) openConv('ch:' + ch.name);
    } else if (parts[0] === 'contact') {
      const name = u.searchParams.get('name') || '', key = u.searchParams.get('public_key') || '', type = +(u.searchParams.get('type') || 1);
      if (!confirm(`Add ${name || 'this contact'} to your radio?`)) return;
      await radio.addContactKey(key, name, type); toast(`Added ${name || 'contact'}`);
    } else if (/^[0-9a-f]{40,}$/i.test(parts[0] || '')) {
      const bytes = Uint8Array.from(parts[0].match(/../g).map(h => parseInt(h, 16)));
      if (!confirm('Add this contact to your radio?')) return;
      await radio.importAdvert(bytes); toast('Contact added');
    } else throw new Error('Not a contact or channel link');
    renderContacts(); renderConvs();
  } catch (e) { toast('Could not add: ' + (e.message || e)); }
}
if (native) {
  CapApp.addListener('appUrlOpen', d => { if (/^meshcore:/i.test(d.url)) { showTab('chat'); setTimeout(() => handleMeshcoreLink(d.url), 400); } });
}

// ---------- regional chatter (CoreScope) ----------
async function renderRegions() {
  const el = $('#regionList');
  const urls = S.settings.scopeUrls || [];
  if (S.settings.liveSource === 'radio' || !urls.length) { el.innerHTML = '<p class="dim">No regions turned on. Pick some under Setup → App → Live regions.</p>'; return; }
  el.innerHTML = '<p class="dim small">Loading…</p>';
  const mine = new Set(S.channels.map(c => c.name.toLowerCase()));
  const parts = await Promise.all(urls.map(async u => {
    try {
      const d = await httpJson(`${u.replace(/\/+$/, '')}/api/channels`);
      return { u, list: (d.channels || []).filter(c => c.name).sort((a, b) => (Date.parse(b.lastActivity) || 0) - (Date.parse(a.lastActivity) || 0)) };
    } catch (e) { return { u, err: e.message || String(e) }; }
  }));
  S.regions = [];
  el.innerHTML = parts.map(p => {
    const head = urls.length > 1 ? `<p class="menuHead">${esc(regionName(p.u))}</p>` : '';
    if (p.err) return head + `<p class="dim small">Couldn't reach ${esc(regionName(p.u))} (${esc(p.err)}).</p>`;
    return head + (p.list.length ? p.list.map(c => {
      const i = S.regions.push({ ...c, server: p.u }) - 1;
      return `<div class="conv" data-rg="${i}"><div class="av ch hash">${c.name.startsWith('#') ? '#' : '◎'}</div>
        <div><b>${esc(c.name)}</b>${mine.has(c.name.toLowerCase()) ? ' <span class="meta">· on your radio</span>' : ''}<div class="meta">${esc((c.lastSender ? c.lastSender + ': ' : '') + (c.lastMessage || ''))}</div></div>
        <div class="meta">${c.lastActivity ? ago(Date.parse(c.lastActivity)) : ''}</div></div>`;
    }).join('') : '<p class="dim small">No channels reported.</p>');
  }).join('');
}
$('#regionList').onclick = e => { const r = e.target.closest('[data-rg]'); if (!r) return; S.region = S.regions[+r.dataset.rg]; openConv('rg:' + S.region.name); };
async function loadRegionThread() {
  const box = $('#msgs'), c = S.region;
  box.innerHTML = '<p class="dim" style="text-align:center">Loading…</p>';
  $('#threadSub').textContent = `🌐 Internet · ${regionName(c.server)} CoreScope`;
  const mine = S.channels.some(x => x.name.toLowerCase() === c.name.toLowerCase());
  $('#readOnlyBar').innerHTML = mine ? '<span>This channel is on your radio.</span><button id="rgOpen">Open my copy</button>'
    : c.name.startsWith('#') ? '<span>Read-only internet view. Join to hear it on your radio.</span><button id="rgJoin" class="primary">Join ' + esc(c.name) + '</button>' : '<span>Read-only view from CoreScope.</span>';
  const j = $('#rgJoin'); if (j) j.onclick = async () => { if (needRadio()) return; try { const r = await radio.addHashtag(c.name); toast(`Joined ${r.name}`); openConv('ch:' + r.name); } catch (e) { toast(e.message); } };
  const o = $('#rgOpen'); if (o) o.onclick = () => openConv('ch:' + S.channels.find(x => x.name.toLowerCase() === c.name.toLowerCase()).name);
  try {
    const d = await httpJson(`${c.server.replace(/\/+$/, '')}/api/channels/${encodeURIComponent(c.hash || c.name)}/messages?limit=80`);
    const msgs = (d.messages || []).map(m => ({ who: m.sender || 'unknown', text: m.text || '', t: Date.parse(m.timestamp || m.first_seen) || 0, hops: m.hops, snr: m.snr, obs: m.observers || [] })).sort((a, b) => a.t - b.t);
    let lastDay = '';
    box.innerHTML = msgs.length ? msgs.map(m => {
      const dk = dayKey(m.t), div = dk !== lastDay ? `<div class="dayDiv">${dayLabel(m.t)}</div>` : ''; lastDay = dk;
      return div + `<div class="msg reg"><div class="who">${esc(m.who)}</div><div class="body">${esc(m.text)}</div><div class="foot"><span class="meta">${fmtTime(m.t)}${m.hops != null ? ` · ${m.hops} hops` : ''}${m.snr != null ? ` · ${m.snr} dB` : ''}${m.obs.length ? ` · heard by ${m.obs.length} station${m.obs.length > 1 ? 's' : ''}` : ''}</span></div></div>`;
    }).join('') : '<p class="dim" style="text-align:center">No recent messages.</p>';
    box.scrollTop = box.scrollHeight;
  } catch (e) { box.innerHTML = `<p class="dim" style="text-align:center">Couldn't load messages (${esc(e.message || e)}).</p>`; }
}

// Draw how a message got to us on the big map.
function showRoute(m) {
  if (!m) return;
  routeLayer.clearLayers();
  const r = (m.routes || [])[0];
  const pts = [], names = [];
  const sender = m.conv.startsWith('dm:') ? contactById(m.conv.slice(3)) : contactByName(m.sender);
  if (sender && sender.lat != null) pts.push({ ll: [sender.lat, sender.lon], label: sender.name, kind: 'sender' });
  names.push(m.sender || 'sender');
  for (const id of (r ? r.path : [])) {
    const rep = findRep(id);
    names.push(rep && rep.name ? rep.name : id + (rep && rep.lat != null ? '' : ' (?)'));
    if (rep && rep.lat != null) pts.push({ ll: [rep.lat, rep.lon], label: rep.name || id, kind: 'rep' });
  }
  const me = m.lat != null ? [m.lat, m.lon] : S.fix ? [S.fix.lat, S.fix.lon] : null;
  if (me) pts.push({ ll: me, label: 'You', kind: 'me' });
  names.push('you');
  for (let i = 1; i < pts.length; i++) {
    L.polyline([pts[i - 1].ll, pts[i].ll], { color: i === pts.length - 1 ? snrColor(r ? r.snr : m.snr) : '#4fc1c6', weight: 4, className: 'routeLine', interactive: false }).addTo(routeLayer);
  }
  pts.forEach((p, i) => L.circleMarker(p.ll, { radius: p.kind === 'rep' ? 6 : 8, color: '#33363c', weight: 2, fillColor: p.kind === 'sender' ? '#f7e463' : p.kind === 'me' ? '#3aa0ff' : '#4fc1c6', fillOpacity: 1 })
    .bindTooltip(`${i + 1}. ${esc(p.label)}`, { permanent: true, direction: 'top', className: 'rlab', offset: [0, -8] }).addTo(routeLayer));
  const missing = !sender || sender.lat == null ? ' Sender location unknown.' : '';
  $('#routeText').innerHTML = `<b>${esc(names.join(' → '))}</b><br><span class="meta">${r ? r.snr + ' dB last hop · ' : ''}${fmtTime(m.t)}${(m.routes || []).length > 1 ? ` · ${m.routes.length} copies heard` : ''}.${missing}</span>`;
  $('#routeBanner').hidden = false;
  S.routeFrom = m.conv;
  $('#routeBack').hidden = false;
  showTab('map');
  if (pts.length) setTimeout(() => map.fitBounds(pts.map(p => p.ll), { padding: [70, 70], maxZoom: 14 }), 60);
}
function closeRoute() { routeLayer.clearLayers(); $('#routeBanner').hidden = true; $('#routeBack').hidden = true; S.routeFrom = null; }
$('#routeClose').onclick = closeRoute;
$('#routeBack').onclick = () => { const c = S.routeFrom; closeRoute(); if (c) openConv(c); else showTab('chat'); };


// ================= contacts =================
const TYPE_NAME = { 1: 'Companion', 2: 'Repeater', 3: 'Room server', 4: 'Sensor' };
const bearing = (a, b) => {
  const r = Math.PI / 180, y = Math.sin((b.lon - a.lon) * r) * Math.cos(b.lat * r);
  const x = Math.cos(a.lat * r) * Math.sin(b.lat * r) - Math.sin(a.lat * r) * Math.cos(b.lat * r) * Math.cos((b.lon - a.lon) * r);
  const deg = (Math.atan2(y, x) / r + 360) % 360;
  return ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][Math.round(deg / 45) % 8];
};
const freshCls = t => !t ? '' : Date.now() - t < 3600000 ? 'f1' : Date.now() - t < 86400000 ? 'f2' : '';
const avCls = c => c.type === 2 ? 'rep' : c.type === 3 ? 'room' : '';
const avTxt = c => c.type === 2 ? '▲' : esc((c.name || '?').trim()[0] || '?').toUpperCase();
function pathChips(path) {
  if (!path) return '<span class="meta">No known path yet · messages flood</span>';
  if (!path.length) return '<span class="meta">Direct (zero hops)</span>';
  return `<span class="route">${path.map(id => `<span class="hop${findRep(id) ? ' known' : ''}">${esc(repName(id) || id)}</span>`).join('<span class="arrow">›</span>')}</span>`;
}

function drawContacts() {
  contactLayer.clearLayers();
  for (const c of S.contacts) {
    if (c.lat == null || c.lon == null || c.type === 2 || !inNet.contact(c)) continue;
    const color = c.type === 3 ? '#f0a35d' : '#f7e463';
    L.marker([c.lat, c.lon], { icon: L.divIcon({ className: '', html: `<div class="pin" style="background:${color}"><span>${avTxt(c)}</span></div>`, iconSize: [30, 30], iconAnchor: [15, 30] }) })
      .bindTooltip(esc(c.name), { permanent: true, direction: 'right', className: 'rlab', offset: [10, -16] })
      .on('click', () => openContactCard(c)).addTo(contactLayer);
  }
}

function openContactCard(c) {
  S.card = c;
  const rows = [];
  rows.push(['Type', TYPE_NAME[c.type] || 'Node']);
  if (c.lat != null) {
    if (S.fix) rows.push(['Distance', `${fmtDist(meters(S.fix, c))} ${bearing(S.fix, c)} of you`]);
    rows.push(['Location', `${c.lat.toFixed(5)}, ${c.lon.toFixed(5)}`]);
  } else rows.push(['Location', 'Not shared']);
  if (c.lastAdvert) rows.push(['Last advert', `${ago(c.lastAdvert)} ago · ${fmtDate(c.lastAdvert)} ${fmtTime(c.lastAdvert)}`]);
  if (c.net === 'meshtastic') { rows.unshift(['Network', 'Meshtastic']); rows.push(['Distance', c.path ? (c.path.length ? `${c.path.length} hop${c.path.length > 1 ? 's' : ''} away` : 'direct') : 'unknown']); if (c.battery) rows.push(['Battery', c.battery > 100 ? 'plugged in' : c.battery + '%']); }
  else rows.push(['Route out', pathChips(c.path)]);
  const n = S.messages.filter(m => m.conv === 'dm:' + c.id).length;
  if (n) rows.push(['Messages', n]);
  const heardRep = c.type === 2 ? [...S.heard.values()].find(h => c.id.startsWith(h.id)) : null;
  if (heardRep) rows.push(['Heard', `${ago(heardRep.t)} ago at ${heardRep.snr} dB`]);
  rows.push(['Key', `<code>${esc(c.id.slice(0, 16))}…</code>`]);
  const btns = [];
  if (c.type === 1 || c.type === 3 || c.net === 'meshtastic') btns.push(`<button class="primary" data-cmsg="${esc(c.id)}">Message</button>`);
  if (c.lat != null) btns.push(`<button data-ccenter="1">Center</button>`, `<a class="btnlink" href="https://www.google.com/maps/dir/?api=1&destination=${c.lat},${c.lon}" target="_blank" rel="noopener"><button>Navigate</button></a>`);
  $('#contactCard').innerHTML = `<div class="hd"><div class="av ${avCls(c)}">${avTxt(c)}</div><div><h3>${esc(c.name)}</h3><div class="meta"><i class="fresh ${freshCls(c.lastAdvert)}"></i>${c.lastAdvert ? 'seen ' + ago(c.lastAdvert) + ' ago' : 'not heard yet'}</div></div><button data-cclose="1">✕</button></div>
    <div class="kv">${rows.map(([k, v]) => `<span>${k}</span><div>${typeof v === 'string' && v.startsWith('<') ? v : esc(v)}</div>`).join('')}</div>
    <div class="row">${btns.join('')}</div>`;
  $('#contactCard').hidden = false;
  $('#sheet').hidden = true;
  ringLayer.clearLayers();
  if (c.lat != null && S.fix) L.polyline([[S.fix.lat, S.fix.lon], [c.lat, c.lon]], { color: '#4fc1c6', weight: 2, dashArray: '6 6', interactive: false }).addTo(ringLayer);
}
function closeContactCard() { S.card = null; $('#contactCard').hidden = true; $('#sheet').hidden = false; ringLayer.clearLayers(); }
$('#contactCard').onclick = e => {
  if (e.target.closest('[data-cclose]')) { if (!backToReturn()) closeContactCard(); return; }   // ✕: back to the contact if you came from one
  const m = e.target.closest('[data-cmsg]');
  if (m) { closeContactCard(); showTab('chat'); openConv('dm:' + m.dataset.cmsg); return; }
  if (e.target.closest('[data-ccenter]') && S.card) map.setView([S.card.lat, S.card.lon], Math.max(map.getZoom(), 13));
};

function showContact(c) {
  showTab('map');
  setTimeout(() => {
    if (c.lat != null) {
      const pts = [[c.lat, c.lon]];
      if (S.fix) pts.push([S.fix.lat, S.fix.lon]);
      pts.length > 1 ? map.fitBounds(pts, { padding: [80, 80], maxZoom: 14 }) : map.setView(pts[0], 13);
    } else toast(`${c.name} hasn't shared a location`);
    openContactCard(c);
  }, 60);
}

S.cFilter = '1';   // Contacts tab: '1' people, '2' repeaters, '3' rooms
function renderContacts() {
  const q = ($('#cSearch').value || '').trim().toLowerCase();
  let list = S.contacts.filter(c => inNet.contact(c) && (S.cFilter === 'all' || String(c.type) === S.cFilter) && (!q || c.name.toLowerCase().includes(q) || c.id.toLowerCase().startsWith(q)));
  const dist = c => c.lat != null && S.fix ? meters(S.fix, c) : Infinity;
  list.sort((a, b) => dist(a) - dist(b) || (b.lastAdvert || 0) - (a.lastAdvert || 0));
  $('#cCount').textContent = S.contacts.length ? `${list.length} of ${S.contacts.length} contacts${S.fix ? ' · nearest first' : ''}` : '';
  $('#contactList').innerHTML = list.length ? list.slice(0, 200).map(c => {
    const d = c.lat != null && S.fix ? `<b>${fmtDist(meters(S.fix, c))}</b><span class="meta">${bearing(S.fix, c)}</span>` : c.lat != null ? '<span class="meta">on map</span>' : '<span class="meta">no location</span>';
    const hops = c.path ? (c.path.length ? `${c.path.length} hop${c.path.length > 1 ? 's' : ''}` : 'direct') : c.net === 'meshtastic' ? 'hops unknown' : 'flood';
    const sel = S.cSel ? `<i class="csel${S.cSel.has(c.id) ? ' on' : ''}"></i>` : '';
    return `<div class="crow${S.cSel ? ' selmode' : ''}${S.cSel && S.cSel.has(c.id) ? ' picked' : ''}" data-cid="${esc(c.id)}">${sel}<div class="av ${avCls(c)}">${avTxt(c)}</div><div><b>${esc(c.name)}</b> ${netTag(c.id)}<div class="meta"><i class="fresh ${freshCls(c.lastAdvert)}"></i>${c.net === 'meshtastic' && c.type === 2 ? 'Router' : TYPE_NAME[c.type] || 'Node'}${c.lastAdvert ? ' · ' + ago(c.lastAdvert) + ' ago' : ''} · ${hops}</div></div><div class="r">${d}</div></div>`;
  }).join('') : `<p class="dim">${S.contacts.length ? 'No matches.' : radio.connected ? 'No contacts on the radio yet.' : 'Connect your radio to load contacts.'}</p>`;
}
$('#contactList').onclick = e => {
  const r = e.target.closest('[data-cid]'); if (!r) return;
  if (S.cSel) { const id = r.dataset.cid; S.cSel.has(id) ? S.cSel.delete(id) : S.cSel.add(id); updSelBar(); renderContacts(); return; }   // picking for bulk delete
  const c = contactById(r.dataset.cid); if (c) contactSheet(c);   // stay on Contacts: info, message, map, delete
};
// One contact, from the Contacts list: info and actions without leaving Chat
function contactSheet(c) {
  const mc = c.net !== 'meshtastic' && !radio.isMt;
  const rows = [['Type', c.net === 'meshtastic' && c.type === 2 ? 'Router' : TYPE_NAME[c.type] || 'Node']];
  if (c.lat != null) { if (S.fix) rows.push(['Distance', `${fmtDist(meters(S.fix, c))} ${bearing(S.fix, c)} of you`]); rows.push(['Location', `${c.lat.toFixed(5)}, ${c.lon.toFixed(5)}`]); }
  else rows.push(['Location', 'Not shared']);
  if (c.lastAdvert) rows.push(['Last advert', `${ago(c.lastAdvert)} ago`]);
  rows.push(['Route', c.path ? (c.path.length ? `${c.path.length} hop${c.path.length > 1 ? 's' : ''}` : 'direct') : 'flood (no route yet)']);
  rows.push(['Key', c.id.slice(0, 12) + '…']);
  const canMsg = c.type === 1 || c.type === 3 || c.net === 'meshtastic';
  const box = modal(`<h3>${esc(c.name)}</h3><div class="kv">${rows.map(([k, v]) => `<span>${k}</span><div>${esc(String(v))}</div>`).join('')}</div>
    <div class="menuList" style="margin-top:10px">
      ${mc && c.type === 2 ? '<button data-m="login" class="primary">Log in</button>' : ''}
      ${mc && c.type === 3 ? '<button data-m="login">Admin log in</button>' : ''}
      ${canMsg ? '<button data-m="msg" class="primary">Message</button>' : ''}
      ${c.lat != null ? '<button data-m="map">Show on map</button>' : ''}
      ${mc && c.type !== 2 ? '<div class="row"><button data-m="find">Find route</button><button data-m="reset"' + (c.path ? '' : ' disabled') + '>Reset route</button></div>' : ''}
      ${mc ? '<button data-m="share">Share nearby</button>' : ''}
      ${mc ? '<button data-m="del" class="danger">Delete contact</button>' : ''}
    </div><button data-close class="wide">Close</button>`);
  const q = s => box.querySelector(`[data-m="${s}"]`);
  if (q('msg')) q('msg').onclick = () => { closeModal(); openConv('dm:' + c.id); };
  if (q('login')) q('login').onclick = () => { closeModal(); openAdmin(c.id, c.name); };   // repeater admin, straight from Contacts
  if (q('find')) q('find').onclick = async () => { closeModal(); if (needRadio()) return; try { await radio.findRoute(c.id); toast(`Looking for a route to ${c.name}…`); } catch (e) { toast('Find route: ' + e.message); } };
  if (q('reset')) q('reset').onclick = async () => { closeModal(); try { await radio.resetPath(c.id); toast('Route reset. The next message finds a fresh one.'); } catch (e) { toast('Reset: ' + e.message); } };
  if (q('share')) q('share').onclick = async () => { closeModal(); if (needRadio()) return; try { await radio.shareNearby(c.id); toast(`${c.name} sent to radios in range`); } catch (e) { toast('Share: ' + e.message); } };
  if (q('map')) q('map').onclick = () => { closeModal(); const back = S.tab === 'nodes' ? { nodes: true, contact: c.id } : { conv: S.conv && S.conv.startsWith('dm:') ? S.conv : null, contact: c.id }; showContact(c); S.returnTo = back; };
  if (q('del')) q('del').onclick = () => {
    if (!radio.connected) { toast('Connect your radio first'); return; }
    const b2 = modal(`<h3>Delete ${esc(c.name)}?</h3><p class="dim small">It's removed from your radio's contacts. You can add it again from its next advert.</p>
      <div class="row" style="margin-top:12px"><button data-close>Cancel</button><button class="primary stop" id="cdOne">Delete</button></div>`);
    b2.querySelector('#cdOne').onclick = async () => {
      closeModal();
      try { await radio.removeContact(c.id); toast(`Deleted ${c.name}`); } catch (e) { toast(e.message || 'Could not delete'); }
      renderContacts(); renderConvs();
    };
  };
}
// Select contacts, then delete them all at once (asks twice)
function selectable() {
  const q = ($('#cSearch').value || '').trim().toLowerCase();
  return S.contacts.filter(c => c.net !== 'meshtastic' && inNet.contact(c) && (S.cFilter === 'all' || String(c.type) === S.cFilter) && (!q || c.name.toLowerCase().includes(q) || c.id.toLowerCase().startsWith(q)));
}
function updSelBar() {
  const on = !!S.cSel;
  $('#cSelBar').hidden = !on; $('#cSelect').hidden = on;
  if (!on) return;
  const n = S.cSel.size, all = selectable();
  $('#cSelDel').textContent = n ? `Delete ${n}` : 'Delete'; $('#cSelDel').disabled = !n;
  $('#cSelAll').textContent = all.length && all.every(c => S.cSel.has(c.id)) ? 'Select none' : `Select all (${all.length})`;
}
$('#cSelect').onclick = () => { if (!radio.connected) { toast('Connect your radio first'); return; } S.cSel = new Set(); updSelBar(); renderContacts(); };
$('#cSelDone').onclick = () => { S.cSel = null; updSelBar(); renderContacts(); };
$('#cSelAll').onclick = () => { const all = selectable(); if (all.every(c => S.cSel.has(c.id))) S.cSel.clear(); else all.forEach(c => S.cSel.add(c.id)); updSelBar(); renderContacts(); };
$('#cSelDel').onclick = () => {
  const ids = [...S.cSel]; const n = ids.length; if (!n) return;
  const names = ids.slice(0, 5).map(id => esc((contactById(id) || {}).name || id.slice(0, 6))).join(', ') + (n > 5 ? ` and ${n - 5} more` : '');
  const box = modal(`<h3>Delete ${n} contact${n === 1 ? '' : 's'}?</h3><p class="dim small">${names}</p><p class="dim small">They're removed from your radio. Anyone can be added again from their next advert.</p>
    <div class="row" style="margin-top:12px"><button data-close>Cancel</button><button class="danger" id="cdGo">Delete</button></div>`);
  box.querySelector('#cdGo').onclick = () => {
    const b2 = modal(`<h3>Are you sure?</h3><p class="dim small">${n} contact${n === 1 ? '' : 's'} will be deleted from the radio.</p>
      <div class="row" style="margin-top:12px"><button data-close>Keep them</button><button class="primary stop" id="cdGo2">Delete ${n}</button></div>`);
    b2.querySelector('#cdGo2').onclick = async () => {
      closeModal();
      toast(`Deleting ${n}...`);
      try {
        const done = await radio.removeContacts(ids, (k, t) => { if (k % 5 === 0) toast(`Deleted ${k} of ${t}...`); });
        toast(`Deleted ${done} contact${done === 1 ? '' : 's'}`);
      } catch (e) { toast(e.message || 'Could not delete'); }
      S.cSel = null; updSelBar(); renderContacts(); renderConvs();
    };
  };
};
$('#cSearch').oninput = renderContacts;
S.chatPane = 'direct';
function setChatPane(v) {
  S.chatPane = v;
  $$('#chatSeg button').forEach(x => x.classList.toggle('on', x.dataset.v === v));
  $('#webBtn').classList.toggle('on', v === 'regional');
  for (const p of ['chats', 'channels', 'direct', 'regional', 'rooms']) $('#pane-' + p).hidden = p !== v;
  if (v === 'regional') renderRegions(); else if (v === 'rooms') renderRooms(); else renderConvs();
}
$('#chatSeg').onclick = e => { const b = e.target.closest('button'); if (b) setChatPane(b.dataset.v); };
$('#webBtn').onclick = () => setChatPane(S.chatPane === 'regional' ? 'chats' : 'regional');
$('#threadInfo').onclick = () => { const c = S.conv && S.conv.startsWith('dm:') ? contactById(S.conv.slice(3)) : null; if (c) showContact(c); };

// ================= tabs =================
// Android's WebView can deliver a tap a second time on whatever appears under the finger
// after a screen change (a map marker, a message's Route button). Ignore taps for a moment
// after switching views, except on the tab bar itself.
let viewAt = 0;
document.addEventListener('click', e => {
  if (Date.now() - viewAt < 450 && !e.target.closest('#tabs')) { e.stopPropagation(); e.preventDefault(); }
}, true);
function showTab(t) {
  if (t !== 'map' && document.body.classList.contains('bigmap')) setBigMap(false);
  if (t !== S.tab) { viewAt = Date.now(); if (!NAV.restoring) S.returnTo = null; }
  if (t === 'chat' && S.routeFrom) closeRoute();   // going back to the chat ends the route view
  S.tab = t;
  const navT = ['live', 'log'].includes(t) ? 'map' : ['ham', 'prep', 'setup', 'theme', 'about'].includes(t) ? 'tools' : t;
  if (['map', 'live', 'log'].includes(t)) S.mapMode = t;
  $$('#tabs button').forEach(b => b.classList.toggle('on', b.dataset.tab === navT));
  $('#gearBtn').classList.toggle('on', t === 'setup');
  $$('.modeSeg button').forEach(b => b.classList.toggle('on', b.dataset.mode === t));
  for (const id of ['dash', 'live', 'map', 'chat', 'log', 'setup', 'ham', 'prep', 'nodes', 'tools', 'theme', 'about']) $('#view-' + id).hidden = id !== t;
  if (t === 'live') live.start();
  if (t !== 'map') $('#infoSheet').hidden = true;
  if (t === 'map') setTimeout(() => map.invalidateSize(), 30);
  else if (S.card) closeContactCard();
  if (t === 'dash') { setTimeout(() => mini.invalidateSize(), 30); renderTiles(); renderHeard(); renderFeed(); renderDashMsgs(); }
  if (t === 'chat') { if (S.conv) openConv(S.conv); else renderConvs(); }
  if (t === 'log') renderSessions();
  if (t === 'ham') renderHam();
  if (t === 'prep') showPrep(prepPane);
  if (t === 'setup') { renderData(); renderRadioSettings(); }
  if (t === 'nodes') { const on = $('#nodesSeg button.on'); setNodesPane(on ? on.dataset.v : '1'); }
  if (t === 'theme') renderThemes();
  if (t === 'tools') renderTools();
}
$('#tabs').onclick = e => { const b = e.target.closest('button'); if (!b) return; showTab(b.dataset.tab === 'map' ? (S.mapMode || 'map') : b.dataset.tab); };
$('#gearBtn').onclick = () => showTab('setup');
document.addEventListener('click', e => { const b = e.target.closest('.modeSeg [data-mode]'); if (b) showTab(b.dataset.mode); });
$('#lmSeg').onclick = e => { const b = e.target.closest('[data-lm]'); if (!b) return; $$('#lmSeg button').forEach(x => x.classList.toggle('on', x === b)); for (const k of ['layers', 'style', 'legend']) $('#lm' + k[0].toUpperCase() + k.slice(1)).hidden = k !== b.dataset.lm; };

// ================= drives =================
function sessionStats(sid) {
  const pts = S.points.filter(p => p.session === sid);
  const tx = pts.filter(p => p.kind !== 'rx');
  return { n: pts.length, tx: tx.length, ok: tx.filter(p => p.heard && p.heard.length).length };
}
function renderSessions() {
  const sessions = S.sessions.filter(inNet.session);
  $('#sessionList').innerHTML = sessions.length ? sessions.map(s => {
    const st = sessionStats(s.id), mins = Math.max(1, Math.round((s.end - s.start) / 60000));
    return `<div class="lcard"><div class="top"><b>${fmtDate(s.start)} · ${fmtTime(s.start)}</b><span class="meta">${mins} min</span></div>
      <div class="meta">${st.tx} pings · ${st.tx ? Math.round(st.ok / st.tx * 100) : 0}% heard · ${st.n - st.tx} heard-traffic points${s.source && s.source !== 'app' ? ' · ' + esc(s.source) : s.radio ? ' · ' + esc(s.radio) : ''}</div>
      <div class="row"><button data-view="${s.id}">Show on map</button><button data-del="${s.id}" class="danger">Delete</button></div></div>`;
  }).join('') : '<p class="dim">No drives yet. Start mapping from the Dash or Map tab.</p>';
  const recent = S.points.filter(inNet.point).slice(-60).reverse();
  $('#recentList').innerHTML = recent.length ? recent.map(p => {
    const txt = p.kind === 'rx' ? `Heard ${p.lastHop ? esc(repLabel(p.lastHop)) : 'direct'} · ${p.snr} dB`
      : p.kind === 'disc' && !(p.heard && p.heard.length) ? 'Discovery · no reply'
      : p.heard && p.heard.length ? `${esc(repLabel(p.heard[0].first))} · ${p.heard[0].snr} dB${p.heard.length > 1 ? ` +${p.heard.length - 1}` : ''}` : 'Not heard';
    return `<div class="pt"><i style="background:${pointColor(p)}"></i><div>${txt}</div><span>${fmtTime(p.t)}</span></div>`;
  }).join('') : '<p class="dim">Nothing logged yet.</p>';
}
$('#sessionList').addEventListener('click', async e => {
  const v = e.target.closest('[data-view]'), d = e.target.closest('[data-del]');
  if (v) { S.viewSession = v.dataset.view; S.settings.scope = 'session'; saveSettings(); applyShow(); drawPoints(); renderStats(); showTab('map'); setTimeout(() => fitTo(visiblePoints()), 60); }
  if (d && confirm('Delete this drive and all its points? This cannot be undone.')) {
    await db.deleteSession(d.dataset.del);
    S.points = S.points.filter(p => p.session !== d.dataset.del);
    S.sessions = S.sessions.filter(s => s.id !== d.dataset.del);
    drawPoints(); renderStats(); renderSessions();
  }
});

// ================= setup =================
function renderReps() {
  const list = [...S.reps.values()].filter(r => !r.hidden && inNet.rep(r)).sort((a, b) => (b.seen || 0) - (a.seen || 0));
  const counts = new Map();
  for (const p of S.points) for (const id of [...(p.heard || []).map(h => h.first), p.lastHop].filter(Boolean)) counts.set(id, (counts.get(id) || 0) + 1);
  const unknown = [...new Set([...counts.keys(), ...S.heard.keys()])].filter(id => !findRep(id));
  $('#repList').innerHTML = (list.map(r => {
    const n = [...counts.entries()].filter(([id]) => r.id.startsWith(id)).reduce((a, [, c]) => a + c, 0);
    return `<div class="lcard"><div class="top"><b>${esc(r.name || 'Repeater')}</b><span class="meta">${esc(r.id.slice(0, 6))}</span></div>
      <div class="meta">${r.lat != null ? `${r.lat.toFixed(4)}, ${r.lon.toFixed(4)}` : 'Location unknown'} · on ${n} points · ${esc(r.source || '')}</div>
      <div class="row">${r.lat != null ? `<button data-gorep="${r.id}">Show</button>` : ''}${S.net !== 'meshtastic' ? `<button data-rping="${esc(r.id)}" data-rname="${esc(r.name || '')}">📡 Ping</button><button data-radmin="${esc(r.id)}" data-rname="${esc(r.name || '')}">⚙ Manage</button>` : ''}<button data-hide="${r.id}">Remove</button></div></div>`;
  }).join('') || '<p class="dim">None yet.</p>') + (unknown.length ? `<p class="dim small">Heard, location unknown: ${unknown.map(esc).join(' · ')}</p>` : '');
}
$('#repList').addEventListener('click', async e => {
  const g = e.target.closest('[data-gorep]'), h = e.target.closest('[data-hide]');
  if (g) { const r = S.reps.get(g.dataset.gorep); showTab('map'); setTimeout(() => map.setView([r.lat, r.lon], 13), 60); showRings(r); }
  if (h) { const r = S.reps.get(h.dataset.hide); r.hidden = true; await db.put('repeaters', r); drawReps(); renderReps(); }
});
$('#syncContacts').onclick = async () => {
  if (!radio.connected) return toast('Connect your radio first');
  try { await radio.loadContacts(); for (const r of radio.repeaterContacts()) await upsertRep(r, false); drawReps(); renderReps(); toast('Contacts reloaded'); }
  catch (e) { toast('Could not read contacts: ' + (e.message || e)); }
};
$('#lookupOnline').onclick = () => resolveUnknownReps(true);
$('#rHere').onclick = () => { if (!S.fix) return toast('No GPS fix yet'); $('#rLat').value = S.fix.lat.toFixed(6); $('#rLon').value = S.fix.lon.toFixed(6); };
$('#repForm').addEventListener('submit', async e => {
  e.preventDefault();
  const id = $('#rId').value.trim().toUpperCase().replace(/[^0-9A-F]/g, '');
  const lat = parseFloat($('#rLat').value), lon = parseFloat($('#rLon').value);
  if (id.length < 2 || !isFinite(lat) || !isFinite(lon)) return toast('Enter a hex ID, latitude and longitude');
  const old = S.reps.get(id);
  await upsertRep({ ...(old || {}), id, name: $('#rName').value.trim(), lat, lon, seen: Date.now(), source: 'manual', hidden: false });
  const r = S.reps.get(id); if (r.hidden) { r.hidden = false; await db.put('repeaters', r); drawReps(); renderReps(); }
  e.target.reset(); toast('Repeater added');
});

function stepper({ key, label, min, max, step, fmt, onSet, obj }) {
  const O = obj || S.settings;
  const wrap = document.createElement('div');
  wrap.className = 'stepper';
  wrap.innerHTML = `<div class="lab"><span>${label}</span><b></b></div><div class="ctl"><button aria-label="Less">◀</button><input type="range" min="${min}" max="${max}" step="${step}"><button aria-label="More">▶</button></div>`;
  const [dn, up] = wrap.querySelectorAll('button');
  const r = wrap.querySelector('input'), out = wrap.querySelector('b');
  const set = v => {
    v = +Math.min(max, Math.max(min, Math.round(v / step) * step)).toFixed(3);
    O[key] = v; r.value = v; out.textContent = fmt(v);
    if (key === 'heatMi') { heat.setRadius(v * 1609.34); heatMini.setRadius(v * 1609.34); }
    if (onSet) onSet(v); else saveSettings();
  };
  r.oninput = () => set(+r.value);
  dn.onclick = () => set(O[key] - step);
  up.onclick = () => set(O[key] + step);
  r.value = O[key]; out.textContent = fmt(O[key]);
  return wrap;
}
function switchRow(key, label, help) {
  const d = document.createElement('div');
  d.className = 'switch';
  d.innerHTML = `<div>${label}<small>${help}</small></div><button></button>`;
  const b = d.querySelector('button');
  const paint = () => { b.textContent = S.settings[key] ? 'On' : 'Off'; b.classList.toggle('on', !!S.settings[key]); };
  b.onclick = () => { S.settings[key] = !S.settings[key]; paint(); saveSettings(); applyRadioPrefs(); if (key === 'newestWins') { drawPoints(); renderStats && renderStats(); } if (key === 'triangulate') { estCache.n = -1; drawReps(); applyShow(); } };
  paint();
  return d;
}
function applyRadioPrefs() {
  radio.leaveOnRadio = !!S.settings.leaveOnRadio;
  if (!radio.leaveOnRadio && radio.connected) radio.syncMessages();
}
function buildSettings() {
  renderRegionPicker();
  $('#liveSteppers').append(stepper({ key: 'quietHours', label: 'Watched node "went quiet" alert after', min: 1, max: 72, step: 1, fmt: v => v + ' h' }));
  $('#setMapping').append(
    stepper({ key: 'pingEvery', label: 'Ping every', min: 10, max: 300, step: 5, fmt: v => v + ' s' }),
    stepper({ key: 'minMoveFt', label: 'Only if moved at least', min: 0, max: 5280, step: 50, fmt: v => v === 0 ? 'Always' : v >= 1000 ? (v / 5280).toFixed(2) + ' mi' : v + ' ft' }),
    stepper({ key: 'listenSec', label: 'Listen for repeats', min: 4, max: 15, step: 1, fmt: v => v + ' s' }),
    switchRow('discovery', 'Discovery with each ping', 'Asks nearby repeaters to identify themselves. They answer right away with their ID and how well they heard you.'),
    switchRow('keepAwake', 'Keep screen on while mapping', 'Mapping keeps running with the screen off either way.'),
    switchRow('autoReconnect', 'Auto-reconnect radio', 'Retries if Bluetooth drops during a drive.'),
    switchRow('logRx', 'Log everything heard', 'Saves a point for other mesh traffic heard while mapping.'),
  );
  $('#heatSteppers').append(
    stepper({ key: 'heatMi', label: 'Coverage spread', min: 0.1, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) + ' mi' }),
    stepper({ key: 'joinMi', label: 'Join pings along route', min: 0, max: 3, step: 0.25, fmt: v => v === 0 ? 'Off' : v.toFixed(2) + ' mi', onSet: () => { saveSettings(); drawPoints(); } }),
  );
  $('#setDisplay').append(
    stepper({ key: 'spotKeep', label: 'Pings kept per spot', min: 0, max: 10, step: 1, fmt: v => v === 0 ? 'No limit' : `${v} newest` }),
    stepper({ key: 'spotFt', label: 'Spot size', min: 100, max: 2000, step: 50, fmt: v => `${v} ft` }),
    switchRow('shotZoom', 'Zoom out to show ping lines', 'When a repeater that heard you is off screen, the map zooms out to show the line, then zooms back in after it fades.'),
    switchRow('triangulate', 'Guess unknown repeater spots', 'For repeaters with no published location, estimates where they are from signal strength at your pings. Shown as orange ? markers, never as exact.'),
  );
  { const tb = document.createElement('button'); tb.className = 'btn'; tb.textContent = 'Tidy old pings now (apply the limit to everything saved)';
    tb.onclick = async () => { const n = await thinAll(); toast(n ? `Removed ${n} older pings` : 'Nothing to tidy'); };
    const tn = document.createElement('p'); tn.className = 'dim small'; tn.textContent = 'A new ping deletes the oldest pings around it so no spot keeps more than this many. Tap any ping on the map to delete it.';
    $('#setDisplay').append(tn, tb); }
  const dn = document.createElement('p'); dn.className = 'dim small'; dn.textContent = 'Map type, colors, opacity, coverage spread and joining are on the map itself: tap ◩ → Style.'; $('#setDisplay').append(dn);
  $('#setMsgs').append(
    switchRow('notify', 'Message notifications', 'Pops a notification when a message arrives.'),
    switchRow('leaveOnRadio', 'Leave messages for the MeshCore app', 'Meshscout won\'t take new messages off the radio, so they wait for the MeshCore phone app. Route tracking still works.'),
  );
  $('#setReps').append(
    switchRow('onlineLookup', 'Look up repeaters online', 'Names and places unknown repeaters using the official MeshCore map and Live regions. Needs internet.'),
  );

}
async function renderBattery() {
  if (!native) return;
  try {
    const b = await Native.batteryStatus();
    $('#battRow').innerHTML = b.unrestricted
      ? '<span class="meta" style="color:var(--good)">✓ Meshscout can run in the background without battery limits.</span>'
      : '<span class="meta" style="color:#ff8f7e">Battery limits are on, so Android may pause mapping in the background.</span><button id="battFix" class="wide" style="margin-top:8px">Allow background running</button>';
    const f = $('#battFix'); if (f) f.onclick = () => Native.requestUnrestricted();
  } catch (e) { /* ignore */ }
}
function renderData() {
  renderBattery();
  const tx = S.points.filter(p => p.kind !== 'rx').length;
  $('#dataInfo').textContent = `${S.sessions.length} drives · ${tx} pings · ${S.points.length - tx} heard-traffic points · ${S.messages.length} messages · ${[...S.reps.values()].filter(r => !r.hidden).length} repeaters. Stored only on this phone.`;
  updateRadioChip();
}

async function shareFile(name, text, mime) {
  if (!native) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([text], { type: mime })); a.download = name; a.click();
    return;
  }
  const res = await Filesystem.writeFile({ path: name, data: text, directory: Directory.Cache, encoding: Encoding.UTF8 });
  await Share.share({ title: name, url: res.uri, dialogTitle: 'Save or send ' + name });
}
const stamp = () => new Date().toISOString().slice(0, 10);
$('#exportJson').onclick = async () => {
  try { await shareFile(`meshmap-backup-${stamp()}.json`, JSON.stringify(await exportAll()), 'application/json'); }
  catch (e) { if (!/cancel/i.test(e.message || '')) toast('Export failed: ' + (e.message || e)); }
};
$('#exportKml').onclick = async () => {
  try { await shareFile(`meshmap-${stamp()}.kml`, toKml(S.points, [...S.reps.values()].filter(r => !r.hidden)), 'application/vnd.google-earth.kml+xml'); }
  catch (e) { if (!/cancel/i.test(e.message || '')) toast('Export failed: ' + (e.message || e)); }
};
$('#importFile').onchange = async e => {
  const f = e.target.files[0]; e.target.value = '';
  if (!f) return;
  try {
    const text = await f.text();
    const r = text.trim().startsWith('{') ? await importJson(JSON.parse(text)) : await importMeshMapper(text);
    await loadAll();
    toast(`Imported ${r.points} points${r.repeaters ? ` and ${r.repeaters} repeaters` : ''}`, 4000);
    fitTo(S.points);
  } catch (err) { toast('Import failed: ' + (err.message || err), 5000); }
};
$('#wipe').onclick = async () => {
  if (!confirm('Delete ALL drives, points, messages and repeaters on this phone? Export a backup first if you want to keep them.')) return;
  if (!confirm('Last check: delete everything?')) return;
  for (const s of ['points', 'sessions', 'repeaters', 'messages']) await db.clear(s);
  await loadAll(); toast('All data deleted');
};
// start the coverage map over: every ping, heard point and drive, with two confirmations
$('#wipePings').onclick = () => {
  const n = S.points.length;
  if (!n) { toast('No coverage pings to delete'); return; }
  const box = modal(`<h3>Delete all coverage pings?</h3><p class="dim small">This removes all ${n} points and ${S.sessions.length} drive${S.sessions.length === 1 ? '' : 's'} from this phone, so your coverage map starts over. Messages, contacts and repeaters stay. Pings on your radio's own screen are deleted there separately.</p>
    <div class="row" style="margin-top:12px"><button data-close>Cancel</button><button class="danger" id="wpGo">Delete</button></div>`);
  box.querySelector('#wpGo').onclick = () => {
    const b2 = modal(`<h3>Are you sure?</h3><p class="dim small">${n} points will be gone for good. Export a backup first if you might want them back.</p>
      <div class="row" style="margin-top:12px"><button data-close>Keep them</button><button class="primary stop" id="wpGo2">Delete everything</button></div>`);
    b2.querySelector('#wpGo2').onclick = async () => {
      closeModal();
      await db.clear('points'); await db.clear('sessions');
      await loadAll(); toast('Coverage map cleared');
    };
  };
};
$('#forgetRadio').onclick = async () => {
  await radio.disconnect().catch(() => {});
  S.savedDevice = null; S.radioName = null;
  await db.setMeta('radio', { secretHex: S.secretHex });
  updateRadioChip(); toast('Radio forgotten');
};

function onAppState(hidden) {
  if (live && live.sleep) live.sleep(hidden && S.mapping);
  if (!S.mapping || !S.bg) return;
  if (hidden) { S.bg.hiddenAt = Date.now(); S.bg.pingsHidden = 0; S.bg.fixesHidden = 0; return; }
  if (S.bg.hiddenAt) {
    const mins = ((Date.now() - S.bg.hiddenAt) / 60000).toFixed(1);
    setLast(`While in the background (${mins} min): ${S.bg.pingsHidden} pings sent, ${S.bg.fixesHidden} GPS updates, ${S.bg.ticks || 0} heartbeats.`); S.bg.ticks = 0;
    S.bg.hiddenAt = null;
  }
  renderStats(); drawPoints();
}
// Native heartbeat while mapping: Android delivers it even when the screen is off and
// the web page's own timers are throttled, so pings keep their schedule.
if (native) Native.addListener('tick', () => { if (S.mapping) { maybePing(); radio.checkPing && radio.checkPing(); if (S.bg && S.bg.hiddenAt) S.bg.ticks = (S.bg.ticks || 0) + 1; } }).catch(() => {});
if (native) Native.addListener('screen', d => { if (S.bg) { S.bg.screenOff = !d.on; if (!d.on && !S.bg.hiddenAt) onAppState(true); } }).catch(() => {});
if (native) Native.addListener('appState', d => { onAppState(!d.active); if (d.active) refreshWidgetCounts().then(() => updateWidgets(true)); }).catch(() => {});
else document.addEventListener('visibilitychange', () => onAppState(document.hidden));



// ================= repeater discovery + online lookup =================
radio.addEventListener('discovered', ({ detail: d }) => {
  if (d.type !== 2 && d.type !== 3 && d.type !== 0) return;
  const short = d.id.slice(0, 6);
  const h = S.heard.get(short) || { id: short, count: 0 };
  Object.assign(h, { snr: d.snrUs, rssi: d.rssi, t: d.t, count: h.count + 1, snrThem: d.snrThem });
  S.heard.set(short, h);
  pulse(short, d.snrUs, true);
  if (!findRep(d.id)) upsertRep({ id: d.id, name: '', lat: null, lon: null, seen: d.t, source: 'discovery' });
  else { const r = findRep(d.id); if (r.id.length < d.id.length && !S.reps.has(d.id)) { /* keep existing record */ } }
  queueLookup();
  if (S.tab === 'dash') renderHeard();
});

// The official MeshCore map publishes its node list. Cache it on the phone
// and use it to name and place repeaters we only know by ID.
let lookupT = null;
function queueLookup() { if (S.settings.onlineLookup) { clearTimeout(lookupT); lookupT = setTimeout(() => resolveUnknownReps(false), 4000); } }
async function getOnlineNodes(force) {
  const cached = await db.getMeta('onlineNodes', null);
  if (!force && cached && Date.now() - cached.t < 12 * 3600000) return cached.nodes;
  let data;
  if (native) {
    const r = await CapacitorHttp.get({ url: 'https://map.meshcore.io/api/v1/nodes', responseType: 'json', connectTimeout: 15000, readTimeout: 30000 });
    if (r.status !== 200) throw new Error('Map server HTTP ' + r.status);
    data = typeof r.data === 'string' ? JSON.parse(r.data) : r.data;
  } else {
    const r = await fetch('https://map.meshcore.io/api/v1/nodes');
    if (!r.ok) throw new Error('Map server HTTP ' + r.status);
    data = await r.json();
  }
  const list = Array.isArray(data) ? data : data.nodes || data.data || [];
  const center = S.fix || { lat: 42.72, lon: -87.85 };
  const nodes = list.map(n => ({
    id: String(n.public_key || n.pk || '').toUpperCase(), name: n.adv_name || n.n || '', type: n.type ?? n.t,
    lat: n.lat ?? (n.adv_lat != null ? n.adv_lat : null), lon: n.lon ?? (n.adv_lon != null ? n.adv_lon : null),
    updated: n.updated_date || n.ud || null,
  })).filter(n => n.id.length >= 16 && n.lat != null && n.lon != null && (n.lat || n.lon) && (n.type === 2 || n.type === 3)
    && meters(center, n) < 400000); // within ~250 miles
  await db.setMeta('onlineNodes', { t: Date.now(), nodes });
  return nodes;
}
async function resolveUnknownReps(force) {
  let nodes = [];
  try { nodes = await getOnlineNodes(force); }
  catch (e) { if (force) toast('MeshCore map lookup failed: ' + (e.message || e)); }
  // Also use repeater locations from the Live regions (CoreScope), which list many
  // repeaters that never uploaded to the MeshCore map.
  const fromLive = [];
  if (live && live.st && live.st.nodes) for (const n of live.st.nodes.values()) {
    if (n.lat == null || n.lon == null || !(n.lat || n.lon) || !n.key || n.key.length < 16) continue;
    if (n.role && !/repeater|room/i.test(n.role)) continue;
    fromLive.push({ id: n.key.toUpperCase(), name: n.name || '', lat: n.lat, lon: n.lon, live: true });
  }
  const ids0 = new Set(nodes.map(n => n.id));
  nodes = nodes.concat(fromLive.filter(n => !ids0.has(n.id)));
  if (!nodes.length) return 0;
  const ids = new Set([...S.heard.keys()]);
  for (const r of S.reps.values()) if (r.lat == null && !r.hidden) ids.add(r.id);
  for (const p of S.points) for (const h of (p.heard || [])) ids.add(h.full || h.first);
  let added = 0;
  const center = S.fix || { lat: 42.72, lon: -87.85 };
  for (const id of ids) {
    const have = findRep(id);
    if (have && have.lat != null) continue;
    const cands = nodes.filter(n => n.id.startsWith(id) || id.startsWith(n.id));
    if (!cands.length) continue;
    cands.sort((a, b) => meters(center, a) - meters(center, b));
    const n = cands[0];
    if (id.length <= 2 && meters(center, n) > 120000) continue; // 1-byte IDs are ambiguous: only trust nearby
    await upsertRep({ id: n.id, name: n.name, lat: n.lat, lon: n.lon, seen: Date.now(), source: (n.live ? 'Live region' : 'MeshCore map') + (cands.length > 1 ? ' (best guess)' : '') }, false);
    if (have && have.id !== n.id && have.source === 'discovery') { S.reps.delete(have.id); db.del('repeaters', have.id); }
    added++;
  }
  if (added) { drawReps(); renderReps(); renderHeard(); }
  if (force) toast(added ? `Placed ${added} repeater${added > 1 ? 's' : ''} on the map` : `Checked ${nodes.length} nearby repeaters online · nothing new to place`);
  return added;
}


// ================= Meshtastic radio settings =================
const MT_PRESETS = ['Long Fast', 'Long Slow', 'Very Long Slow', 'Medium Slow', 'Medium Fast', 'Short Slow', 'Short Fast', 'Long Moderate', 'Short Turbo', 'Long Turbo'];
function renderMtSettings() {
  const lora = radio.lora || {};
  $('#mtInfo').innerHTML = `<div class="kv"><span>Name</span><div>${esc(radio.self.name)}</div>
    <span>Preset</span><div>${esc(MT_PRESETS[lora.modemPreset] || '–')}</div>
    <span>Hop limit</span><div>${lora.hopLimit ?? '–'}</div>
    <span>Power</span><div>${lora.txPower ? lora.txPower + ' dBm' : 'default'}</div>
    <span>Nodes known</span><div>${radio.contacts ? radio.contacts.size : 0}</div></div>`;
  const nodes = S.contacts.filter(c => c.net === 'meshtastic').sort((a, b) => (a.path ? a.path.length : 9) - (b.path ? b.path.length : 9) || (b.lastAdvert || 0) - (a.lastAdvert || 0));
  const cur = S.settings.mtTarget;
  $('#mtTargetList').innerHTML = nodes.length ? nodes.slice(0, 40).map(c => `<div class="switch"><div>${esc(c.name)}<small>${c.path ? (c.path.length ? c.path.length + ' hops away' : 'direct') : 'distance unknown'}${c.lastAdvert ? ' · heard ' + ago(c.lastAdvert) + ' ago' : ''}</small></div><button data-tg="${esc(c.id)}" class="${cur === c.id ? 'on' : ''}">${cur === c.id ? 'Target' : 'Use'}</button></div>`).join('')
    : '<p class="dim small">No Meshtastic nodes heard yet.</p>';
}
$('#mtTargetList').onclick = e => {
  const b = e.target.closest('[data-tg]'); if (!b) return;
  S.settings.mtTarget = b.dataset.tg; saveSettings(); radio.target = b.dataset.tg; renderMtSettings();
  toast('Coverage pings will trace-route to ' + (contactById(b.dataset.tg) || {}).name);
};

// ================= radio settings =================
async function renderRadioSettings() {
  const on = radio.connected && radio.self;
  $('#rsOffline').hidden = !!on;
  $('#mtSettings').hidden = !(on && radio.isMt);
  $('#radioSettings').hidden = !(on && !radio.isMt);
  $('#rsCommon').hidden = !on;
  if (on) $('#rsSwitchFw').textContent = `🔁 Switch to ${radio.isMt ? 'MeshCore' : 'Meshtastic'} (dual-boot radios)`;
  if (!on) return;
  if (radio.isMt) return renderMtSettings();
  const me = radio.self;
  if (document.activeElement !== $('#rsName')) $('#rsName').value = me.name || '';
  $('#rsLoc').textContent = me.advLat || me.advLon ? `${(me.advLat / 1e6).toFixed(5)}, ${(me.advLon / 1e6).toFixed(5)} · others see this on their map` : 'Not shared. Others won\'t see you on a map.';
  $('#rsRadio').textContent = `${(me.radioFreq / 1000).toFixed(3)} MHz · ${(me.radioBw / 1000).toFixed(1)} kHz · SF${me.radioSf} · CR${me.radioCr}`;
  $('#rsFreq').value = (me.radioFreq / 1000).toFixed(3); $('#rsBw').value = (me.radioBw / 1000); $('#rsSf').value = me.radioSf; $('#rsCr').value = me.radioCr;
  S.settings.txPower = me.txPower;
  const pw = $('#rsPower'); pw.innerHTML = '';
  pw.append(stepper({ key: 'txPower', label: `Transmit power (max ${me.maxTxPower} dBm)`, min: 1, max: me.maxTxPower || 22, step: 1, fmt: v => `${v} dBm · ${v >= 30 ? (10 ** (v / 10) / 1000).toFixed(1) + ' W' : Math.round(10 ** (v / 10)) + ' mW'}`, onSet: v => {
    clearTimeout(S.pwT); S.pwT = setTimeout(() => radio.setTxPower(v).then(() => toast(`Power set to ${v} dBm`)).catch(e => toast('Power: ' + e.message)), 900);
  } }));
  const sw = $('#rsSwitches'); sw.innerHTML = '';
  // ("Share my location when asked" is gone with Ask location)
  { // auto-add new contacts, by type
    const box = document.createElement('div'); box.className = 'lcard'; box.id = 'aaCard';
    box.innerHTML = '<b>Auto-add new contacts</b><p class="dim small">Pick which kinds get saved automatically when their advert arrives. None: you add everyone by hand (Contacts → Heard).</p><div class="chips" id="aaChips"></div>';
    sw.append(box);
    // MeshCore: "add manually" off = save everyone; on = only the kinds ticked here (bits 2/4/8/16)
    let bits = 0; try { bits = me.manualAddContacts ? (await radio.getAutoAdd()) & 30 : 30; } catch (e) { bits = me.manualAddContacts ? 0 : 30; }
    const K = [['People', 2], ['Repeaters', 4], ['Rooms', 8], ['Sensors', 16]];
    const paint = () => { box.querySelector('#aaChips').innerHTML = K.map(([n, b]) => `<button data-b="${b}" class="${bits & b ? 'on' : ''}">${bits & b ? '✓ ' : ''}${n}</button>`).join(''); };
    paint();
    box.querySelector('#aaChips').onclick = async e => {
      const b = e.target.closest('[data-b]'); if (!b) return;
      const nb = bits ^ +b.dataset.b;
      try { await radio.setAutoAddBits(nb); if (!me.manualAddContacts) await radio.setAutoAdd(false); bits = nb; paint(); } catch (err) { toast('Auto-add: ' + err.message); }
    };
  }
  if (S.customVars === undefined) S.customVars = await radio.getCustomVars().catch(() => null);
  if (S.customVars && 'gps' in S.customVars) {
    sw.append(toggleRow('Radio GPS module', 'Turns the radio\'s own GPS on or off. Off saves battery; use "Use phone GPS" instead.', S.customVars.gps === '1', async v => {
      await radio.setCustomVar('gps', v ? 1 : 0); S.customVars.gps = v ? '1' : '0';
    }));
  }
  sw.append(switchRow('syncLoc', 'Update location from phone while mapping', 'Every 5 minutes, puts your phone\'s position in your adverts.'));
  if (!$('#rsNet').dataset.done) { $('#rsNet').dataset.done = '1'; renderNetSettings(); }
  if (!$('#rsKey')) {   // back up / restore the radio's identity
    const k = document.createElement('div'); k.id = 'rsKey';
    k.innerHTML = `<h2>Backup</h2><div class="lcard"><b>Your radio's identity (key)</b>
      <p class="dim small">It's who you are on the mesh. Save it before a full install, then restore it so friends don't have to re-add you. Keep the file safe: anyone with it can be you.</p>
      <div class="row"><button id="keySave" class="primary">Save key to a file</button><button id="keyLoad">Restore from a file</button></div>
      <input type="file" id="keyFile" hidden></div>`;
    $('#rsNet').after(k);
    $('#keySave').onclick = async () => {
      try { const key = await radio.exportKey(); const a = document.createElement('a');
        a.href = URL.createObjectURL(new Blob([key], { type: 'application/octet-stream' })); a.download = `meshscout-key-${(radio.self.name || 'radio').replace(/[^a-z0-9]+/gi, '-')}.bin`; a.click();
        toast('Key saved. Keep that file somewhere safe.', 4000); } catch (e) { toast('Backup: ' + e.message); }
    };
    $('#keyLoad').onclick = () => $('#keyFile').click();
    $('#keyFile').onchange = async e => {
      const f = e.target.files[0]; e.target.value = ''; if (!f) return;
      const bytes = new Uint8Array(await f.arrayBuffer());
      if (bytes.length !== 64) return toast('That isn\'t a key backup (it should be 64 bytes)');
      const b = modal(`<h3>Restore this key?</h3><p class="dim small">Your radio becomes the identity in the file. Its current identity is replaced, and people who added the current one will see you as someone new.</p>
        <div class="row" style="margin-top:12px"><button data-close>Cancel</button><button class="primary stop" id="kgo">Restore</button></div>`);
      b.querySelector('#kgo').onclick = async () => { closeModal(); try { await radio.importKey(bytes); toast('Key restored. Your radio is that identity now.', 4000); } catch (err) { toast('Restore: ' + err.message); } };
    };
  }
}

// ---------- region scope + path hash size ----------
S.chanRegion = {};
db.getMeta('chanRegion', {}).then(v => { S.chanRegion = v || {}; }).catch(() => {});
function chanRegionSheet(conv) {
  const box = modal(`<h3>📍 Region for ${esc(convTitle(conv))}</h3>
    <p class="dim small">Some areas' repeaters only pass along messages tagged with their region. Ask locals which name to use. Leave blank to use your radio's default.</p>
    <input id="crName" placeholder="e.g. chicagoland" value="${esc(S.chanRegion[conv] || '')}" autocapitalize="off" autocomplete="off">
    <div class="row" style="margin-top:10px"><button class="primary" id="crSave">Save</button><button data-close>Cancel</button></div>`);
  box.querySelector('#crSave').onclick = async () => {
    const v = box.querySelector('#crName').value.trim().replace(/^#/, '');
    if (v) S.chanRegion[conv] = v; else delete S.chanRegion[conv];
    await db.setMeta('chanRegion', S.chanRegion); closeModal();
    toast(v ? `Messages here will be tagged “${v}”` : 'Using the radio default');
    if (S.conv === conv) openConv(conv);
  };
}
async function renderNetSettings() {
  const el = $('#rsNet'); if (!el || !radio.connected || radio.isMt) return;
  el.innerHTML = '<h2>Network</h2><p class="dim small">Reading…</p>';
  let ns; try { ns = await radio.getNetSettings(); } catch (e) { el.innerHTML = `<h2>Network</h2><p class="dim small">Couldn't read: ${esc(e.message)}</p>`; return; }
  el.innerHTML = `<h2>Network</h2>
    <div class="lcard"><b>Path hash size</b>
      <p class="dim small">How many bytes each repeater adds to your messages. <b>Chicagoland uses 3 bytes</b>, and its bots will tell you to switch if you don't.</p>
      <div class="seg" id="hashSeg">${[1, 2, 3].map(n => `<button data-n="${n}" class="${ns.hashBytes === n ? 'on' : ''}">${n} byte${n > 1 ? 's' : ''}${n === 3 ? ' ✓' : ''}</button>`).join('')}</div>
      ${ns.hashBytes == null ? '<p class="dim small">Your radio didn\'t report this (older firmware: it\'s 1 byte).</p>' : ns.hashBytes !== 3 ? '<p class="small" style="color:#ff8f7e">Not 3 bytes: Chicagoland repeaters and bots expect 3.</p>' : ''}</div>
    <div class="lcard"><b>Default region</b>
      <p class="dim small">Tags everything you send with a region. Repeaters set to only pass a region's traffic need this. Blank = none. You can also set a region per channel from the channel's ⋯ menu.</p>
      ${ns.region === null ? '<p class="dim small">Not supported by this radio\'s firmware.</p>' : `<div class="row"><input id="defRegion" value="${esc(ns.region)}" placeholder="none" autocapitalize="off" autocomplete="off" style="flex:1"><button id="defRegionSave">Save</button></div>`}</div>`;
  el.querySelectorAll('#hashSeg button').forEach(b => b.onclick = () => rsDo(radio.setHashBytes(+b.dataset.n).then(renderNetSettings), `Path hash size: ${b.dataset.n} byte${b.dataset.n > 1 ? 's' : ''}`));
  const sv = el.querySelector('#defRegionSave');
  if (sv) sv.onclick = () => { const v = el.querySelector('#defRegion').value.trim(); rsDo(radio.setDefaultRegion(v).then(renderNetSettings), v ? `Default region: ${v}` : 'Default region cleared'); };
}
function toggleRow(label, help, value, apply) {
  const d = document.createElement('div');
  d.className = 'switch';
  d.innerHTML = `<div>${label}<small>${help}</small></div><button></button>`;
  const b = d.querySelector('button');
  let v = value;
  const paint = () => { b.textContent = v ? 'On' : 'Off'; b.classList.toggle('on', v); };
  b.onclick = async () => {
    b.disabled = true;
    try { await apply(!v); v = !v; paint(); toast(`${label}: ${v ? 'on' : 'off'}`); }
    catch (e) { toast(`${label}: ${e.message || e}`); }
    b.disabled = false;
  };
  paint();
  return d;
}
const rsDo = (p, ok) => p.then(() => { toast(ok); renderRadioSettings(); updateRadioChip(); }).catch(e => toast('Radio: ' + (e.message || e)));
$('#rsNameSave').onclick = () => { const n = $('#rsName').value.trim(); if (n) rsDo(radio.setName(n).then(() => { S.radioName = n; db.setMeta('radio', { deviceId: S.savedDevice, name: n, secretHex: S.secretHex }); }), 'Name saved'); };
$('#rsLocPhone').onclick = () => { if (!S.fix) return toast('No GPS fix yet'); rsDo(radio.setLocation(S.fix.lat, S.fix.lon), 'Location set from phone GPS'); };
$('#rsLocClear').onclick = () => rsDo(radio.setLocation(0, 0), 'Location hidden');
$('#rsSetup').onclick = () => radioSetup(true);
// ---------- dual-boot: reboot into the other firmware ----------
async function switchFirmware() {
  if (!radio.connected) return toast('Connect your radio first');
  const to = radio.isMt ? 'meshcore' : 'meshtastic';
  if (!confirm(`Reboot this radio into ${NET_NAME[to]}? It keeps both setups; you can switch back any time.`)) return;
  let ok = false;
  try { ok = await radio.switchFirmware(); } catch (e) { ok = false; }
  if (!ok) return toast('This radio doesn\'t have the Meshscout dual-boot firmware.', 5000);
  await radio.disconnect().catch(() => {});
  const was = S.radioName || 'your radio';
  const known = S.radioBy && S.radioBy[to];
  setNet(to);
  if (known && !String(known.deviceId).startsWith('tcp:')) {
    // seen this side before: its own pairing is still on the phone, just reconnect
    S.savedDevice = known.deviceId; S.radioName = known.name;
    await db.setMeta('radio', { deviceId: known.deviceId, name: known.name, secretHex: S.secretHex, kind: to });
    updateRadioChip();
    toast(`Rebooting into ${NET_NAME[to]}… reconnecting to ${known.name}`, 6000);
    let tries = 0;
    const again = async () => { if (radio.connected || tries++ > 5) { if (!radio.connected) pairingHelp(to, was); return; } await connectRadio(true); if (!radio.connected) setTimeout(again, 5000); };
    setTimeout(again, 8000);
  } else {
    S.savedDevice = null; S.radioName = null;
    await db.setMeta('radio', { secretHex: S.secretHex });
    updateRadioChip();
    firstSwitchHelp(to);
  }
}
function firstSwitchHelp(to) {
  const box = modal(`<h3>🔁 Rebooting into ${NET_NAME[to]}</h3>
    <p class="small">First time on the ${NET_NAME[to]} side: give it a few seconds, then tap <b>Connect</b>, pick the radio${to === 'meshtastic' ? ' (<b>Meshtastic_xxxx</b>)' : ''} and enter the PIN shown on its screen.</p>
    <p class="dim small">After this, switching reconnects by itself. Each side shows up on your phone as its own device, so you never have to unpair.</p>
    <div class="col"><button class="primary wide" id="fsGo">Connect</button><button data-close>Later</button></div>`);
  box.querySelector('#fsGo').onclick = () => { closeModal(); connectRadio(false); };
}
function pairingHelp(to, name) {
  const box = modal(`<h3>🔁 Rebooting into ${NET_NAME[to]}</h3>
    <p class="small">Your phone still remembers the <b>other</b> firmware's Bluetooth pairing, so it has to forget it first:</p>
    <ol class="small">
      <li>If <b>${esc(name)}</b> is under <b>Paired devices</b> in Bluetooth settings, tap <b>Forget / Unpair</b>. If it isn't there, skip this.</li>
      <li>Tap <b>Connect</b> and pick the radio.</li>
      <li>A pairing prompt pops up: enter the PIN shown on the radio's screen.</li>
    </ol>
    <p class="dim small">You only do this once per switch. Both firmwares keep their own settings.</p>
    <div class="col"><button class="wide" id="phBt">⚙ Open Bluetooth settings</button>
    <button class="primary wide" id="phGo">Connect</button><button data-close>Later</button></div>`);
  box.querySelector('#phBt').onclick = () => BleClient.openBluetoothSettings().catch(() => toast('Open Android Settings → Bluetooth'));
  box.querySelector('#phGo').onclick = () => { closeModal(); connectRadio(false); };
}
$('#rsSwitchFw').onclick = switchFirmware;
$('#rsPreset').onclick = () => { $('#rsFreq').value = '910.525'; $('#rsBw').value = '62.5'; $('#rsSf').value = '7'; $('#rsCr').value = '5'; };
$('#rsRadioSave').onclick = () => {
  const f = parseFloat($('#rsFreq').value), bw = parseFloat($('#rsBw').value), sf = parseInt($('#rsSf').value), cr = parseInt($('#rsCr').value);
  if (!(f > 100 && bw > 0 && sf >= 5 && sf <= 12 && cr >= 5 && cr <= 8)) return toast('Check the values: SF 5–12, CR 5–8');
  if (!confirm(`Set radio to ${f} MHz, ${bw} kHz, SF${sf}, CR${cr}? If these don't match your area, you'll drop off the mesh.`)) return;
  rsDo(radio.setRadio(f, bw, sf, cr), 'Radio settings saved. Reboot the radio to apply.');
};
$('#rsAdvert').onclick = () => rsDo(radio.advert(false), 'Advert sent to nearby nodes');
$('#rsFlood').onclick = () => rsDo(radio.advert(true), 'Flood advert sent across the mesh');
$('#rsClock').onclick = () => rsDo(radio.syncClock(), 'Radio clock set to phone time');
$('#rsReboot').onclick = () => { if (confirm('Reboot the radio? It will disconnect for a few seconds.')) radio.reboot().then(() => toast('Rebooting…')).catch(e => toast(e.message)); };
radio.addEventListener('self', () => { if (S.tab === 'setup') renderRadioSettings(); });
// ---------- first-time radio setup (Chicagoland) ----------
const CHI = { f: 910.525, bw: 62.5, sf: 7, cr: 5, hash: 3 };
async function radioCheck() {
  const me = radio.self; if (!me || radio.isMt) return null;
  let hash = null; try { hash = (await radio.getNetSettings()).hashBytes; } catch (e) {}
  const f = me.radioFreq / 1000, bw = me.radioBw / 1000;
  const issues = [];
  if (Math.abs(f - CHI.f) > 0.002 || Math.abs(bw - CHI.bw) > 0.1 || me.radioSf !== CHI.sf || me.radioCr !== CHI.cr) issues.push(`Radio is on <b>${f.toFixed(3)} MHz · ${bw} kHz · SF${me.radioSf} · CR${me.radioCr}</b>${f < 902 || f > 928 ? ' (that\'s the EU default, so it can\'t hear anything here)' : ''}`);
  if (hash != null && hash !== CHI.hash) issues.push(`Path hash is <b>${hash} byte${hash > 1 ? 's' : ''}</b>`);
  const defName = !me.name || /^[0-9a-f]{6,}$/i.test(me.name) || /^meshcore/i.test(me.name);
  if (defName) issues.push(`Name is <b>${esc(me.name || 'blank')}</b>`);
  return { issues, hash, defName, me };
}
async function mtSetup(manual) {
  const me = radio.self || {}, defName = !me.name || /^Meshtastic [0-9a-f]{4}$/i.test(me.name);
  const issues = [];
  if (!radio.regionSet) issues.push('Region is <b>not set</b>, so the radio won\'t transmit at all');
  if (defName) issues.push(`Name is <b>${esc(me.name || 'blank')}</b>`);
  const key = 'setupDismissMt:' + (S.savedDevice || me.name);
  if (!manual && (!issues.length || await db.getMeta(key, false))) return;
  if (manual && !issues.length) return toast('This Meshtastic radio is already set up ✓');
  const box = modal(`<h3>📻 Set up Meshtastic</h3>
    <p class="dim small">This radio needs a couple of things before it can talk to the Meshtastic mesh:</p>
    <ul class="small">${issues.map(i => `<li>${i}</li>`).join('')}</ul>
    <p class="dim small">Apply sets region <b>US</b> and the <b>LongFast</b> preset (the default most Meshtastic users run), then the radio reboots.</p>
    <label class="small">Your name on Meshtastic</label>
    <input id="msName" value="${esc(defName ? '' : me.name)}" placeholder="e.g. KD9MATT" maxlength="39" autocomplete="off">
    <label class="small">Short name (up to 4 characters)</label>
    <input id="msShort" value="${esc(defName ? '' : (me.shortName || ''))}" placeholder="e.g. MATT" maxlength="4" autocomplete="off">
    <div class="col" style="margin-top:10px"><button class="primary wide" id="msGo">Apply and reboot radio</button>
    <div class="row"><button data-close>Not now</button><button id="msNever">Don't ask for this radio</button></div></div>`);
  box.querySelector('#msNever').onclick = async () => { await db.setMeta(key, true); closeModal(); };
  box.querySelector('#msGo').onclick = async () => {
    const name = box.querySelector('#msName').value.trim(), sh = box.querySelector('#msShort').value.trim();
    if (defName && !name) return toast('Pick a name first');
    const b = box.querySelector('#msGo'); b.disabled = true; b.textContent = 'Setting up…';
    try { await radio.setup({ longName: name || me.name, shortName: sh }); closeModal(); toast('Done. The radio is rebooting with region US / LongFast; it reconnects in a few seconds.', 7000); setTimeout(() => connectRadio(true), 12000); }
    catch (e) { b.disabled = false; b.textContent = 'Apply and reboot radio'; toast('Setup: ' + (e.message || e)); }
  };
}
async function radioSetup(manual) {
  if (radio.isMt) return mtSetup(manual);
  const c = await radioCheck(); if (!c) return;
  const key = 'setupDismiss:' + (S.savedDevice || c.me.name);
  if (!manual && (!c.issues.length || await db.getMeta(key, false))) return;
  if (manual && !c.issues.length) return toast('This radio is already set up for Chicagoland ✓');
  const box = modal(`<h3>📻 Set up this radio</h3>
    <p class="dim small">This radio isn't set up for the Chicagoland MeshCore network yet:</p>
    <ul class="small">${c.issues.map(i => `<li>${i}</li>`).join('')}</ul>
    <p class="dim small">Apply sets <b>910.525 MHz · 62.5 kHz · SF7 · CR5</b> and a <b>3-byte path hash</b>, the Chicagoland standard.</p>
    <label class="small">Your name on the mesh</label>
    <input id="suName" value="${esc(c.defName ? '' : c.me.name)}" placeholder="e.g. KD9MATT" maxlength="31" autocomplete="off">
    <label class="small chk"><input id="suLoc" type="checkbox" ${S.fix ? '' : 'disabled'}> Share my phone's location in adverts</label>
    <div class="col" style="margin-top:10px"><button class="primary wide" id="suGo">Apply and reboot radio</button>
    <div class="row"><button data-close>Not now</button><button id="suNever">Don't ask for this radio</button></div></div>`);
  box.querySelector('#suNever').onclick = async () => { await db.setMeta(key, true); closeModal(); toast('OK. Setup → Radio has a "Run radio setup" button any time.'); };
  box.querySelector('#suGo').onclick = async () => {
    const btn = box.querySelector('#suGo'), name = box.querySelector('#suName').value.trim(), loc = box.querySelector('#suLoc').checked;
    if (c.defName && !name) return toast('Pick a name first');
    btn.disabled = true;
    const step = t => { btn.textContent = t; };
    try {
      if (name && name !== c.me.name) { step('Setting name…'); await radio.setName(name); S.radioName = name; }
      if (loc && S.fix) { step('Setting location…'); await radio.setLocation(S.fix.lat, S.fix.lon); }
      if (c.hash != null && c.hash !== CHI.hash) { step('Setting path hash…'); await radio.setHashBytes(CHI.hash); }
      step('Syncing clock…'); await radio.syncClock().catch(() => {});
      step('Setting radio…'); await radio.setRadio(CHI.f, CHI.bw, CHI.sf, CHI.cr);
      step('Rebooting…');
      // The radio drops the link as it reboots, so the reply may never come: don't wait for it.
      Promise.race([radio.reboot(), new Promise(r => setTimeout(r, 1500))]).catch(() => {});
      closeModal(); toast('Done. The radio is rebooting onto the Chicagoland settings; reconnecting in a few seconds…', 7000);
      let tries = 0;
      const again = async () => { if (radio.connected || tries++ > 4) return; await connectRadio(true); if (!radio.connected) setTimeout(again, 6000); };
      setTimeout(again, 10000);
    } catch (e) { btn.disabled = false; btn.textContent = 'Apply and reboot radio'; toast('Setup: ' + (e.message || e)); }
  };
}
radio.addEventListener('connected', () => setTimeout(() => radioSetup(false).catch(() => {}), 1500));

setInterval(() => {
  if (S.mapping && S.settings.syncLoc && radio.connected && fixFresh()) radio.setLocation(S.fix.lat, S.fix.lon).catch(() => {});
}, 300000);

// ================= wiring =================
$('#radioChip').onclick = async () => {
  if (radio.connected) {
    if (S.mapping) return toast('Stop mapping before disconnecting');
    if (confirm(`Disconnect from ${S.radioName}?`)) await radio.disconnect();
  } else connectRadio(false);
};
$$('.mapBtn').forEach(b => b.onclick = () => S.mapping ? stopMapping() : startMapping());
$$('.pingBtn').forEach(b => b.onclick = () => doPing());
// 🧭: the map turns with the phone (compass), like Google Maps; tap again for north-up
S.compass = false;
$('#bigMapBtn').onclick = () => setBigMap(!document.body.classList.contains('bigmap'));
$('#compassBtn').onclick = () => {
  S.compass = !S.compass;
  $('#compassBtn').classList.toggle('on', S.compass);
  try {
    if (S.compass) { map.compassBearing.enable(); toast('Map turns with your phone. Tap 🧭 again for north-up.'); }
    else { map.compassBearing.disable(); map.setBearing(0); }
  } catch (e) { S.compass = false; $('#compassBtn').classList.remove('on'); toast('This phone has no compass the app can use'); }
};
$('#followBtn').onclick = () => {
  S.follow = true; $('#followBtn').classList.add('on');
  if (S.fix) map.setView([S.fix.lat, S.fix.lon], Math.max(map.getZoom(), 14));
};
$('#layersBtn').onclick = () => { $('#layerMenu').hidden = !$('#layerMenu').hidden; };
map.on('click', () => { $('#layerMenu').hidden = true; });
function renderPalettes() {
  const ld = $('#legDead'); if (ld) ld.style.background = deadColor();
  $('#palPick').innerHTML = Object.entries(PALETTES).map(([k, p]) => `<button data-pal="${k}" class="${S.settings.palette === k ? 'on' : ''}"><i style="background:${paletteCss(k)}"></i>${esc(p.name)}</button>`).join('');
}
function applyPalette() {
  setPalette(S.settings.palette); renderPalettes();
  heat.redraw(); heatMini.redraw(); drawPoints(); renderTiles && renderTiles(); widgetsSoon && widgetsSoon();
}
$('#palPick').onclick = e => { const b = e.target.closest('[data-pal]'); if (b) { S.settings.palette = b.dataset.pal; saveSettings(); applyPalette(); } };
$('#baseSeg').onclick = e => { const b = e.target.closest('button'); if (b) { setBase(b.dataset.v); saveSettings(); } };
$('#showToggles').onclick = e => {
  const b = e.target.closest('button'); if (!b) return;
  S.settings.show[b.dataset.k] = !S.settings.show[b.dataset.k];
  saveSettings(); applyShow();
  if (b.dataset.k === 'rx') drawPoints();
};
$('#scopeSeg').onclick = e => {
  const b = e.target.closest('button'); if (!b) return;
  S.settings.scope = b.dataset.v;
  if (b.dataset.v === 'all') S.viewSession = null;
  saveSettings(); applyShow(); drawPoints(); renderStats();
};
function fitTo(pts) {
  const ll = pts.map(p => [p.lat, p.lon]);
  if (ll.length) { map.fitBounds(ll, { padding: [40, 40], maxZoom: 16 }); mini.fitBounds(ll, { maxZoom: 14 }); }
}


// ================= live view =================
async function httpJson(url) {
  if (native) {
    const r = await CapacitorHttp.get({ url, responseType: 'json', connectTimeout: 15000, readTimeout: 30000 });
    if (r.status !== 200) throw new Error('HTTP ' + r.status);
    return typeof r.data === 'string' ? JSON.parse(r.data) : r.data;
  }
  const r = await fetch(url); if (!r.ok) throw new Error('HTTP ' + r.status); return r.json();
}
const live = createLive({
  S, radio, Native, native, httpJson, db, toast, esc, saveSettings, advertPrompt: () => advertPrompt(), regionName, net: () => S.net, onServers: () => renderRegionPicker(), openRegions: () => openRegions(),
  notify: (title, body) => { if (native && S.settings.notify && (document.hidden || S.tab !== 'live')) LocalNotifications.schedule({ notifications: [{ id: notifId++, title, body }] }).catch(() => {}); },
});

// ================= packet waterfall =================
const wf = createWaterfall({ radio, S, esc, nameFor: h => { const r = findRep(h); return r && r.name ? r.name : null; } });
$('#liveWf').onclick = () => wf.open();
wf.mountMini($('#wfMini'), () => S.tab === 'dash');
$('#miniWrap .miniBtns').addEventListener('click', e => e.stopPropagation());

// ================= setup tabs =================
$('#setupSeg').onclick = e => {
  const b = e.target.closest('button'); if (!b) return;
  $$('#setupSeg button').forEach(x => x.classList.toggle('on', x === b));
  $('#setupApp').hidden = b.dataset.v !== 'app'; $('#setupRadio').hidden = b.dataset.v !== 'radio';
  if (b.dataset.v === 'radio') renderRadioSettings();
};
$('#rsConnect').onclick = () => connectRadio(false, { ble: true }).then(renderRadioSettings);
$('#netConnect').onclick = async () => {
  const host = $('#netHost').value.trim().replace(/^tcp:\/\//, ''), port = +($('#netPort').value || 5000);
  if (!host) { toast('Enter the radio\'s address'); return; }
  S.settings.netHost = host; S.settings.netPort = port; saveSettings();
  if (radio.connected) await radio.disconnect().catch(() => {});
  await connectRadio(false, { net: { host, port } }); renderRadioSettings();
};
$('#netHost').value = S.settings.netHost || ''; $('#netPort').value = S.settings.netPort || 5000;
function renderRegionPicker() {
  for (const el of [$('#regionPick'), $('#regionPickModal')]) if (el) fillRegionPicker(el);
}
function openRegions() {
  if (S.net === 'meshtastic') return toast('Regional feeds are MeshCore only. Tap the Meshtastic pill to switch to MeshCore.');
  const box = modal(`<h3>🌐 Live regions</h3><p class="dim small">Pulled from the internet (regional CoreScope servers). Pick up to 4. Your radio sends nothing to them.</p><div id="regionPickModal"></div><button data-close class="wide" style="margin-top:10px">Done</button>`);
  const el = box.querySelector('#regionPickModal'); fillRegionPicker(el); el.onclick = regionClick;
}
function fillRegionPicker(el) {
  const on = new Set((S.settings.scopeUrls || []).map(u => u.replace(/\/+$/, '')));
  const custom = [...on].filter(u => !REGIONS.some(r => r.url === u)).map(u => ({ url: u, name: regionName(u), area: 'Custom server', custom: true }));
  const status = u => { const x = live && live.servers && live.servers.get(u); return !x ? '' : x.state === 'open' ? '<span class="rgOk">● live</span>' : x.state === 'error' ? '<span class="rgErr">● can\'t reach</span>' : '<span class="meta">● connecting</span>'; };
  const row = r => `<div class="switch rgRow"><div>${esc(r.name)} ${on.has(r.url) ? status(r.url) : ''}<small>${esc(r.area)}</small></div><button data-rg="${esc(r.url)}" class="${on.has(r.url) ? 'on' : ''}">${on.has(r.url) ? 'On' : 'Off'}</button></div>`;
  el.innerHTML = `<p class="menuHead">United States</p>${REGIONS.filter(r => r.us).map(row).join('')}<p class="menuHead">Elsewhere</p>${REGIONS.filter(r => !r.us).map(row).join('')}${custom.length ? '<p class="menuHead">Custom</p>' + custom.map(row).join('') : ''}`;
}
$('#regionPick').onclick = e => regionClick(e);
function regionClick(e) {
  const b = e.target.closest('[data-rg]'); if (!b) return;
  const u = b.dataset.rg, list = new Set(S.settings.scopeUrls || []);
  if (list.has(u)) list.delete(u); else list.add(u);
  if (list.size > 4) { toast('Up to 4 regions at once, to save battery and data'); return; }
  S.settings.scopeUrls = [...list]; saveSettings(); renderRegionPicker(); live.paintSrc(); live.reconnect();
  toast(list.has(u) ? `${regionName(u)} added` : `${regionName(u)} removed`);
}
$('#scopeSave').onclick = () => {
  const v = $('#scopeUrl').value.trim().replace(/\/+$/, '');
  if (!/^https?:\/\/[^ ]+$/.test(v)) return toast('Enter a full address, like https://corescope.example.org');
  const list = new Set(S.settings.scopeUrls || []); list.add(v);
  S.settings.scopeUrls = [...list]; saveSettings(); $('#scopeUrl').value = ''; renderRegionPicker(); live.paintSrc(); live.reconnect(); toast('Server added');
};



// ================= adverts =================
function advertPrompt() {
  if (needRadio()) return;
  if (radio.isMt) {
    radio.advert().then(() => toast('Node info sent. Nearby Meshtastic nodes will update you.')).catch(e => toast('Failed: ' + e.message));
    return;
  }
  const me = radio.self || {};
  const hasLoc = !!(me.advLat || me.advLon);
  const box = modal(`<h3>📣 Send an advert</h3><p class="dim small">Tells other nodes you're here, so they can add you and DM you. Meshscout then shows where it was heard.</p>
    <button class="opt" data-a="zero"><b>Zero-hop advert</b><span>Only nodes in direct range hear it. Repeaters don't pass it on. Quick and light on the mesh.</span></button>
    <button class="opt" data-a="flood"><b>Flood advert</b><span>Repeaters pass it across the whole mesh, so everyone can find you. Use it now and then, not constantly.</span></button>
    <label class="switch" style="border:0"><div>Include my current location<small>${hasLoc ? 'Your advert currently shares ' + (me.advLat / 1e6).toFixed(3) + ', ' + (me.advLon / 1e6).toFixed(3) + '.' : 'Your advert currently has no location.'} Turn on to update it from your phone's GPS first.</small></div><input type="checkbox" id="advLoc" ${hasLoc ? 'checked' : ''} style="width:26px;min-height:26px"></label>
    <button data-close class="wide">Cancel</button>`);
  const go = async flood => {
    const withLoc = box.querySelector('#advLoc').checked;
    closeModal();
    try {
      if (withLoc && S.fix) await radio.setLocation(S.fix.lat, S.fix.lon);
      if (!withLoc && hasLoc) await radio.setLocation(0, 0);
      const origin = S.fix ? { lat: S.fix.lat, lon: S.fix.lon } : (radio.self && radio.self.advLat ? { lat: radio.self.advLat / 1e6, lon: radio.self.advLon / 1e6 } : null);
      showTab('live');
      live.trackAdvert(radio.selfKeyHex, origin, flood);
      await radio.advert(flood);
      toast(flood ? 'Flood advert sent. Watch it spread…' : 'Zero-hop advert sent');
    } catch (e) { toast('Advert failed: ' + (e.message || e)); }
  };
  box.querySelector('[data-a="zero"]').onclick = () => go(false);
  box.querySelector('[data-a="flood"]').onclick = () => go(true);
}
$('#qAdvert').onclick = advertPrompt;
$('#qLive').onclick = () => showTab('live');
$('#qChat').onclick = () => showTab('chat');
$('#rsAdvert').onclick = () => advertPrompt();
$('#rsFlood').onclick = () => advertPrompt();


// ---------- switching networks ----------
function setNet(net, why) {
  if (net !== 'meshcore' && net !== 'meshtastic') return;
  const changed = S.net !== net;
  S.net = net;
  db.setMeta('net', net);
  document.body.classList.toggle('net-mt', net === 'meshtastic');
  $('#netPill').textContent = NET_NAME[net];
  if (!changed) return;
  S.conv = null; $('#thread').hidden = true; $('#convList').hidden = false;
  S.viewSession = null;
  if (net === 'meshtastic' && S.chatPane === 'regional') setChatPane('chats');
  drawPoints(); drawReps(); drawContacts(); renderStats(); renderSessions(); renderReps(); renderDashMsgs(); renderBadge(); renderFeed(); renderHeard(); renderConvs(); renderContacts();
  if (live) live.setNet(net);
  updateWidgets(true);
  if (why) toast(why);
}
$('#netPill').onclick = () => {
  const other = S.net === 'meshcore' ? 'meshtastic' : 'meshcore';
  if (radio.connected && radio.kind !== other) {
    if (!confirm(`Your ${NET_NAME[radio.kind]} radio is connected. View your ${NET_NAME[other]} history anyway? Live traffic will keep coming from the connected radio.`)) return;
  }
  setNet(other, `Showing ${NET_NAME[other]}`);
};

// ================= home-screen widgets =================
S.widgets = { live: 0, status: 0, messages: 0, mapping: 0 };
async function refreshWidgetCounts() {
  if (!native) return;
  try { S.widgets = await Native.widgetCounts(); } catch (e) { /* older build */ }
  if (S.widgets.live && live) live.start(); // live widget wants regional traffic too
}
function msgLine(m) {
  const where = m.conv.startsWith('dm:') ? 'DM' : chanLabel(m.conv.slice(3));
  const who = m.dir === 'out' ? 'You' : (m.sender || '?');
  return `${fmtTime(m.t)}  ${who} · ${where}: ${m.text}`;
}
let widgetBusy = false, widgetLastMap = 0;
async function updateWidgets(force) {
  if (!native || widgetBusy) return;
  const any = S.widgets.live + S.widgets.status + S.widgets.messages + S.widgets.mapping;
  if (!any) return;
  widgetBusy = true;
  try {
    const bp = battPct(radio.battery);
    const drive = S.session ? S.points.filter(p => p.session === S.session.id && p.kind === 'tx') : [];
    const ok = drive.filter(p => p.heard && p.heard.length).length;
    const now = Date.now();
    const heard15 = [...S.heard.values()].filter(h => now - h.t < 15 * 60000).length;
    const lst = live ? live.st : null;
    const rate = lst ? lst.pkt.filter(t => now - t < 60000).length : S.pktTimes.length;
    const data = {
      asof: 'as of ' + fmtTime(now),
      liveTitle: S.settings.liveSource === 'radio' ? 'Meshscout · my radio' : 'Meshscout · Live',
      rate: rate ? `${rate}/min` : '',
      messages: S.messages.filter(inNet.msg).slice(-5).reverse().map(msgLine),
      statusTitle: radio.connected ? `${S.radioName}` : (S.radioName ? `${S.radioName} · offline` : 'Radio offline'),
      statusBig: radio.connected ? `${bp != null ? bp + '%' : '–'}${S.stats && S.stats.noiseFloor != null ? '  ' + S.stats.noiseFloor + ' dBm' : ''}` : '–',
      statusSmall: radio.connected ? `${S.pktTimes.filter(t => now - t < 60000).length} pkt/min · ${heard15} repeaters heard · ${fmtTime(now)}` : 'Open Meshscout to connect',
      mapping: S.mapping,
      mapLine: S.mapping ? `${drive.length} pings · ${drive.length ? Math.round(ok / drive.length * 100) : 0}% heard` : `Idle · ${S.sessions.length} drives saved`,
    };
    let mapPng = null;
    if (S.widgets.live && (force || now - widgetLastMap > 55000)) {
      const center = S.fix || (lst && lst.started ? { lat: live.map.getCenter().lat, lon: live.map.getCenter().lng } : { lat: 42.6, lon: -87.85 });
      const nodes = lst ? [...lst.nodes.values()].filter(n => n.lat != null && (n.lat || n.lon) && netOfId(n.key) === S.net).map(n => ({ lat: n.lat, lon: n.lon, repeater: /repeat|^2$/i.test(String(n.role)), recent: now - (lst.last.get(n.key) || 0) < 600000 })) : [];
      for (const r of S.reps.values()) if (r.lat != null && !r.hidden && inNet.rep(r)) nodes.push({ lat: r.lat, lon: r.lon, repeater: true, recent: false });
      mapPng = await renderMap({ center, zoom: S.settings.widgetZoom || 9, nodes, recent: lst ? lst.recent.filter(r => (r.net || 'meshcore') === S.net) : [], me: S.fix });
      widgetLastMap = now;
    }
    await Native.updateWidgets({ data: JSON.stringify(data), mapPng });
  } catch (e) { console.warn('widgets', e); }
  widgetBusy = false;
}
setInterval(() => updateWidgets(false), 60000);
setInterval(refreshWidgetCounts, 300000);
let widgetSoon;
const widgetsSoon = () => { clearTimeout(widgetSoon); widgetSoon = setTimeout(() => updateWidgets(false), 3000); };
radio.addEventListener('message', widgetsSoon);
radio.addEventListener('connected', widgetsSoon);
radio.addEventListener('disconnected', widgetsSoon);

// meshmap:// addresses from widget taps
function handleAppUrl(url) {
  const m = /^meshmap:\/\/([^/]+)\/([^/?#]+)/i.exec(url || ''); if (!m) return false;
  const [, kind, what] = m;
  if (kind === 'tab') showTab(what);
  if (kind === 'mapping') {
    if (what === 'start' && !S.mapping) startMapping().then(() => updateWidgets(true));
    if (what === 'stop' && S.mapping) stopMapping().then(() => updateWidgets(true));
    showTab('map');
  }
  return true;
}
if (native) {
  CapApp.addListener('appUrlOpen', d => handleAppUrl(d.url));
  CapApp.getLaunchUrl().then(r => { if (r && r.url) setTimeout(() => /^meshcore:/i.test(r.url) ? handleMeshcoreLink(r.url) : handleAppUrl(r.url), 800); }).catch(() => {});
}

// ================= startup =================
const SEED_REPS = [{ id: '666CD9', name: 'K0CKS Mt Pleasant', lat: 42.7523, lon: -87.8381, seen: 0, source: 'manual' }];

async function loadAll() {
  const [pts, reps, sessions, msgs] = await Promise.all([db.all('points'), db.all('repeaters'), db.all('sessions'), db.all('messages')]);
  S.points = pts.sort((a, b) => a.t - b.t);
  S.reps = new Map(reps.map(r => [r.id, r]));
  S.sessions = sessions.sort((a, b) => b.start - a.start);
  S.messages = msgs.sort((a, b) => a.t - b.t);
  S.msgByKey = new Map(S.messages.filter(m => m.key).map(m => [m.key, m]));
  drawPoints(); drawReps(); drawContacts(); renderStats(); renderSessions(); renderReps(); renderData(); renderDashMsgs(); renderBadge(); renderFeed(); renderHeard();
}

// If Android closed MeshMap mid-drive (it can, to free memory while you're in
// another app), pick the same drive back up as soon as the radio reconnects.
async function resumeMapping() {
  const a = await db.getMeta('activeMap', null);
  if (!a || S.mapping || Date.now() - a.t > 30 * 60000) return;
  const sess = S.sessions.find(x => x.id === a.session);
  if (!sess || !radio.connected) return;
  await startMapping(sess);
  if (S.mapping) toast('Android closed Meshscout in the background. Mapping picked back up on the same drive.', 5000);
}

async function init() {
  $('#version').textContent = 'Meshscout ' + __VERSION__;
  S.settings = { ...DEFAULTS, ...(await db.getMeta('settings', {})) };
  S.settings.show = { ...DEFAULTS.show, ...(S.settings.show || {}) };
  if (S.settings.scopeUrl && !(await db.getMeta('settings', {})).scopeUrls) S.settings.scopeUrls = [S.settings.scopeUrl];
  delete S.settings.scopeUrl;
  if ((await db.getMeta('settings', {})).spotKeep === undefined) S.settings.newestWins = false;   // the per-spot limit replaces it
  if (!(await db.getMeta('seeded', false))) { await db.putMany('repeaters', SEED_REPS); await db.setMeta('seeded', true); }
  const saved = await db.getMeta('radio', null);
  if (saved) { S.savedDevice = saved.deviceId || null; S.radioName = saved.name || null; S.secretHex = saved.secretHex || null; }
  S.radioBy = await db.getMeta('radioBy', {}) || {};
  S.radioKey = await db.getMeta('radioKey', null);
  S.channelsBy = await db.getMeta('channelsBy', null) || { meshcore: await db.getMeta('channels', []) };
  S.contactsBy = await db.getMeta('contactsBy', null) || { meshcore: await db.getMeta('contacts', []) };
  S.channels = [...(S.channelsBy.meshcore || []), ...(S.channelsBy.meshtastic || [])];
  S.contacts = [...(S.contactsBy.meshcore || []), ...(S.contactsBy.meshtastic || [])];
  S.net = await db.getMeta('net', 'meshcore');
  document.body.classList.toggle('net-mt', S.net === 'meshtastic');
  $('#netPill').textContent = NET_NAME[S.net];
  heat.options.radiusM = heatMini.options.radiusM = S.settings.heatMi * 1609.34;
  setPalette(S.settings.palette); renderPalettes();
  heat.setOpacity(S.settings.heatOpacity); heatMini.setOpacity(Math.min(1, S.settings.heatOpacity * 0.9));
  $('#heatOpacity').replaceChildren(stepper({ key: 'heatOpacity', label: 'Coverage opacity', min: 0.1, max: 1, step: 0.05, fmt: v => Math.round(v * 100) + '%',
    onSet: v => { heat.setOpacity(v); heatMini.setOpacity(Math.min(1, v * 0.9)); saveSettings(); } }));
  setBase(S.settings.base);
  buildSettings();
  await loadAll();
  applyShow();
  if (S.points.length) fitTo(S.points);
  updateRadioChip();
  startGps(false).catch(e => { $('#gpsText').textContent = 'GPS unavailable'; console.warn(e); });
  if (S.savedDevice && native) connectRadio(true).then(resumeMapping);
  refreshWidgetCounts().then(() => setTimeout(() => updateWidgets(true), 4000));
  window.__meshmap = { S, radio, showTab, openConv, live, drawPoints, map, pingShot, drawReps }; // for testing
}
init();


// ---------- ham repeaters ----------
const ham = { list: null, band: 'all', q: '', loading: false };
async function hamData() {
  if (!ham.list) { const c = await db.getMeta('hamReps', null); ham.list = c ? c.list : []; ham.t = c ? c.t : 0; }
  return ham.list;
}
async function hamDownload() {
  if (ham.loading) return; ham.loading = true;
  $('#hamStatus').textContent = 'Downloading the repeater list (a few MB)…';
  try {
    const list = await downloadHam();
    ham.list = list; ham.t = Date.now();
    await db.setMeta('hamReps', { t: ham.t, list });
    toast(`Saved ${list.length.toLocaleString()} repeaters for offline use`);
  } catch (e) { toast('Could not download: ' + (e.message || e)); }
  ham.loading = false; renderHam(); if (S.settings.show.ham) drawHamMap();
}
async function renderHam() {
  const list = await hamData();
  const here = S.fix || (map && map.getCenter && { lat: map.getCenter().lat, lon: map.getCenter().lng });
  $('#hamStatus').innerHTML = list.length
    ? `${list.length.toLocaleString()} repeaters saved ${ham.t ? 'on ' + new Date(ham.t).toLocaleDateString() : ''} · works offline. ${S.fix ? 'Nearest to you first.' : 'No GPS fix, so sorted from the map center.'}`
    : 'No repeater list on this phone yet. Download it once while you have internet; after that it works offline.';
  if (!list.length) { $('#hamList').innerHTML = EMERGENCY_HTML; return; }
  const q = ham.q.trim().toLowerCase();
  let rows = list.filter(r => r.on || q);
  if (ham.band === '2m' || ham.band === '70cm') rows = rows.filter(r => hamBand(r) === ham.band);
  if (ham.band === 'fm') rows = rows.filter(r => !hamDigital(r));
  if (q) rows = rows.filter(r => (r.call + ' ' + r.city + ' ' + r.rx.toFixed(3)).toLowerCase().includes(q));
  rows = rows.map(r => ({ r, d: here ? hamDist(here, r) : 0 })).sort((a, b) => a.d - b.d).slice(0, 40);
  $('#hamList').innerHTML = (q ? '' : EMERGENCY_HTML) + (rows.length ? rows.map(x => hamRow(x.r, here)).join('') : '<p class="dim">No matches.</p>');
}
function drawHamMap() {
  hamLayer.clearLayers();
  if (!ham.list) { hamData().then(() => ham.list.length && drawHamMap()); return; }
  if (map.getZoom() < 8) return;
  const b = map.getBounds().pad(0.2), here = S.fix;
  // repeaters at the same spot (often one club site) share one marker
  const groups = new Map();
  for (const r of ham.list) {
    if (!r.on || !b.contains([r.lat, r.lon])) continue;
    const k = r.lat.toFixed(3) + ',' + r.lon.toFixed(3);
    (groups.get(k) || groups.set(k, []).get(k)).push(r);
  }
  let n = 0;
  for (const g of groups.values()) {
    if (++n > 250) break;
    g.sort((x, y) => x.rx - y.rx);
    const r = g[0], multi = g.length > 1, allDig = g.every(hamDigital);
    L.marker([r.lat, r.lon], { icon: L.divIcon({ className: 'hamIcon', html: `<span>${allDig ? 'D' : '📻'}</span>${multi ? `<b class="hamCount">${g.length}</b>` : ''}`, iconSize: [22, 22], iconAnchor: [11, 11] }) })
      .bindTooltip(`${esc(r.call)} ${g.map(x => x.rx.toFixed(3)).join(' · ')}`, { direction: 'top', className: 'rlab', offset: [0, -8] })
      .on('click', () => openInfo(multi
        ? `<div class="hamGroupHead"><b>${g.length} repeaters at this spot</b><div class="hamJump">${g.map((x, i) => `<button data-jump="${i}">${x.rx.toFixed(3)}${hamDigital(x) ? ' ' + esc(x.mode) : ''}</button>`).join('')}</div></div>` + g.map((x, i) => `<div id="hj${i}">${hamCard(x, S.fix || here)}</div>`).join('<hr class="hamSep">')
        : hamCard(r, S.fix || here), [r.lat, r.lon]))
      .addTo(hamLayer);
  }
}
$('#infoSheet').addEventListener('click', e => { const j = e.target.closest('[data-jump]'); if (!j) return; const el = $('#hj' + j.dataset.jump); if (el) $('#infoSheet').scrollTo({ top: el.offsetTop - 50, behavior: 'smooth' }); });
map.on('moveend', () => { if (S.settings.show.ham) drawHamMap(); });
$('#qDrives').onclick = () => showTab('log');
$('#hamUpdate').onclick = hamDownload;
$('#hamSearch').oninput = e => { ham.q = e.target.value; renderHam(); };
$('#hamBand').onclick = e => { const b = e.target.closest('[data-b]'); if (!b) return; ham.band = b.dataset.b; $$('#hamBand button').forEach(x => x.classList.toggle('on', x === b)); renderHam(); };

// ---------- prep: guide, plants, tools, pantry, ICE ----------
function renderGuide() {
  const q = ($('#guideSearch').value || '').trim().toLowerCase();
  const strip = h => h.replace(/<[^>]+>/g, ' ').toLowerCase();
  const items = GUIDE.filter(g => !q || g.title.toLowerCase().includes(q) || strip(g.html).includes(q));
  $('#guideList').innerHTML = items.length ? items.map(g => `<details class="gSec" ${q ? 'open' : ''}><summary><span>${g.icon}</span>${esc(g.title)}</summary><div class="gBody">${g.html}</div></details>`).join('') : '<p class="dim">Nothing matches.</p>';
}
$('#guideSearch').oninput = renderGuide;
let plantRegion = null;
function renderPlants() {
  const sel = $('#plantRegion');
  if (!sel.options.length) {
    sel.innerHTML = PLANT_REGIONS.map(r => `<option value="${r.id}">${esc(r.name)}</option>`).join('');
    db.getMeta('plantRegion', null).then(v => { plantRegion = v || regionFor(S.fix && S.fix.lat, S.fix && S.fix.lon); sel.value = plantRegion; renderPlants(); });
    return;
  }
  const q = $('#plantSearch').value.trim();
  $('#plantList').innerHTML = plantsHtml(plantRegion || sel.value, q);
  if (q) $$('#plantList details').forEach(d => d.open = true);
}
$('#plantRegion').onchange = e => { plantRegion = e.target.value; db.setMeta('plantRegion', plantRegion); renderPlants(); };
$('#plantSearch').oninput = renderPlants;
let prepPane = 'guide';
function showPrep(p) {
  prepPane = p;
  $$('#prepSeg button').forEach(x => x.classList.toggle('on', x.dataset.p === p));
  $$('.prepPane').forEach(x => x.hidden = x.id !== 'pp-' + p);
  if (p === 'guide') renderGuide(); if (p === 'plants') renderPlants(); if (p === 'tools') renderCalcs();
  if (p === 'pantry') renderPantry(); if (p === 'ice') renderIce();
}
$('#prepSeg').onclick = e => { const b = e.target.closest('[data-p]'); if (b) showPrep(b.dataset.p); };

// calculators (sliders + arrow steppers)
const calc = { people: 2, days: 14, kcal: 2000, gal: 1, bleachGal: 5, bleachPct: 6, cloudy: false };
let calcBuilt = false;
function renderCalcs() {
  if (!calcBuilt) {
    calcBuilt = true;
    const st = (key, label, min, max, step, fmt, out) => stepper({ key, label, min, max, step, fmt, obj: calc, onSet: out });
    $('#calcFood').append(
      st('people', 'People', 1, 12, 1, v => v, foodOut), st('days', 'Days', 1, 90, 1, v => v + ' days', foodOut),
      st('kcal', 'Calories per person per day', 1200, 3500, 100, v => v.toLocaleString(), foodOut), st('gal', 'Water per person per day', 0.5, 2, 0.25, v => v + ' gal', foodOut));
    $('#calcBleach').append(st('bleachGal', 'Gallons of water', 1, 55, 1, v => v + ' gal', bleachOut));
    const seg = document.createElement('div'); seg.className = 'seg'; seg.style.cssText = 'display:grid;grid-template-columns:repeat(4,1fr);margin-top:8px';
    seg.innerHTML = `<button data-pct="6" class="on">6%</button><button data-pct="8.25">8.25%</button><button data-cl="0" class="on">Clear</button><button data-cl="1">Cloudy / icy</button>`;
    seg.onclick = e => { const b = e.target.closest('button'); if (!b) return; if (b.dataset.pct) { calc.bleachPct = +b.dataset.pct; seg.querySelectorAll('[data-pct]').forEach(x => x.classList.toggle('on', x === b)); } else { calc.cloudy = b.dataset.cl === '1'; seg.querySelectorAll('[data-cl]').forEach(x => x.classList.toggle('on', x === b)); } bleachOut(); };
    $('#calcBleach').append(seg);
  }
  foodOut(); bleachOut();
}
function foodOut() {
  const pd = calc.people * calc.days, kcal = pd * calc.kcal, water = pd * calc.gal;
  // rough split of calories across cheap shelf-stable staples
  const rice = kcal * 0.40 / 1650, beans = kcal * 0.20 / 1550, oats = kcal * 0.15 / 1700, pb = kcal * 0.15 / 2700, meat = kcal * 0.10 / 400;
  const r1 = v => v < 10 ? v.toFixed(1) : Math.round(v);
  $('#calcFoodOut').innerHTML = `<div class="calcOut"><table class="gTbl">
    <tr><th>Water</th><td><span class="calcBig">${r1(water)} gal</span><div class="dim small">About ${Math.ceil(water / 5)} five-gallon jugs, or ${Math.ceil(water / 7)} seven-gallon containers.</div></td></tr>
    <tr><th>Calories</th><td><span class="calcBig">${Math.round(kcal).toLocaleString()}</span><div class="dim small">${calc.people} × ${calc.days} days × ${calc.kcal.toLocaleString()}</div></td></tr>
    <tr><th>One way to get there</th><td>
      <b>${r1(rice)} lb</b> white rice<br><b>${r1(beans)} lb</b> dry beans (or ${Math.ceil(beans * 3.5)} cans)<br><b>${r1(oats)} lb</b> oats<br>
      <b>${Math.ceil(pb)} jars</b> peanut butter (16 oz)<br><b>${Math.ceil(meat)} cans</b> meat or fish (12 oz)
      <div class="dim small">Approximate. Add salt, cooking oil, sugar or honey, vitamins, coffee or tea, and anything kids, pets or diets need. Store what you actually eat and rotate it (Pantry tab).</div></td></tr>
  </table></div>`;
}
function bleachOut() {
  const g = calc.bleachGal * (calc.cloudy ? 2 : 1), six = calc.bleachPct === 6;
  const drops = g * (six ? 8 : 6), tsp = g * (six ? 1 / 12 : 1 / 16);
  const tspTxt = t => { const f = [[1 / 8, '⅛'], [1 / 4, '¼'], [1 / 3, '⅓'], [1 / 2, '½'], [2 / 3, '⅔'], [3 / 4, '¾']]; const w = Math.floor(t + 1e-9), r = t - w; let best = ''; let bd = 1; for (const [v, n] of f) if (Math.abs(r - v) < bd) { bd = Math.abs(r - v); best = n; } if (r < 0.06) best = ''; if (r > 0.9) return (w + 1) + ' tsp'; return (w ? w + (best ? ' ' : '') : '') + best + ' tsp'; };
  $('#calcBleachOut').innerHTML = `<div class="calcOut"><span class="calcBig">${g <= 4 ? Math.round(drops) + ' drops' : 'about ' + tspTxt(tsp)}</span>
    <span class="dim"> of ${calc.bleachPct}% <b>unscented</b> bleach for ${calc.bleachGal} gal${calc.cloudy ? ' (doubled for cloudy or icy water)' : ''}</span>
    <p class="small">Stir and wait <b>30 minutes</b>. It should smell faintly of chlorine. If not, add the same dose again and wait 15 more minutes. Filter cloudy water through cloth first. Doses follow the EPA chart.</p></div>`;
}

// pantry
let pantry = null;
async function pantryLoad() { if (!pantry) pantry = await db.getMeta('pantry', []); return pantry; }
const pantrySave = () => db.setMeta('pantry', pantry);
const daysLeft = d => d ? Math.ceil((new Date(d + 'T12:00:00') - Date.now()) / 86400000) : null;
async function renderPantry() {
  await pantryLoad();
  const list = [...pantry].sort((a, b) => (a.exp || '9999') < (b.exp || '9999') ? -1 : 1);
  $('#pantryList').innerHTML = list.length ? list.map(it => {
    const d = daysLeft(it.exp), cls = d == null ? '' : d < 0 ? 'expired' : d <= 30 ? 'soon' : '';
    const when = d == null ? 'No expiration' : d < 0 ? `Expired ${-d} day${d === -1 ? '' : 's'} ago` : d === 0 ? 'Expires today' : `Expires in ${d} day${d === 1 ? '' : 's'} · ${new Date(it.exp + 'T12:00:00').toLocaleDateString()}`;
    return `<div class="pItem ${cls}"><div class="pMain"><b>${esc(it.name)}</b><span class="pWhen">${esc([it.qty && (it.qty + ' ' + (it.unit || '')), it.where].filter(Boolean).join(' · '))}</span><div class="pWhen">${when}</div></div><button data-pdel="${it.id}">Used</button></div>`;
  }).join('') : '<p class="dim">Nothing tracked yet. Add what you have stored below.</p>';
  pantryBadge();
}
async function pantryBadge() {
  await pantryLoad();
  const n = pantry.filter(it => { const d = daysLeft(it.exp); return d != null && d <= 30; }).length;
  $('#pantryBadge').hidden = !n; $('#pantryBadge').textContent = n;
  return n;
}
$('#pantryList').onclick = async e => { const b = e.target.closest('[data-pdel]'); if (!b) return; pantry = pantry.filter(x => x.id !== b.dataset.pdel); await pantrySave(); renderPantry(); };
let pWhere = 'Home';
$('#pWhere').onclick = e => { const b = e.target.closest('[data-w]'); if (!b) return; pWhere = b.dataset.w; $$('#pWhere button').forEach(x => x.classList.toggle('on', x === b)); };
$('#pantryForm').onsubmit = async e => {
  e.preventDefault(); await pantryLoad();
  pantry.push({ id: Date.now().toString(36), name: $('#pName').value.trim(), qty: $('#pQty').value.trim(), unit: $('#pUnit').value.trim(), exp: $('#pExp').value || null, where: pWhere });
  await pantrySave(); $('#pName').value = $('#pQty').value = $('#pUnit').value = $('#pExp').value = ''; renderPantry(); toast('Added');
};
// remind once a week about anything expiring within 30 days
async function pantryRemind() {
  const n = await pantryBadge(); if (!n) return;
  const last = await db.getMeta('pantryNag', 0); if (Date.now() - last < 7 * 86400000) return;
  await db.setMeta('pantryNag', Date.now());
  const msg = `${n} pantry item${n > 1 ? 's' : ''} expire within 30 days. Use and replace them (Prep → Pantry).`;
  if (native && S.settings.notify) LocalNotifications.schedule({ notifications: [{ id: 990001, title: 'Prep reminder', body: msg }] }).catch(() => toast(msg)); else toast(msg, 5000);
}
setTimeout(pantryRemind, 4000);

// ICE cards
let ice = null;
const ICE_FIELDS = [['name', 'Name'], ['dob', 'Date of birth'], ['blood', 'Blood type'], ['allergies', 'Allergies'], ['meds', 'Medications & doses'], ['conditions', 'Medical conditions'], ['doctor', 'Doctor / pharmacy'], ['contacts', 'Emergency contacts (name & phone)'], ['notes', 'Other notes (insurance, devices, language)']];
async function renderIce() {
  if (!ice) ice = await db.getMeta('ice', []);
  $('#iceList').innerHTML = ice.length ? ice.map((p, i) => `<div class="iceCard"><h3>✚ ${esc(p.name || 'Person')}</h3>${ICE_FIELDS.slice(1).filter(([k]) => p[k]).map(([k, l]) => `<div class="iceRow"><span>${l}</span>${esc(p[k]).replace(/\n/g, '<br>')}</div>`).join('')}
    <div class="iceBtns"><button data-iedit="${i}">Edit</button><button data-idel="${i}">Delete</button></div></div>`).join('') : '<p class="dim">No cards yet.</p>';
}
function iceEdit(i) {
  const p = i == null ? {} : ice[i];
  const box = modal(`<h3>${i == null ? 'Add a person' : 'Edit ' + esc(p.name || '')}</h3><div class="iceForm">${ICE_FIELDS.map(([k, l]) => `<label>${l}</label>${['meds', 'conditions', 'contacts', 'notes', 'allergies'].includes(k) ? `<textarea data-f="${k}">${esc(p[k] || '')}</textarea>` : `<input data-f="${k}" value="${esc(p[k] || '')}" autocomplete="off">`}`).join('')}</div>
    <button class="primary wide" data-save style="margin-top:12px">Save</button><button data-close class="wide link">Cancel</button>`);
  box.querySelector('[data-save]').onclick = async () => {
    const o = {}; box.querySelectorAll('[data-f]').forEach(el => o[el.dataset.f] = el.value.trim());
    if (i == null) ice.push(o); else ice[i] = o;
    await db.setMeta('ice', ice); closeModal(); renderIce();
  };
}
$('#iceAdd').onclick = async () => { if (!ice) ice = await db.getMeta('ice', []); iceEdit(null); };
$('#iceList').onclick = async e => {
  const ed = e.target.closest('[data-iedit]'), dl = e.target.closest('[data-idel]');
  if (ed) iceEdit(+ed.dataset.iedit);
  if (dl && confirm('Delete this card?')) { ice.splice(+dl.dataset.idel, 1); await db.setMeta('ice', ice); renderIce(); }
};


// Detail panel along the bottom: stays put while you move the map.
function openInfo(html, latlng) {
  const sh = $('#infoSheet'); sh.querySelector('.isBody').innerHTML = html; sh.hidden = false; sh.scrollTop = 0;
  if (latlng && map) {
    // keep the tapped spot visible above the panel
    const h = sh.getBoundingClientRect().height, sz = map.getSize();
    const pt = map.latLngToContainerPoint(latlng), want = Math.max(120, (sz.y - h) / 2);
    if (pt.y > sz.y - h - 30 || pt.y < 110) map.panBy([0, pt.y - want], { animate: true });
  }
}
$('#infoSheet .isClose').onclick = () => { $('#infoSheet').hidden = true; };
// Leaflet popups: keep clear of the top bar and the bottom sheet
L.Popup.mergeOptions({ autoPanPaddingTopLeft: L.point(12, 130), autoPanPaddingBottomRight: L.point(12, 230), maxHeight: 340 });

// ---------- ham: listen (airports + fixed FM channels) ----------
const air = { list: null, t: 0, busy: false };
$('#listenIntro').innerHTML = LISTEN_INTRO; $('#listenFixed').innerHTML = LISTEN_FIXED;
$('#hamSeg').onclick = e => {
  const b = e.target.closest('[data-h]'); if (!b) return;
  $$('#hamSeg button').forEach(x => x.classList.toggle('on', x === b));
  $('#repsPane').hidden = b.dataset.h !== 'reps'; $('#listenPane').hidden = b.dataset.h !== 'listen';
  if (b.dataset.h === 'listen') renderAir();
};
async function renderAir() {
  if (!air.list) { const c = await db.getMeta('airports', null); air.list = c ? c.list : []; air.t = c ? c.t : 0; }
  const here = S.fix || { lat: map.getCenter().lat, lon: map.getCenter().lng };
  if (!air.list.length) { $('#airStatus').textContent = 'Not downloaded yet. Download once with internet; then it works offline.'; $('#airList').innerHTML = ''; return; }
  $('#airStatus').textContent = `${air.list.length.toLocaleString()} airports saved${air.t ? ' on ' + new Date(air.t).toLocaleDateString() : ''} · nearest first.`;
  const q = $('#airSearch').value.trim().toLowerCase();
  let rows = air.list;
  if (q) rows = rows.filter(a => (a.name + ' ' + a.city + ' ' + a.id).toLowerCase().includes(q));
  rows = rows.map(a => ({ a, d: hamDist(here, a) })).sort((x, y) => x.d - y.d).slice(0, q ? 30 : 12);
  $('#airList').innerHTML = rows.map(x => airportRow(x.a, (x.d / 1609.34).toFixed(x.d < 16093 ? 1 : 0) + ' mi')).join('') || '<p class="dim">No matches.</p>';
}
$('#airSearch').oninput = () => renderAir();
$('#airUpdate').onclick = async () => {
  if (air.busy) return; air.busy = true;
  try {
    const list = await downloadAirports(m => $('#airStatus').textContent = m);
    // keep only fields we use, to stay small
    air.list = list; air.t = Date.now(); await db.setMeta('airports', { t: air.t, list });
    toast(`Saved ${list.length.toLocaleString()} airports for offline use`);
  } catch (e) { toast('Could not download: ' + (e.message || e)); }
  air.busy = false; renderAir();
};

// ---------- direct repeater ping (trace) ----------
const pingBtn = (id, name) => S.net === 'meshtastic' ? '' : `<button class="popBtn" data-rping="${esc(id)}" data-rname="${esc(name || '')}">📡 Ping this repeater</button><button class="popBtn" data-radmin="${esc(id)}" data-rname="${esc(name || '')}">⚙ Manage (login)</button><button class="popBtn" data-mystar="${esc(id)}">${S.myReps && S.myReps.has(id) ? '★ In My repeaters' : '☆ Add to My repeaters'}</button>`;
const tracelog = new Map(); // id -> [{t, up, down, ms, lat, lon, ok}]
document.addEventListener('click', e => { const b = e.target.closest('[data-rping]'); if (b) { e.preventDefault(); repPing(b.dataset.rping, b.dataset.rname); } });
let repPinging = false;
async function repPing(id, name) {
  const label = esc((name ? name + ' · ' : '') + id.slice(0, 6));
  const r = findRep(id), here = S.fix;
  const render = (status) => {
    const log = tracelog.get(id) || [];
    openInfo(`<div class="tracePane"><b>📡 Direct ping · ${label}</b>
      <p class="dim small">Goes straight to this one repeater and back. No flood, nothing sent to other repeaters or channels.</p>
      <div class="traceStatus">${status}</div>
      <div class="row"><button class="primary" data-rping="${esc(id)}" data-rname="${esc(name || '')}" ${repPinging ? 'disabled' : ''}>${repPinging ? 'Pinging…' : 'Ping again'}</button><button data-radmin="${esc(id)}" data-rname="${esc(name || '')}">⚙ Manage</button></div>
      ${log.length ? `<table class="gTbl traceTbl"><tr><th>Time</th><td><b>It heard you</b></td><td><b>You heard it</b></td><td><b>From</b></td></tr>${log.slice().reverse().map(x => `<tr><th>${new Date(x.t).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit', second: '2-digit' })}</th>${x.ok ? `<td style="color:${snrColor(x.up)}">${x.up != null ? x.up.toFixed(1) + ' dB' : '?'}</td><td style="color:${snrColor(x.down)}">${x.down.toFixed(1)} dB</td>` : '<td colspan="2" style="color:#ff8f7e">no reply</td>'}<td>${x.d != null ? fmtDist(x.d) : '–'}</td></tr>`).join('')}</table>` : ''}
      <p class="dim small">Uses the first byte of the repeater ID. If two repeaters nearby share it, either may answer. "It heard you" is the signal at the repeater; "You heard it" is at your radio. Above about −10 dB is solid.</p></div>`, r && r.lat != null ? [r.lat, r.lon] : null);
  };
  if (!radio.connected) { render('<span style="color:#ff8f7e">Connect your radio first.</span>'); return; }
  if (repPinging) return;
  repPinging = true; render('<span class="dim">Pinging… waiting for the repeater to answer (a few seconds).</span>');
  const entry = { t: Date.now(), lat: here && here.lat, lon: here && here.lon, d: here && r && r.lat != null ? meters(here, r) : null };
  try {
    const res = await radio.traceRepeater(id);
    Object.assign(entry, res, { ok: true });
    render(`<span class="traceBig" style="color:${snrColor(res.up ?? res.down)}">✔ Answered in ${(res.ms / 1000).toFixed(1)} s</span><br>It heard you at <b>${res.up != null ? res.up.toFixed(1) : '?'} dB</b> · you heard it at <b>${res.down.toFixed(1)} dB</b>`);
    if (here) pingShot(here, [{ first: id, snr: res.up ?? res.down }]);
  } catch (e) {
    entry.ok = false;
    render(`<span class="traceBig" style="color:#ff8f7e">✖ No reply</span><br><span class="dim">It didn't hear you, or you didn't hear its answer.${String(e.message || e).includes('Bad') ? ' ' + esc(e.message) : ''}</span>`);
  }
  repPinging = false;
  const l = tracelog.get(id) || []; l.push(entry); tracelog.set(id, l.slice(-20));
  render(document.querySelector('#infoSheet .traceStatus') ? document.querySelector('#infoSheet .traceStatus').innerHTML : '');
}



// ---------- My repeaters: pinned list on Home ----------
S.myReps = new Set();
db.getMeta('myReps', []).then(v => { S.myReps = new Set(v || []); renderMyReps(); }).catch(() => {});
async function toggleMyRep(id) {
  if (S.myReps.has(id)) S.myReps.delete(id); else S.myReps.add(id);
  await db.setMeta('myReps', [...S.myReps]); renderMyReps();
  toast(S.myReps.has(id) ? 'Added to My repeaters' : 'Removed from My repeaters');
}
document.addEventListener('click', e => {
  const b = e.target.closest('[data-mystar]'); if (!b) return;
  e.preventDefault(); toggleMyRep(b.dataset.mystar).then(() => { b.textContent = S.myReps.has(b.dataset.mystar) ? '★ In My repeaters' : '☆ Add to My repeaters'; });
});
function renderMyReps() {
  const el = $('#myReps'); if (!el) return;
  const ids = [...S.myReps];
  if (!ids.length) { el.innerHTML = '<p class="dim small">Tap a repeater on the map, then <b>☆ Add to My repeaters</b>. They\'ll stay here for one-tap ping, login and stats.</p>'; return; }
  const now = Date.now();
  el.innerHTML = ids.map(id => {
    const r = findRep(id), name = (r && r.name) || (contactById(id) || {}).name || id.slice(0, 6);
    let h = null; for (const x of S.heard.values()) if (id.startsWith(x.id) && (!h || x.t > h.t)) h = x;
    const d = r && r.lat != null && S.fix ? fmtDist(meters(S.fix, r)) : '';
    const st = h && now - h.t < 3 * 3600e3 ? `<span style="color:${snrColor(h.snr)}">heard ${ago(h.t)} ago · ${h.snr.toFixed(1)} dB</span>` : '<span class="dim">not heard lately</span>';
    return `<div class="myRep"><div class="mrTop"><b>★ ${esc(name)}</b><span class="meta">${esc(id.slice(0, 6))}${d ? ' · ' + d : ''}</span></div>
      <div class="meta">${st}</div>
      <div class="mrBtns"><button data-radmin="${esc(id)}" data-rname="${esc(name)}">⚙ Manage</button>${S.net === 'meshtastic' ? '' : `<button data-rping="${esc(id)}" data-rname="${esc(name)}">📡 Ping</button>`}<button data-mrmap="${esc(id)}">Map</button><button data-mystar="${esc(id)}" class="mrX" title="Remove">✕</button></div></div>`;
  }).join('');
}
$('#myReps').addEventListener('click', e => {
  const m = e.target.closest('[data-mrmap]'); if (!m) return;
  const r = findRep(m.dataset.mrmap);
  if (r && r.lat != null) { showTab('map'); map.setView([r.lat, r.lon], 13); showRings(r); } else toast('No location for this repeater yet');
});
setInterval(renderMyReps, 30000);

// ---------- repeater admin: log in over the mesh, stats, neighbors, settings ----------
const hexStr = b => [...(b || [])].map(x => x.toString(16).padStart(2, '0')).join('');
const adm = { id: null, name: '', tab: 'status', in: false, busy: '', status: null, neigh: null, vals: {}, log: [], err: '' };
document.addEventListener('click', e => { const b = e.target.closest('[data-radmin]'); if (b) { e.preventDefault(); openAdmin(b.dataset.radmin, b.dataset.rname); } });
const dur = s => { s = s | 0; const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60); return d ? `${d}d ${h}h` : h ? `${h}h ${m}m` : `${m}m`; };
const agoS = s => s < 90 ? `${s | 0}s ago` : s < 5400 ? `${Math.round(s / 60)} min ago` : s < 172800 ? `${Math.round(s / 3600)} h ago` : `${Math.round(s / 86400)} days ago`;
function neighName(pfx) {
  for (const c of radio.contacts.values()) if (c.id.startsWith(pfx)) return { name: c.name, lat: c.lat, lon: c.lon };
  if (radio.heardAdverts) for (const a of radio.heardAdverts.values()) if (a.id.startsWith(pfx) && a.name) return { name: a.name };
  const r = findRep(pfx); return r ? { name: r.name, lat: r.lat, lon: r.lon } : null;
}
async function openAdmin(id, name) {
  if (adm.id !== id) Object.assign(adm, { id, name: name || '', tab: 'status', in: false, status: null, neigh: null, vals: {}, log: [], err: '' });
  adm.pw = ((await db.getMeta('repPw', {})) || {})[id] || '';
  renderAdmin();
}
function admTab(t, label) { return `<button data-at="${t}" class="${adm.tab === t ? 'on' : ''}">${label}</button>`; }
function renderAdmin() {
  const here = S.fix, me = findRep(adm.id);
  let body = '';
  let inContacts = true; try { radio.repContact(adm.id); } catch (e) { inContacts = false; }
  if (!radio.connected) body = '<p style="color:#ff8f7e">Connect your radio first.</p>';
  else if (!inContacts) body = `<p class="small">Your radio doesn't have this repeater as a contact yet, so it can't log in.</p><p class="dim small">Hit <b>Send Advert</b> on the repeater (or wait for its next advert) so your radio saves it, then try again.</p>`;
  else if (!adm.in) body = `
    <p class="dim small">Logs in over the mesh, like the MeshCore app. Each request takes a few seconds, longer if it goes through other repeaters.</p>
    <label class="small">Admin password</label>
    <input id="admPw" type="password" value="${esc(adm.pw)}" placeholder="Blank = guest (stats only)" autocomplete="off">
    <label class="small chk"><input id="admRem" type="checkbox" ${adm.pw ? 'checked' : ''}> Remember on this phone</label>
    <button class="primary wide" data-aa="login" ${adm.busy ? 'disabled' : ''}>${adm.busy || 'Log in'}</button>`;
  else {
    body = `<div class="seg admSeg">${admTab('status', 'Status')}${admTab('neigh', 'Neighbors')}${admTab('set', 'Settings')}${admTab('cli', 'Console')}</div>`;
    if (adm.tab === 'status') {
      const x = adm.status;
      body += `<button class="wide" data-aa="status" ${adm.busy ? 'disabled' : ''}>${adm.busy || (x ? '↻ Refresh' : 'Get status')}</button>` + (x ? `<table class="gTbl admTbl">
        <tr><th>Battery</th><td>${(x.batt_milli_volts / 1000).toFixed(2)} V</td></tr>
        <tr><th>Up for</th><td>${dur(x.total_up_time_secs)}</td></tr>
        <tr><th>Heard / sent</th><td>${x.n_packets_recv.toLocaleString()} / ${x.n_packets_sent.toLocaleString()} packets</td></tr>
        <tr><th>Repeated (flood)</th><td><b>${x.n_sent_flood.toLocaleString()}</b> <span class="dim">of ${x.n_recv_flood.toLocaleString()} heard</span></td></tr>
        <tr><th>Repeated (direct)</th><td><b>${x.n_sent_direct.toLocaleString()}</b> <span class="dim">of ${x.n_recv_direct.toLocaleString()} heard</span></td></tr>
        <tr><th>Duplicates skipped</th><td>${(x.n_flood_dups + x.n_direct_dups).toLocaleString()}</td></tr>
        <tr><th>Noise floor</th><td>${x.noise_floor} dBm</td></tr>
        <tr><th>Last signal</th><td>${x.last_rssi} dBm · <span style="color:${snrColor(x.last_snr / 4)}">${(x.last_snr / 4).toFixed(1)} dB</span></td></tr>
        <tr><th>Airtime</th><td>${dur(x.total_air_time_secs)} TX (${x.total_up_time_secs ? (100 * x.total_air_time_secs / x.total_up_time_secs).toFixed(1) : 0}%)</td></tr>
        <tr><th>Queue / errors</th><td>${x.curr_tx_queue_len} / ${x.err_events}</td></tr></table>
        <p class="dim small"><b>Duplicates skipped</b> going up is a good sign: it means other repeaters are also passing the same packets around. <b>Repeated</b> includes its own adverts.</p>` : '');
    }
    if (adm.tab === 'neigh') {
      const n = adm.neigh;
      body += `<p class="dim small">Other repeaters this one hears <b>directly</b> (zero-hop), learned from their adverts. If it has neighbors, it's linked into the mesh and can pass your messages to them.</p>
        <div class="row"><button data-aa="neigh" ${adm.busy ? 'disabled' : ''}>${adm.busy || (n ? '↻ Refresh' : 'Get neighbors')}</button><button data-aa="discover" ${adm.busy ? 'disabled' : ''}>🔎 Find now</button></div>`;
      if (n) body += n.neighbours.length ? `<table class="gTbl admTbl"><tr><th>Repeater</th><td><b>Signal</b></td><td><b>Heard</b></td></tr>${n.neighbours.map(x => {
        const pfx = hexStr(x.publicKeyPrefix), who = neighName(pfx);
        const d = who && who.lat != null && me && me.lat != null ? fmtDist(meters({ lat: me.lat, lon: me.lon }, who)) : '';
        return `<tr><th>${esc(who ? who.name : 'Unknown')} <span class="dim">${pfx.slice(0, 6)}</span>${d ? `<br><span class="dim">${d} away</span>` : ''}</th><td style="color:${snrColor(x.snr)}">${x.snr.toFixed(1)} dB</td><td>${agoS(x.heardSecondsAgo)}</td></tr>`;
      }).join('')}</table>${n.totalNeighboursCount > n.neighbours.length ? `<p class="dim small">Showing ${n.neighbours.length} of ${n.totalNeighboursCount}.</p>` : ''}`
        : `<p class="small">No neighbors yet.</p><p class="dim small">Either no other repeater is in its range, or it hasn't heard their adverts yet (repeaters flood-advert every few hours, so give it time after a reboot).</p>`;
    }
    if (adm.tab === 'set') {
      const v = adm.vals;
      const fld = (k, label, type, extra = '') => `<div class="admF"><label class="small">${label}</label><div class="row"><input data-av="${k}" type="${type}" value="${esc(v[k] ?? '')}" ${extra}><button data-aset="${k}">Save</button></div></div>`;
      body += `<button class="wide" data-aa="read" ${adm.busy ? 'disabled' : ''}>${adm.busy || (Object.keys(v).length ? '↻ Re-read settings' : 'Read current settings')}</button>`;
      if (Object.keys(v).length) body += `
        ${fld('name', 'Name', 'text', 'maxlength="23"')}
        <div class="admF"><label class="small">TX power (dBm)</label><div class="row"><button data-astep="tx|-1">◀</button><input data-av="tx" type="range" min="1" max="30" value="${esc(v.tx || 22)}"><button data-astep="tx|1">▶</button><b class="admOut">${esc(v.tx || '')}</b><button data-aset="tx">Save</button></div></div>
        <div class="admF"><label class="small">Advert interval (minutes, nearby only; 0 = off)</label><div class="row"><button data-astep="advert.interval|-10">◀</button><input data-av="advert.interval" type="range" min="0" max="240" step="10" value="${esc(v['advert.interval'] || 0)}"><button data-astep="advert.interval|10">▶</button><b class="admOut">${esc(v['advert.interval'] ?? '')}</b><button data-aset="advert.interval">Save</button></div></div>
        <div class="admF"><label class="small">Flood advert interval (hours)</label><div class="row"><button data-astep="flood.advert.interval|-1">◀</button><input data-av="flood.advert.interval" type="range" min="3" max="48" value="${esc(v['flood.advert.interval'] || 12)}"><button data-astep="flood.advert.interval|1">▶</button><b class="admOut">${esc(v['flood.advert.interval'] ?? '')}</b><button data-aset="flood.advert.interval">Save</button></div></div>
        <div class="admF"><label class="small">Repeating</label><div class="row"><b>${esc(v.repeat || '?')}</b><button data-araw="set repeat on">Turn on</button><button data-araw="set repeat off">Turn off</button></div></div>
        <div class="admF"><label class="small">Location</label><div class="row"><input data-av="lat" type="text" value="${esc(v.lat ?? '')}" placeholder="lat"><input data-av="lon" type="text" value="${esc(v.lon ?? '')}" placeholder="lon"><button data-aset="loc">Save</button></div>${here ? `<button class="link" data-aa="here">Use my phone's spot</button>` : ''}</div>
        <div class="admF"><label class="small">Radio (freq, bandwidth, SF, CR)</label><div><b>${esc(v.radio || '?')}</b></div><p class="dim small">Change this over USB only. If it's changed over the air and doesn't match your radio, you lose contact with it.</p></div>`;
      body += `<div class="row" style="margin-top:10px"><button data-araw="advert">📣 Send advert</button><button data-araw="clock sync">🕒 Sync clock</button><button data-aa="reboot">↻ Reboot</button></div>`;
    }
    if (adm.tab === 'cli') {
      body += `<p class="dim small">Type a repeater command, same as the USB console. Try <b>ver</b>, <b>clock</b>, <b>get radio</b>, <b>neighbors</b>.</p>
        <div class="row"><input id="admCmd" type="text" placeholder="command" autocapitalize="off" autocomplete="off"><button class="primary" data-aa="cli" ${adm.busy ? 'disabled' : ''}>Send</button></div>
        <div class="cliQuick">
          <button data-aa="discover" ${adm.busy ? 'disabled' : ''}>🔎 Find neighbors</button>
          <button data-aa="neighTab">👥 Neighbors</button>
          <button data-araw="advert">📣 Flood advert</button>
          <button data-araw="advert.zerohop">📍 Nearby advert</button>
          <button data-araw="clock sync">🕒 Sync clock</button>
          <button data-araw="clock">⏱ Clock</button>
          <button data-araw="get radio">📻 Radio</button>
          <button data-araw="get tx">⚡ TX power</button>
          <button data-araw="get repeat">🔁 Repeat?</button>
          <button data-araw="ver">ℹ️ Version</button>
          <button data-araw="board">🧩 Board</button>
          <button data-araw="log">📜 Log</button>
        </div>
        <p class="dim small"><b>Find neighbors</b> makes the repeater ask "who can hear me?" right now, waits 30 seconds for replies, then shows the list. It's how you check whether two of your repeaters can hear each other.</p>`;
    }
    if (adm.log.length) body += `<div class="admLog">${adm.log.slice(-8).reverse().map(l => `<div><span class="dim">› ${esc(l.cmd)}</span><br>${l.ok ? esc(l.reply || 'OK') : `<span style="color:#ff8f7e">${esc(l.reply)}</span>`}</div>`).join('')}</div>`;
  }
  const box = modal(`<h3>⚙ ${esc(adm.name || 'Repeater')} <span class="dim small">${esc(adm.id.slice(0, 6))}</span> <button class="link mrStar" data-mystar="${esc(adm.id)}">${S.myReps.has(adm.id) ? '★ In My repeaters' : '☆ Add to My repeaters'}</button></h3>${adm.err ? `<p style="color:#ff8f7e" class="small">${esc(adm.err)}</p>` : ''}${body}
    ${adm.in ? `<p class="dim small">Logged in as <b>${adm.admin ? 'admin' : 'guest'}</b>.</p>` : ''}<div class="row" style="margin-top:10px">${adm.in ? '<button data-aa="logout" class="link">Log out</button>' : ''}<button data-close class="wide link">Close</button></div>`, !!document.querySelector('.admBox'));
  box.classList.add('admBox');
  box.querySelectorAll('input[type=range][data-av]').forEach(r => r.oninput = () => { adm.vals[r.dataset.av] = r.value; r.parentElement.querySelector('.admOut').textContent = r.value; });
  box.onclick = admClick;
  const cmd = box.querySelector('#admCmd'); if (cmd) cmd.onkeydown = e => { if (e.key === 'Enter') admClick({ target: box.querySelector('[data-aa=cli]') }); };
}
async function admDo(label, fn) {
  if (adm.busy) return; adm.busy = label; adm.err = ''; renderAdmin();
  try { await fn(); } catch (e) { adm.err = (e && e.message) || String(e); }
  adm.busy = ''; if (!$('#modal').hidden && document.querySelector('.admBox')) renderAdmin();
}
radio.addEventListener('cli', ({ detail }) => { if (adm.id && !adm.id.startsWith(detail.prefix)) adm.log.push({ cmd: '(reply from ' + detail.prefix.slice(0, 6) + ')', reply: detail.text, ok: true }); });
async function admCli(cmd) {
  try { const reply = await radio.repCli(adm.id, cmd); adm.log.push({ cmd, reply, ok: true }); return reply; }
  catch (e) {
    let first = (e && e.message) || 'No reply';
    if (first === 'No reply') { // one retry: a reply can get lost on a busy mesh
      try { const reply = await radio.repCli(adm.id, cmd); adm.log.push({ cmd, reply, ok: true }); return reply; } catch (e2) { first = (e2 && e2.message) || first; }
    }
    adm.log.push({ cmd, reply: first, ok: false }); throw new Error(`"${cmd}": ${first.toLowerCase()}`);
  }
}
async function admClick(e) {
  const t = e.target;
  const tab = t.closest && t.closest('[data-at]'); if (tab) { adm.tab = tab.dataset.at; adm.err = ''; renderAdmin(); if (adm.tab === 'neigh' && !adm.neigh) admDo('Asking…', async () => { adm.neigh = await radio.repNeighbours(adm.id); }); return; }
  const st = t.closest && t.closest('[data-astep]');
  if (st) { const [k, d] = st.dataset.astep.split('|'); const r = document.querySelector(`.admBox input[data-av="${k}"]`); r.value = +r.value + +d; r.oninput(); return; }
  const raw = t.closest && t.closest('[data-araw]');
  if (raw) { const c = raw.dataset.araw; return admDo('Sending…', async () => { await admCli(c); if (c.startsWith('set repeat')) adm.vals.repeat = await admCli('get repeat').catch(() => adm.vals.repeat); }); }
  const sb = t.closest && t.closest('[data-aset]');
  if (sb) {
    const k = sb.dataset.aset, val = kk => { const i = document.querySelector(`.admBox [data-av="${kk}"]`); return i ? i.value.trim() : ''; };
    if (k === 'loc') { const la = +val('lat'), lo = +val('lon'); if (!isFinite(la) || !isFinite(lo) || Math.abs(la) > 90 || Math.abs(lo) > 180) { toast('Check the location'); return; }
      return admDo('Saving…', async () => { await admCli('set lat ' + la); await admCli('set lon ' + lo); adm.vals.lat = la; adm.vals.lon = lo; toast('Location saved. Send an advert to share it.'); }); }
    const v = val(k); if (v === '') return;
    return admDo('Saving…', async () => { await admCli(`set ${k} ${v}`); adm.vals[k] = await admCli('get ' + k).catch(() => v); toast('Saved'); });
  }
  const a = t.closest && t.closest('[data-aa]'); if (!a) return;
  const act = a.dataset.aa;
  if (act === 'login') {
    const pw = $('#admPw').value, rem = $('#admRem').checked;
    const saved = (await db.getMeta('repPw', {})) || {};
    if (rem && pw) saved[adm.id] = pw; else delete saved[adm.id];
    await db.setMeta('repPw', saved); adm.pw = pw;
    return admDo('Logging in…', async () => { const lr = await radio.repLogin(adm.id, pw, () => { adm.busy = 'Retrying through the mesh…'; renderAdmin(); }); adm.in = true; adm.admin = lr.admin;
      // Repeaters without a clock battery lose the time on every reboot, and
      // radios ignore adverts dated older than one they already have. Fix it
      // quietly whenever we have admin.
      if (lr.admin) radio.repCli(adm.id, 'clock sync').then(r => { if (/backwards/i.test(r || '')) r = 'Clock already set (OK)'; adm.log.push({ cmd: 'clock sync (automatic)', reply: r || 'OK', ok: true }); if (document.querySelector('.admBox')) renderAdmin(); }).catch(() => {});
      if (!lr.admin) adm.err = pw ? 'Logged in, but as a guest, not admin. Stats work; settings won\'t. Check the admin password.' : 'Logged in as a guest. Stats work; settings need the admin password.'; try { adm.status = await radio.repStatus(adm.id); } catch (e) {} });
  }
  if (act === 'logout') { adm.in = false; adm.status = adm.neigh = null; adm.vals = {}; renderAdmin(); return; }
  if (act === 'status') return admDo('Asking…', async () => { adm.status = await radio.repStatus(adm.id); });
  if (act === 'neigh') return admDo('Asking…', async () => { adm.neigh = await radio.repNeighbours(adm.id); });
  if (act === 'neighTab') { adm.tab = 'neigh'; return admDo('Asking…', async () => { adm.neigh = await radio.repNeighbours(adm.id); }); }
  if (act === 'discover') return admDo('Asking nearby repeaters…', async () => {
    await admCli('discover.neighbors');
    for (let i = 30; i > 0; i--) { adm.busy = `Listening for replies… ${i}s`; if (document.querySelector('.admBox')) renderAdmin(); await new Promise(r => setTimeout(r, 1000)); }
    adm.busy = 'Getting the list…'; if (document.querySelector('.admBox')) renderAdmin();
    adm.neigh = await radio.repNeighbours(adm.id); adm.tab = 'neigh';
  });
  if (act === 'read') return admDo('Reading…', async () => {
    let miss = 0;
    for (const k of ['name', 'tx', 'advert.interval', 'flood.advert.interval', 'repeat', 'lat', 'lon', 'radio']) {
      try { adm.vals[k] = await admCli('get ' + k); miss = 0; } catch (e) { adm.vals[k] = adm.vals[k] ?? '?'; if (++miss >= 2) throw new Error(adm.admin ? 'No replies to settings commands. Check the Status tab: if that works, the repeater hears you but its replies aren\'t making it back. Try again, or from closer.' : 'Settings need the admin password. Log out and log in with it.'); }
      renderAdmin();
    }
  });
  if (act === 'here') { const i = k => document.querySelector(`.admBox [data-av="${k}"]`); i('lat').value = S.fix.lat.toFixed(4); i('lon').value = S.fix.lon.toFixed(4); return; }
  if (act === 'reboot') { if (!confirm('Reboot the repeater? It will be offline for a few seconds.')) return; return admDo('Rebooting…', async () => { await radio.repCli(adm.id, 'reboot', 6000).catch(() => {}); adm.log.push({ cmd: 'reboot', reply: 'Sent. Log in again in a minute.', ok: true }); adm.in = false; }); }
  if (act === 'cli') { const c = $('#admCmd').value.trim(); if (!c) return; return admDo('Waiting…', async () => { await admCli(c); }); }
}

// ---------- new contact: tell me, and offer to send my advert back ----------
// A DM only works once BOTH radios have each other's key (from adverts).
async function advertBack(direct) {
  try { await radio.advert(!direct); toast(direct ? 'Your advert sent to nearby radios' : 'Your advert sent across the mesh'); }
  catch (e) { toast('Advert failed: ' + (e.message || e)); }
}
if (native) {
  LocalNotifications.registerActionTypes({ types: [{ id: 'newContact', actions: [{ id: 'advertBack', title: 'Send my advert back' }, { id: 'open', title: 'Open' }] }] }).catch(() => {});
  LocalNotifications.addListener('localNotificationActionPerformed', a => {
    const x = a.notification && a.notification.extra;
    if (!x || x.kind !== 'newContact') return;
    if (a.actionId === 'advertBack') advertBack(!!x.direct);
    else newContactCard(x);
  }).catch(() => {});
}
function newContactCard(c) {
  const room = c.type === 3;
  const box = modal(`<h3>${c.added ? '➕' : '📣'} ${esc(c.name)}</h3>
    <p class="small">${c.added ? `Your radio just added <b>${esc(c.name)}</b>${room ? ' (room server)' : ''} from their advert.` : `<b>${esc(c.name)}</b> sent an advert, but your radio's <b>Auto-add contacts</b> is off, so they weren't saved.`}</p>
    <p class="dim small">Direct messages only work once <b>both</b> radios have each other. If ${esc(c.name)} hasn't heard your advert yet, they can't read your messages, so send yours back.</p>
    <div class="optList">
      ${c.added ? '' : `<button class="opt" data-a="add"><b>➕ Add ${esc(c.name)}</b><span>Save them as a contact on your radio</span></button>`}
      <button class="opt" data-a="back"><b>📣 Send my advert back${c.direct ? ' (nearby)' : ''}</b><span>${c.direct ? 'Zero-hop: they are in direct range' : 'Flood: reaches them through repeaters'}</span></button>
      ${c.direct ? `<button class="opt" data-a="flood"><b>Send across the whole mesh instead</b><span>Flood advert, if they are not right next to you</span></button>` : `<button class="opt" data-a="zero"><b>They are right next to me</b><span>Zero-hop advert, nearby radios only</span></button>`}
      ${c.added ? `<button class="opt" data-a="dm"><b>✉ Message ${esc(c.name)}</b><span>Send a direct message</span></button>` : ''}
    </div><button data-close class="wide link">Later</button>`);
  box.onclick = async e => {
    const b = e.target.closest('[data-a]'); if (!b) return;
    const a = b.dataset.a; closeModal();
    if (a === 'back') advertBack(!!c.direct);
    if (a === 'flood') advertBack(false);
    if (a === 'zero') advertBack(true);
    if (a === 'dm') openConv('dm:' + c.id);
    if (a === 'add') { try { await radio.addContactKey(c.id, c.name, c.type || 1); toast(`${c.name} added`); newContactCard({ ...c, added: true }); } catch (err) { toast('Could not add: ' + (err.message || err)); } }
  };
}
radio.addEventListener('newContact', ({ detail: c }) => {
  if (S.net !== radio.kind) return;
  const body = c.added ? `${c.name} was added to your contacts. Send your advert back so they can message you too.` : `${c.name} sent an advert (auto-add is off). Tap to add them.`;
  if (native && S.settings.notify && (document.hidden || (S.bg && S.bg.hiddenAt))) {
    LocalNotifications.schedule({ notifications: [{ id: notifId++, title: c.added ? 'New contact' : 'Advert heard', body, actionTypeId: 'newContact', extra: { kind: 'newContact', ...c } }] }).catch(() => {});
  }
  newContactCard(c);
});


// ===================================================================
// Meshscout 2: the radio-screen design on the phone
// ===================================================================
// ---- back buttons on sub-screens ----
document.addEventListener('click', e => { const b = e.target.closest('[data-back]'); if (b) showTab(b.dataset.back); });   // ‹ = the screen this one belongs to

// ---- themes: same layout, only colors ----
const THEMES = [
  { id: 'default', name: 'Default', desc: 'Blue on clean slate', c: ['#E8EDF4', '#FFFFFF', '#1666E8'] },
  { id: 'night', name: 'Night', desc: 'Midnight navy, ice blue', c: ['#0D1626', '#152238', '#73B9FF'] },
  { id: 'neon', name: 'Neon', desc: 'Electric chartreuse yellow', c: ['#101211', '#191D19', '#CCFF00'] },
  { id: 'kirby', name: 'Kirby', desc: 'Soft blush, raspberry', c: ['#FCE4F0', '#FFF9FC', '#C72A78'] },
  { id: 'military', name: 'Military', desc: 'Muted olive, field gray', c: ['#242B23', '#303A2D', '#B5C789'] },
  { id: 'survivalist', name: 'Survivalist', desc: 'Sand, burnt orange', c: ['#E8D8BC', '#FBF1DD', '#A94822'] },
  { id: 'desert', name: 'Desert', desc: 'Desert tan, coyote brown', c: ['#CDB892', '#E6D6B4', '#7A5A2E'] },
];
function applyTheme(id) {
  const t = THEMES.find(x => x.id === id) || THEMES[0];
  document.body.dataset.theme = t.id;
  try { localStorage.setItem('msTheme', t.id); } catch (e) { /* storage blocked */ }
  const meta = document.querySelector('meta[name=theme-color]');
  if (meta) meta.content = t.c[1];
  if ($('#toolThemeSub')) $('#toolThemeSub').textContent = t.name;
}
function renderThemes() {
  const cur = document.body.dataset.theme;
  $('#themeList').innerHTML = THEMES.map(t => `<button class="themeCard${t.id === cur ? ' on' : ''}" data-theme="${t.id}">
    <span class="sw">${t.c.map(c => `<i style="background:${c}"></i>`).join('')}</span><span><b>${t.name}</b><small>${t.desc}</small></span></button>`).join('');
}
$('#themeList').onclick = e => { const b = e.target.closest('[data-theme]'); if (!b) return; applyTheme(b.dataset.theme); renderThemes(); };
try { applyTheme(localStorage.getItem('msTheme') || 'default'); } catch (e) { applyTheme('default'); }

// ---- tools ----
function renderTools() {
  if ($('#toolVer')) $('#toolVer').textContent = __BUILD__ ? 'v1.' + __BUILD__ : 'Test build';
  if ($('#toolRadioSub')) $('#toolRadioSub').textContent = radio.connected ? ((radio.self && radio.self.name) || 'Connected') : 'Not connected';
}
$('#toolGrid').onclick = e => {
  const b = e.target.closest('[data-tool]'); if (!b) return;
  const t = b.dataset.tool;
  if (t === 'advert') advertPrompt();
  else if (t === 'live') showTab('live');
  else if (t === 'waterfall') wf.open();
  else if (t === 'drives') showTab('log');
  else if (t === 'share') $('#shareMe').click();
  else if (t === 'radio') { showTab('setup'); $('#setupSeg button[data-v="radio"]').click(); }
  else if (t === 'settings') { showTab('setup'); $('#setupSeg button[data-v="app"]').click(); }
  else if (t === 'backup') { showTab('setup'); $('#setupSeg button[data-v="app"]').click(); setTimeout(() => { const h = [...$$('#setupApp h2')].find(x => /backup/i.test(x.textContent)); if (h) h.scrollIntoView({ behavior: 'smooth' }); }, 80); }
  else if (t === 'ham') showTab('ham');
  else if (t === 'prep') showTab('prep');
  else if (t === 'theme') showTab('theme');
  else if (t === 'about') openAbout();
};

// ---- nodes: adverts heard and repeaters ----
// ---- Contacts: People / Repeaters / Rooms (saved contacts) and Heard (adverts) ----
function setNodesPane(v) {
  $$('#nodesSeg button').forEach(x => x.classList.toggle('on', x.dataset.v === v));
  const heard = v === 'adverts';
  if (S.cSel) { S.cSel = null; }
  $('#pane-contacts').hidden = heard; $('#nodesAdverts').hidden = !heard; $('#nodesReps').hidden = v !== '2';
  $('#cSelect').hidden = heard;
  if (heard) { renderHeard(); renderAdverts(); return; }
  S.cFilter = v; renderContacts(); updSelBar();
  if (v === '2') { renderReps(); renderMyReps(); }
}
$('#nodesSeg').onclick = e => { const b = e.target.closest('button'); if (b) setNodesPane(b.dataset.v); };
// + on Contacts: every way to add someone
$('#cPlus').onclick = () => {
  const mc = !radio.isMt;
  const box = modal(`<h3>Add a contact</h3><div class="optList">
    <button class="opt" data-a="heard"><b>From Heard</b><span>Nodes your radio heard but you haven't added</span></button>
    ${mc ? `<button class="opt" data-a="code"><b>Scan or paste their code</b><span>Their QR code (scan with your camera), a meshcore:// link or a 64-character key</span></button>
    <button class="opt" data-a="qr"><b>Show my QR code</b><span>They scan it to add you</span></button>` : ''}
    <button class="opt" data-a="near"><b>Advert nearby</b><span>Radios in range can add you</span></button>
    ${mc ? `<button class="opt" data-a="flood"><b>Advert flood</b><span>Across the whole mesh (use sparingly)</span></button>` : ''}
  </div><button data-close class="wide link">Close</button>`);
  box.onclick = async e => {
    const a = e.target.closest('[data-a]'); if (!a) return;
    closeModal();
    const k = a.dataset.a;
    if (k === 'heard') setNodesPane('adverts');
    else if (k === 'code') $('#addContact').click();
    else if (k === 'qr') $('#shareMe').click();
    else if (k === 'near' || k === 'flood') {
      if (needRadio()) return;
      try { await radio.advert(k === 'flood'); toast(k === 'flood' ? 'Flood advert sent across the mesh' : 'Advert sent to nearby radios'); } catch (err) { toast('Failed: ' + (err.message || err)); }
    }
  };
};
// a chat's name: their contact page (closing it lands back in the chat)
$('#threadTitle').onclick = () => { if (!S.conv || !S.conv.startsWith('dm:')) return; const c = contactById(S.conv.slice(3)); if (c) contactSheet(c); };
function renderAdverts() {
  const list = S.contacts.filter(c => inNet.contact(c) && c.lastAdvert).sort((a, b) => b.lastAdvert - a.lastAdvert).slice(0, 80);
  $('#advertList').innerHTML = list.length ? list.map(c => {
    const hops = c.path ? (c.path.length ? `${c.path.length} hop${c.path.length > 1 ? 's' : ''}` : 'direct') : 'flood';
    const d = c.lat != null && S.fix ? fmtDist(meters(S.fix, c)) : '';
    return `<div class="crow" data-cid="${esc(c.id)}"><div class="av ${avCls(c)}">${avTxt(c)}</div><div><b>${esc(c.name)}</b><div class="meta"><i class="fresh ${freshCls(c.lastAdvert)}"></i>${TYPE_NAME[c.type] || 'Node'} · ${hops} · ${ago(c.lastAdvert)} ago</div></div><div class="r">${d ? `<b>${d}</b>` : ''}</div></div>`;
  }).join('') : `<p class="dim">${radio.connected ? 'Adverts show up here as your radio hears them.' : 'Connect your radio to see who is around.'}</p>`;
}
$('#advertList').onclick = e => { const r = e.target.closest('[data-cid]'); if (r) { const c = contactById(r.dataset.cid); if (c && c.type === 3) { showTab('chat'); setChatPane('rooms'); openConv('dm:' + c.id); } else if (c) showContact(c); } };
setInterval(() => { if (S.tab === 'nodes' && !$('#nodesAdverts').hidden) { renderHeard(); renderAdverts(); } }, 5000);

// ---- rooms ----
S.roomOk = new Set();
const roomPw = { get: id => { try { return localStorage.getItem('roomPw:' + id); } catch (e) { return null; } }, set: (id, v) => { try { v == null ? localStorage.removeItem('roomPw:' + id) : localStorage.setItem('roomPw:' + id, v); } catch (e) { /* storage blocked */ } } };
function renderRooms() {
  const rooms = S.contacts.filter(c => inNet.contact(c) && c.type === 3);
  const lastOf = id => { for (let i = S.messages.length - 1; i >= 0; i--) if (S.messages[i].conv === 'dm:' + id) return S.messages[i]; return null; };
  rooms.sort((a, b) => ((lastOf(b) || {}).t || 0) - ((lastOf(a) || {}).t || 0));
  $('#roomList').innerHTML = rooms.length ? rooms.map(c => {
    const m = lastOf(c.id), unread = S.messages.filter(x => x.conv === 'dm:' + c.id && x.dir === 'in' && !x.read).length;
    const sub = m ? `${esc(m.dir === 'out' ? 'You' : m.sender || c.name)}: ${esc(m.text)}` : S.roomOk.has(c.id) ? 'Logged in · no posts yet' : 'Tap to log in';
    return `<div class="conv" data-room="${esc(c.id)}"><div class="av room">${esc((c.name || '?')[0].toUpperCase())}</div><div><b>${esc(c.name)}</b>${S.roomOk.has(c.id) ? ' <span class="pill ok">in</span>' : ''}<div class="meta">${sub}</div></div><div class="cr">${m ? `<span class="meta">${ago(m.t)}</span>` : ''}${unread ? `<span class="unread">${unread}</span>` : ''}</div></div>`;
  }).join('') : `<p class="dim">No room servers yet. They show up after your radio hears their advert (Nodes › Adverts).</p>`;
}
$('#roomList').onclick = e => { const r = e.target.closest('[data-room]'); if (r) openConv('dm:' + r.dataset.room); };
function renderRoomBar() {
  const bar = $('#roomBar');
  const c = S.conv && S.conv.startsWith('dm:') ? contactById(S.conv.slice(3)) : null;
  if (!c || c.type !== 3 || S.roomOk.has(c.id)) { bar.hidden = true; $('#composer').hidden = S.conv && S.conv.startsWith('rg:'); return; }
  bar.hidden = false; $('#composer').hidden = true;
  bar.innerHTML = `<p class="meta" id="roomMsg">Room server: log in to read and post.</p><div class="row"><input id="roomPass" type="password" placeholder="Password" autocomplete="off" maxlength="15"><button class="primary" id="roomLogin">Log in</button><button id="roomGuest">Guest</button></div>`;
  const go = async pw => {
    $('#roomMsg').textContent = 'Logging in…';
    try {
      await radio.repLogin(c.id, pw, () => { $('#roomMsg').textContent = 'No answer direct, trying through the mesh…'; });
      S.roomOk.add(c.id); if (pw) roomPw.set(c.id, pw);
      toast('Logged in to ' + c.name); renderRoomBar();
    } catch (err) { $('#roomMsg').textContent = /timed out|No reply/i.test(err.message) ? 'No answer: out of range, or the password is wrong.' : 'Login failed: ' + err.message; }
  };
  $('#roomLogin').onclick = () => go($('#roomPass').value);
  $('#roomGuest').onclick = () => go('');
  const saved = roomPw.get(c.id);
  if (saved && radio.connected && !bar.dataset.tried) { bar.dataset.tried = c.id; go(saved); }
}

// ---- home: traffic monitor (packets slide from now on the left to 2 min on the right) ----
const TM = { mode: (() => { try { return localStorage.getItem('tmMode') || 'traffic'; } catch (e) { return 'traffic'; } })() };
function setTmMode(v) {
  TM.mode = v; try { localStorage.setItem('tmMode', v); } catch (e) { /* storage blocked */ }
  $$('#tmSeg button').forEach(b => b.classList.toggle('on', b.dataset.v === v));
  $('#tmPane').hidden = v !== 'traffic'; $('#wfMini').hidden = v !== 'wf';
  $('#tmTitle').textContent = v === 'traffic' ? 'Traffic monitor' : 'Waterfall';
}
$('#tmSeg').onclick = e => { const b = e.target.closest('button'); if (b) setTmMode(b.dataset.v); };
setTmMode(TM.mode);
const TM_LANES = ['Advert', 'Channel', 'DM', 'Ack', 'Other'];
const laneOfP = p => { const t = String(p.ptype || '').toUpperCase(); return t.startsWith('ADVERT') ? 0 : t.startsWith('GRP') ? 1 : t.startsWith('TXT') ? 2 : t.startsWith('ACK') ? 3 : 4; };
function drawTraffic() {
  const cv = $('#tmCanvas'); if (!cv || S.tab !== 'dash' || TM.mode !== 'traffic' || document.hidden) return;
  const r = cv.getBoundingClientRect(); if (!r.width) return;
  const dpr = window.devicePixelRatio || 1, W = Math.round(r.width * dpr), H = Math.round(r.height * dpr);
  if (cv.width !== W || cv.height !== H) { cv.width = W; cv.height = H; }
  const c = cv.getContext('2d'), cs = getComputedStyle(document.body);
  const col = k => cs.getPropertyValue(k).trim();
  const lane = [col('--green'), col('--acc'), col('--red'), col('--yel'), col('--dim')];
  c.setTransform(dpr, 0, 0, dpr, 0, 0); c.clearRect(0, 0, r.width, r.height);
  const lw = 62, gw = r.width - lw, lh = r.height / 5, now = Date.now(), WIN = 120000;
  c.font = '500 12px DM Sans, system-ui, sans-serif'; c.textBaseline = 'middle';
  for (let k = 0; k < 5; k++) {
    c.fillStyle = col('--dim'); c.fillText(TM_LANES[k], 0, k * lh + lh / 2);
    c.fillStyle = col('--second'); c.beginPath(); c.roundRect(lw, k * lh + 2, gw, lh - 4, 4); c.fill();
  }
  let last = null;
  for (const p of S.feed) {
    const age = now - p.t; if (age > WIN || age < 0) continue;
    if (!last) last = p;
    const k = laneOfP(p), x = lw + 4 + age / WIN * (gw - 14);
    const q = Math.max(.3, Math.min(1, ((p.snr ?? -5) + 15) / 25));
    c.globalAlpha = Math.round(q * 4) / 4; c.fillStyle = lane[k];
    c.fillRect(x, k * lh + 6, 6, lh - 12);
    if (age < 2500) { c.globalAlpha = 1; c.strokeStyle = col('--txt'); c.lineWidth = 1; c.strokeRect(x - 1.5, k * lh + 4.5, 9, lh - 9); }
  }
  c.globalAlpha = 1;
  $('#tmRate').textContent = radio.connected ? `${S.pktTimes.filter(t => now - t < 60000).length}/min` : '';
  $('#tmLast').textContent = last ? `Last: ${String(last.ptype || '').replace('_TXT', '').replace('TXT_MSG', 'DM')} ${(+last.snr).toFixed(1)} dB${last.rssi != null ? ' · ' + last.rssi + ' dBm' : ''}${last.sender ? ' · ' + last.sender : ''}` : radio.connected ? 'Listening for traffic…' : 'Connect your radio to see traffic.';
}
setInterval(drawTraffic, 250);

// About: build number, the radio it's talking to, credits
function openAbout() {
  showTab('about');
  $('#aboutVer').textContent = __BUILD__ ? 'v1.' + __BUILD__ : 'Test build';
  const rows = [];
  if (radio.connected) {
    rows.push(['Radio', esc((radio.self && radio.self.name) || 'Connected')]);
    rows.push(['Firmware', S.net === 'meshtastic' ? 'Meshtastic' : 'MeshCore']);
  } else rows.push(['Radio', 'Not connected']);
  $('#aboutRadio').innerHTML = rows.map(([a, b]) => `<div><span>${a}</span><b>${b}</b></div>`).join('');
}
$('#openAbout').onclick = openAbout;

// each page's ⚙ opens its own part of Settings
document.addEventListener('click', e => {
  const g = e.target.closest('[data-gear]'); if (!g) return;
  const which = g.dataset.gear;
  showTab('setup');
  const seg = $(`#setupSeg button[data-v="${which === 'contacts' ? 'radio' : 'app'}"]`); if (seg) seg.click();
  setTimeout(() => { const t = which === 'contacts' ? ($('#aaCard') || $('#rsSwitches')) : $('#setMsgs'); if (t) t.scrollIntoView({ block: 'start', behavior: 'smooth' }); }, 300);
});
