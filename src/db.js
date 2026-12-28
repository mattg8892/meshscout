// Local storage for MeshMap: everything lives in the app's IndexedDB.
// Record shapes are kept flat and JSON-friendly so they can sync to a
// Supabase table later without changes.

const DB_NAME = 'meshmap';
const DB_VER = 2;
let dbp = null;

function open() {
  if (dbp) return dbp;
  dbp = new Promise((resolve, reject) => {
    const req = indexedDB.open(DB_NAME, DB_VER);
    req.onupgradeneeded = () => {
      const db = req.result;
      if (!db.objectStoreNames.contains('points')) {
        const s = db.createObjectStore('points', { keyPath: 'id' });
        s.createIndex('t', 't');
        s.createIndex('session', 'session');
      }
      if (!db.objectStoreNames.contains('repeaters')) db.createObjectStore('repeaters', { keyPath: 'id' });
      if (!db.objectStoreNames.contains('sessions')) db.createObjectStore('sessions', { keyPath: 'id' });
      if (!db.objectStoreNames.contains('meta')) db.createObjectStore('meta');
      if (!db.objectStoreNames.contains('messages')) {
        const m = db.createObjectStore('messages', { keyPath: 'id' });
        m.createIndex('conv', 'conv');
      }
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
  return dbp;
}

function tx(store, mode, fn) {
  return open().then(db => new Promise((resolve, reject) => {
    const t = db.transaction(store, mode);
    const s = t.objectStore(store);
    let out;
    Promise.resolve(fn(s)).then(v => { out = v; });
    t.oncomplete = () => resolve(out);
    t.onerror = () => reject(t.error);
    t.onabort = () => reject(t.error);
  }));
}

const reqP = r => new Promise((res, rej) => { r.onsuccess = () => res(r.result); r.onerror = () => rej(r.error); });

export const uid = () => (crypto.randomUUID ? crypto.randomUUID() : 'id-' + Date.now().toString(36) + Math.random().toString(36).slice(2));

export const db = {
  put: (store, v) => tx(store, 'readwrite', s => { s.put(v); }),
  putMany: (store, list) => tx(store, 'readwrite', s => { for (const v of list) s.put(v); }),
  all: (store) => tx(store, 'readonly', s => reqP(s.getAll())),
  del: (store, key) => tx(store, 'readwrite', s => { s.delete(key); }),
  clear: (store) => tx(store, 'readwrite', s => { s.clear(); }),
  getMeta: (key, dflt = null) => tx('meta', 'readonly', s => reqP(s.get(key))).then(v => v === undefined ? dflt : v),
  setMeta: (key, v) => tx('meta', 'readwrite', s => { s.put(v, key); }),
  async deleteSession(id) {
    const pts = await this.all('points');
    await tx('points', 'readwrite', s => { for (const p of pts) if (p.session === id) s.delete(p.id); });
    await this.del('sessions', id);
  },
};

// ---------- export / import ----------

export async function exportAll() {
  const [points, repeaters, sessions, messages, settings] = await Promise.all([
    db.all('points'), db.all('repeaters'), db.all('sessions'), db.all('messages'), db.getMeta('settings', {}),
  ]);
  return { app: 'meshmap', format: 2, exportedAt: new Date().toISOString(), points, repeaters, sessions, messages, settings };
}

export async function importJson(obj) {
  if (!obj || obj.app !== 'meshmap') throw new Error('Not a Meshscout backup file');
  const have = new Set((await db.all('points')).map(p => p.id));
  const fresh = (obj.points || []).filter(p => p && p.id && !have.has(p.id));
  await db.putMany('points', fresh);
  await db.putMany('sessions', obj.sessions || []);
  const haveMsg = new Set((await db.all('messages')).map(m => m.id));
  await db.putMany('messages', (obj.messages || []).filter(m => m && m.id && !haveMsg.has(m.id)));
  const reps = await db.all('repeaters');
  const known = new Map(reps.map(r => [r.id, r]));
  const merged = (obj.repeaters || []).filter(r => r && r.id).map(r => {
    const k = known.get(r.id);
    return k && (k.seen || 0) > (r.seen || 0) ? k : r;
  });
  await db.putMany('repeaters', merged);
  return { points: fresh.length, repeaters: merged.length };
}

// MeshMapper text export (--- TX Log --- / --- RX Log --- / --- DISC Log ---)
const hitList = s => {
  const r = [], re = /([0-9A-F]{2,16})(?:\(R\))?\((-?[\d.]+)\)/gi;
  let m;
  while ((m = re.exec(s || ''))) r.push({ first: m[1].toUpperCase(), last: m[1].toUpperCase(), hops: 1, snr: +m[2], rssi: null });
  return r;
};

export async function importMeshMapper(text) {
  const session = { id: uid(), start: null, end: null, source: 'MeshMapper import', radio: 'MeshMapper' };
  const out = [];
  let sec = '';
  for (const raw of String(text).split(/\r?\n/)) {
    const l = raw.trim();
    if (!l) continue;
    const m = l.match(/^-+\s*(TX|RX|DISC)\s+Log/i);
    if (m) { sec = m[1].toUpperCase(); continue; }
    if (!sec || /^timestamp/i.test(l)) continue;
    const c = l.split(',');
    const t = Date.parse(c[0].replace(/(\.\d{3})\d+/, '$1'));
    if (isNaN(t)) continue;
    const base = { id: 'mm-' + sec + '-' + c[0], t, session: session.id, radio: 'MeshMapper', acc: null };
    if (sec === 'TX') out.push({ ...base, kind: 'tx', lat: +c[1], lon: +c[2], heard: hitList(c.slice(4).join(',')) });
    else if (sec === 'RX') {
      const path = (c[8] || '').split('|').filter(Boolean).map(s => s.toUpperCase());
      out.push({ ...base, kind: 'rx', lat: +c[6], lon: +c[7], snr: +c[2], rssi: +c[3], lastHop: (c[1] || '').toUpperCase() || null, hops: path.length, path });
    } else out.push({ ...base, kind: 'disc', lat: +c[1], lon: +c[2], noise: +c[3], heard: hitList(c.slice(5).join(',')) });
  }
  const pts = out.filter(p => isFinite(p.lat) && isFinite(p.lon) && p.lat && p.lon);
  if (!pts.length) throw new Error('No pings found in that file');
  const have = new Set((await db.all('points')).map(p => p.id));
  const fresh = pts.filter(p => !have.has(p.id));
  session.start = Math.min(...pts.map(p => p.t));
  session.end = Math.max(...pts.map(p => p.t));
  if (fresh.length) {
    await db.putMany('points', fresh);
    await db.put('sessions', session);
  }
  return { points: fresh.length, repeaters: 0 };
}

export function toKml(points, repeaters) {
  const esc = s => String(s).replace(/[<>&"]/g, c => ({ '<': '&lt;', '>': '&gt;', '&': '&amp;', '"': '&quot;' }[c]));
  const style = (id, color) => `<Style id="${id}"><IconStyle><color>${color}</color><scale>0.6</scale><Icon><href>http://maps.google.com/mapfiles/kml/shapes/shaded_dot.png</href></Icon></IconStyle></Style>`;
  const pm = points.map(p => {
    const v = pointValue(p);
    const st = p.kind === 'rx' ? 'rx' : v === null || v <= -14 ? 'dead' : v >= 5 ? 'good' : 'weak';
    const desc = p.kind === 'rx' ? `Heard ${p.lastHop || 'direct'} at ${p.snr} dB` :
      (p.heard && p.heard.length ? p.heard.map(h => `${h.first} ${h.snr} dB`).join(', ') : 'No repeater heard it');
    return `<Placemark><name>${esc(p.kind.toUpperCase())}</name><description>${esc(new Date(p.t).toLocaleString() + ' · ' + desc)}</description><styleUrl>#${st}</styleUrl><Point><coordinates>${p.lon},${p.lat},0</coordinates></Point></Placemark>`;
  }).join('');
  const rm = repeaters.filter(r => r.lat != null).map(r => `<Placemark><name>${esc(r.id.slice(0, 6) + (r.name ? ' ' + r.name : ''))}</name><Point><coordinates>${r.lon},${r.lat},0</coordinates></Point></Placemark>`).join('');
  return `<?xml version="1.0" encoding="UTF-8"?><kml xmlns="http://www.opengis.net/kml/2.2"><Document><name>Meshscout coverage</name>${style('good', 'ff6be38f')}${style('weak', 'ff63e4f7')}${style('dead', 'ff2c45e8')}${style('rx', 'ffff7ca0')}<Folder><name>Points</name>${pm}</Folder><Folder><name>Repeaters</name>${rm}</Folder></Document></kml>`;
}

// Coverage value for one point, in dB SNR. -14 means "nothing heard".
export function pointValue(p) {
  if (p.kind === 'rx') return isFinite(p.snr) ? p.snr : null;
  if (p.heard && p.heard.length) return Math.max(...p.heard.map(h => h.snr));
  return -14;
}
