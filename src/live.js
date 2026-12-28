// Live view: a MESHtop-style real-time map of mesh traffic.
// Sources: your own radio (what Dumpster Fire hears) and/or a CoreScope
// server (what the whole region's observers hear). Every packet is drawn as
// a streak from the sender, through the repeaters, to whoever heard it.
// Ideas and CoreScope field handling follow MESHtop (MIT, HamRadioDude).

import L from 'leaflet';

const TYPES = {
  chan: { label: 'Channel', color: '#4cc3ff' },
  advert: { label: 'Advert', color: '#f5a524' },
  dm: { label: 'DM', color: '#3fe0c5' },
  trace: { label: 'Trace', color: '#a87cff' },
  path: { label: 'Path', color: '#3fbf6a' },
  other: { label: 'Other', color: '#9a9aa0' },
};
const typeKey = n => {
  n = String(n || '').toUpperCase();
  if (n.startsWith('GRP')) return 'chan';
  if (n.startsWith('ADVERT')) return 'advert';
  if (n === 'TXT_MSG' || n.startsWith('TXT')) return 'dm';
  if (n.startsWith('TRACE')) return 'trace';
  if (n.startsWith('PATH')) return 'path';
  return 'other';
};
const typeLabel = n => {
  const k = typeKey(n);
  if (k !== 'other') return TYPES[k].label.toUpperCase();
  return String(n || 'PACKET').replace(/_/g, ' ');
};
const ROLE_COLOR = { repeater: '#d4d4d8', companion: '#707076', room: '#8f7cc8', sensor: '#5c8f74' };
const roleOf = r => {
  r = String(r ?? '').toLowerCase();
  if (r === '2' || r.includes('repeat')) return 'repeater';
  if (r === '3' || r.includes('room')) return 'room';
  if (r === '4' || r.includes('sensor')) return 'sensor';
  return 'companion';
};

// A diamond-shaped circle marker (canvas), MESHtop-style for repeaters.
const Diamond = L.CircleMarker.extend({
  _updatePath() {
    const r = this._renderer, ctx = r._ctx, p = this._point, s = this._radius * 1.3;
    if (!ctx || r._drawing === false || this._empty()) return;
    ctx.beginPath();
    ctx.moveTo(p.x, p.y - s); ctx.lineTo(p.x + s, p.y); ctx.lineTo(p.x, p.y + s); ctx.lineTo(p.x - s, p.y); ctx.closePath();
    r._fillStroke(ctx, this);
  },
});
const diamond = (ll, o) => new Diamond(ll, o);

export function createLive(ctx) {
  const { S, radio, Native, native, httpJson, db, toast, esc } = ctx;
  // Meshtastic mode: CoreScope is MeshCore-only, so only your own radio feeds Live
  const source = () => (ctx.net && ctx.net() === 'meshtastic') ? 'radio' : S.settings.liveSource;
  const nodeNet = n => String(n.key).startsWith('mt:') ? 'meshtastic' : 'meshcore';
  const curNet = () => ctx.net ? ctx.net() : 'meshcore';
  const $ = s => document.querySelector(s);

  const st = {
    nodes: new Map(),      // key (lower hex) -> node
    byName: new Map(),
    observers: new Map(),  // id -> {name,lat,lon}
    cards: [], cardByHash: new Map(),
    pkt: [], paused: false, night: true, showFeed: true,
    filters: { chan: true, advert: true, dm: true, trace: true, path: true, other: false },
    watch: new Set(), last: new Map(), quietAlerted: new Set(),
    wsState: 'off', started: false, lastPktAt: 0,
    streaks: [], loadedNodes: false, recent: [],
  };

  // ---------- map ----------
  const map = L.map('liveMap', { zoomControl: false, preferCanvas: true, attributionControl: true }).setView([42.2, -87.9], 8);
  map.attributionControl.setPrefix('');
  const E = 'https://server.arcgisonline.com/ArcGIS/rest/services/';
  const EA = { maxZoom: 18, attribution: 'Esri · Data: CoreScope / your radio' };
  const nightLayer = L.layerGroup([
    L.tileLayer(E + 'Canvas/World_Dark_Gray_Base/MapServer/tile/{z}/{y}/{x}', { ...EA, maxNativeZoom: 16 }),
    L.tileLayer(E + 'Canvas/World_Dark_Gray_Reference/MapServer/tile/{z}/{y}/{x}', { ...EA, maxNativeZoom: 16 }),
  ]);
  const dayLayer = L.tileLayer(E + 'World_Street_Map/MapServer/tile/{z}/{y}/{x}', EA);
  nightLayer.addTo(map);
  const nodeLayer = L.layerGroup().addTo(map);
  const svg = L.svg({ padding: 0.5 });
  const streakLayer = L.layerGroup().addTo(map);
  const meMarker = L.circleMarker([0, 0], { radius: 7, color: '#fff', weight: 3, fillColor: '#3aa0ff', fillOpacity: 1, interactive: false });
  const nodeRenderer = L.canvas({ padding: 0.3 });

  // ---------- nodes ----------
  function addNode(n) {
    if (!n || !n.key) return;
    const key = n.key.toLowerCase();
    const old = st.nodes.get(key);
    const node = { ...old, ...n, key };
    if (n.lat == null && old) { node.lat = old.lat; node.lon = old.lon; }
    st.nodes.set(key, node);
    if (node.name) st.byName.set(node.name, node);
    return node;
  }
  function seedLocalNodes() {
    for (const r of S.reps.values()) if (r.lat != null) addNode({ key: r.id, name: r.name || r.id.slice(0, 6), role: 'repeater', lat: r.lat, lon: r.lon });
    for (const c of S.contacts) if (c.lat != null) addNode({ key: c.id, name: c.name, role: c.type === 2 ? 'repeater' : c.type === 3 ? 'room' : 'companion', lat: c.lat, lon: c.lon, last: c.lastAdvert });
  }
  const hasLoc = n => n && n.lat != null && n.lon != null && (n.lat || n.lon);
  const dist2 = (a, b) => (a.lat - b.lat) ** 2 + ((a.lon - b.lon) * Math.cos(a.lat * Math.PI / 180)) ** 2;
  function byPrefix(hexId, near) {
    const p = hexId.toLowerCase();
    let best = null, bd = Infinity;
    for (const n of st.nodes.values()) {
      if (!hasLoc(n) || !n.key.startsWith(p)) continue;
      if (n.role && n.role !== 'repeater' && n.role !== 'room') continue;
      const d = near ? dist2(near, n) : 0;
      if (d < bd) { bd = d; best = n; }
    }
    return best;
  }

  let nodesDirty = true;
  function drawNodes() {
    if (!nodesDirty) return;
    nodesDirty = false;
    nodeLayer.clearLayers();
    const cutoff = Date.now() - 14 * 86400000;
    // Shrink dots as you zoom out so dense areas stay readable; full size from zoom 12 in.
    const z = map.getZoom(), k = Math.max(0.3, Math.min(1, 0.3 + (z - 6) * 0.117)), thin = z < 9;
    for (const n of st.nodes.values()) {
      if (!hasLoc(n) || nodeNet(n) !== curNet()) continue;
      const lastT = st.last.get(n.key) || n.last || 0;
      if (lastT && lastT < cutoff && !st.watch.has(n.key)) continue;
      const role = roleOf(n.role);
      const watched = st.watch.has(n.key);
      const recent = Date.now() - lastT < 600000; // heard in the last 10 min: brighter
      const m = (role === 'repeater' ? diamond : L.circleMarker)([n.lat, n.lon], {
        renderer: nodeRenderer, radius: (role === 'repeater' ? 5 : 3.5) * (watched ? Math.max(k, 0.7) : k), weight: watched ? 2.5 : thin ? 0.5 : 1,
        color: watched ? '#f7e463' : '#33363c', fillColor: ROLE_COLOR[role], fillOpacity: recent ? 1 : 0.55,
      }).on('click', () => nodePopup(n, m));
      m.addTo(nodeLayer);
      if (watched) m.bindTooltip(esc(n.name || n.key.slice(0, 6)), { permanent: true, direction: 'right', className: 'rlab', offset: [8, 0] });
    }
  }
  map.on('zoomend', () => { nodesDirty = true; drawNodes(); });
  function nodePopup(n, m) {
    const lastT = st.last.get(n.key) || n.last;
    const ago = lastT ? fmtAgo(Date.now() - lastT) + ' ago' : 'not heard yet';
    const w = st.watch.has(n.key);
    m.bindPopup(`<div class="pop"><b>${esc(n.name || 'Node')}</b><br><span class="dim">${esc(roleOf(n.role))} · ${esc(n.key.slice(0, 12))}</span><br>Last heard ${ago}<br><button class="watchBtn" data-key="${esc(n.key)}">${w ? 'Stop watching' : 'Watch this node'}</button></div>`).openPopup();
  }
  map.on('popupopen', e => {
    const b = e.popup.getElement().querySelector('.watchBtn');
    if (b) b.onclick = () => {
      const k = b.dataset.key;
      if (st.watch.has(k)) st.watch.delete(k); else st.watch.add(k);
      db.setMeta('watch', [...st.watch]);
      b.textContent = st.watch.has(k) ? 'Stop watching' : 'Watch this node';
      toast(st.watch.has(k) ? 'Watching: you\'ll get an alert when it goes quiet or comes back' : 'Stopped watching');
      nodesDirty = true; drawNodes();
    };
  });

  // ---------- streaks ----------
  function streak(pts, color) {
    if (st.paused || !st.started) return;
    if (pts.length < 2) {
      if (pts.length === 1) {
        const c = L.circleMarker(pts[0], { renderer: svg, radius: 10, color, weight: 3, fill: false, className: 'ping', interactive: false }).addTo(streakLayer);
        setTimeout(() => streakLayer.removeLayer(c), 1600);
      }
      return;
    }
    const line = L.polyline(pts, { renderer: svg, color, weight: 4, opacity: 0.95, className: 'streak', interactive: false, lineCap: 'round' }).addTo(streakLayer);
    const head = L.circleMarker(pts[pts.length - 1], { renderer: svg, radius: 4, color: '#fff', weight: 2, fillColor: color, fillOpacity: 1, interactive: false }).addTo(streakLayer);
    const el = line.getElement && line.getElement();
    if (el && el.getTotalLength) {
      const len = el.getTotalLength();
      el.style.strokeDasharray = `${len}`;
      el.style.strokeDashoffset = `${len}`;
      el.getBoundingClientRect();
      el.style.transition = 'stroke-dashoffset 1.1s ease-out, opacity 2.8s ease-in 1.4s';
      el.style.strokeDashoffset = '0';
      el.style.opacity = '0';
      const h = head.getElement && head.getElement();
      if (h) { h.style.transition = 'opacity 2.8s ease-in 1.4s'; h.getBoundingClientRect(); h.style.opacity = '0'; }
    }
    const rec = { line, head, t: Date.now() };
    st.streaks.push(rec);
    setTimeout(() => { streakLayer.removeLayer(line); streakLayer.removeLayer(head); }, 4500);
    while (st.streaks.length > 90) { const o = st.streaks.shift(); streakLayer.removeLayer(o.line); streakLayer.removeLayer(o.head); }
    if (st.streaks.length > 200) st.streaks = st.streaks.slice(-90);
  }

  // ---------- packets ----------
  // p: {hash,type,name,channel,text,senderKey,senderLat,senderLon,hops[],resolved[],observerId,observerName,obsLat,obsLon,snr,src}
  function handle(p) {
    const now = Date.now();
    st.pkt.push(now); st.lastPktAt = now;
    const k = typeKey(p.type);
    // who sent it
    let start = null;
    if (p.senderLat != null && (p.senderLat || p.senderLon)) start = { lat: p.senderLat, lon: p.senderLon };
    let sender = p.senderKey ? st.nodes.get(p.senderKey.toLowerCase()) : null;
    if (!sender && p.name) sender = st.byName.get(p.name) || null;
    if (!start && hasLoc(sender)) start = sender;
    if (p.senderKey && k === 'advert') sender = addNode({ key: p.senderKey, name: p.name, lat: start ? start.lat : null, lon: start ? start.lon : null, last: now, role: p.role });
    // route
    const pts = [];
    if (start) pts.push([start.lat, start.lon]);
    let prev = start;
    const hopNames = [];
    (p.hops || []).forEach((h, i) => {
      let n = p.resolved && p.resolved[i] ? st.nodes.get(String(p.resolved[i]).toLowerCase()) : null;
      if (!hasLoc(n)) n = byPrefix(h, prev || (p.obsLat != null ? { lat: p.obsLat, lon: p.obsLon } : null));
      hopNames.push(n && n.name ? n.name : h.toUpperCase());
      if (hasLoc(n)) { pts.push([n.lat, n.lon]); prev = n; checkBack(n, now); st.last.set(n.key, now); }
    });
    if (p.obsLat != null && (p.obsLat || p.obsLon)) pts.push([p.obsLat, p.obsLon]);
    if (sender) { checkBack(sender, now); st.last.set(sender.key, now); }
    trackAdvertPacket(p, k, hopNames);
    const pNet = p.net === 'mt' ? 'meshtastic' : 'meshcore';
    if (st.filters[k] && S.tab === 'live' && !document.hidden && pNet === curNet()) streak(pts, TYPES[k].color);
    if (st.filters[k] && pts.length) { st.recent.push({ pts, color: TYPES[k].color, t: now, net: pNet }); if (st.recent.length > 250) st.recent.splice(0, st.recent.length - 250); }

    // feed card (one per packet hash; more observers just add to it)
    const id = p.hash || `${p.type}|${p.name}|${Math.round(now / 3000)}`;
    let c = st.cardByHash.get(id);
    if (c) {
      if (p.src === 'radio') c.src = 'radio';
      if (p.observerName) c.observers.add(p.observerName);
      if (p.snr != null && (c.snr == null || p.snr > c.snr)) c.snr = p.snr;
      if (p.hops && p.hops.length > c.hops) { c.hops = p.hops.length; c.via = hopNames[0]; }
    } else {
      c = {
        id, t: now, type: p.type, k, name: p.name || cardName(p, k, hopNames),
        text: p.text || '', channel: p.channel, hops: (p.hops || []).length, snr: p.snr, via: hopNames[0] || (p.src === 'radio' ? 'direct' : ''),
        observers: new Set(p.observerName ? [p.observerName] : []), src: p.src, pts, net: p.net === 'mt' ? 'meshtastic' : 'meshcore',
      };
      st.cards.unshift(c); st.cardByHash.set(id, c);
      while (st.cards.length > 60) st.cardByHash.delete(st.cards.pop().id);
    }
    feedDirty = true;
    if (k === 'advert') nodesDirty = true;
  }

  function cardName(p, k, hopNames) {
    const T = String(p.type || '').toUpperCase();
    const by = p.observerName ? ` · heard by ${p.observerName}` : '';
    if (k === 'dm') return hopNames[0] ? `Direct message via ${hopNames[0]}` : 'Direct message';
    if (k === 'chan') return p.channel ? (p.channel.startsWith('#') ? p.channel : '#' + p.channel) : 'Private channel message';
    if (k === 'trace') return hopNames.length ? `Trace through ${hopNames.slice(0, 2).join(' › ')}` : 'Trace';
    if (k === 'path') return 'Route update';
    if (T.startsWith('ACK')) return 'Delivery receipt';
    if (T.startsWith('REQ') || T.startsWith('ANON')) return hopNames[0] ? `Request via ${hopNames[0]}` : 'Request (login/status)';
    if (T.startsWith('RESP')) return hopNames[0] ? `Reply via ${hopNames[0]}` : 'Reply to a request';
    if (T.startsWith('CONTROL')) return 'Discovery / control';
    return hopNames[0] ? `via ${hopNames[0]}` : (p.observerName ? `Heard by ${p.observerName}` : 'Packet');
  }

  // "back on the air" / "went quiet" alerts for watched nodes
  function checkBack(n, now) {
    if (!st.watch.has(n.key)) return;
    const prevT = st.last.get(n.key) || n.last || 0;
    if (prevT && now - prevT > (S.settings.quietHours || 6) * 3600000) {
      banner(`${n.name || n.key.slice(0, 6)} is back on the air`, `Quiet for ${fmtAgo(now - prevT)}`, '#3fbf6a');
    }
    st.quietAlerted.delete(n.key);
  }
  setInterval(() => {
    const now = Date.now(), lim = (S.settings.quietHours || 6) * 3600000;
    for (const k of st.watch) {
      const n = st.nodes.get(k); if (!n) continue;
      const t = st.last.get(k) || n.last;
      if (t && now - t > lim && !st.quietAlerted.has(k)) {
        st.quietAlerted.add(k);
        banner(`${n.name || k.slice(0, 6)} went quiet`, `Last heard ${fmtAgo(now - t)} ago`, '#e8452c');
      }
    }
  }, 60000);

  let bannerT;
  function banner(title, sub, color) {
    const b = $('#liveBanner');
    b.innerHTML = `<i style="background:${color}"></i><div><b>${esc(title)}</b><span>${esc(sub)}</span></div>`;
    b.hidden = false;
    clearTimeout(bannerT); bannerT = setTimeout(() => { b.hidden = true; }, 7000);
    if (ctx.notify) ctx.notify(title, sub);
  }

  // ---------- feed panel ----------
  let feedDirty = true;
  function renderFeed() {
    const now = Date.now();
    st.pkt = st.pkt.filter(t => now - t < 60000);
    $('#livePkt').textContent = `${st.pkt.length} pkt/min`;
    const live = now - st.lastPktAt < 15000;
    $('#livePill').className = 'livePill' + (live ? ' on' : '');
    $('#livePill').lastChild.textContent = st.paused ? ' PAUSED' : live ? ' LIVE' : ' QUIET';
    if (!feedDirty && now % 5 > 0) { /* still refresh ages below */ }
    feedDirty = false;
    const list = st.cards.filter(c => st.filters[c.k] && (c.net || 'meshcore') === curNet()).slice(0, 25);
    $('#liveCards').innerHTML = list.length ? list.map(c => {
      const col = TYPES[c.k].color;
      const meta = [c.hops ? `${c.hops} hop${c.hops > 1 ? 's' : ''}` : 'direct', c.snr != null ? `SNR ${c.snr > 0 ? '+' : ''}${(+c.snr).toFixed(1)}` : null, c.via ? `via ${c.via}` : null].filter(Boolean).join(' | ');
      const heard = c.observers.size > 1 ? ` · heard by ${c.observers.size}` : '';
      const tag = c.src === 'radio' ? '<span class="srcTag air">📻 your radio</span>' : '<span class="srcTag net">🌐 internet</span>';
      return `<div class="lcardx" data-id="${esc(c.id)}" style="--c:${col}"><div class="lt"><span class="ty" style="color:${col}">${esc(typeLabel(c.type))}${tag}</span><span class="ag">${fmtAgo(now - c.t, true)}</span></div>
        <div class="nm">${esc(c.name)}</div>${c.text ? `<div class="tx">${esc(c.text)}</div>` : ''}<div class="mt">${esc(meta)}${esc(heard)}</div></div>`;
    }).join('') : `<p class="dim small" style="padding:8px">${statusText()}</p>`;
  }
  function statusText() {
    const src = source();
    if (src !== 'radio' && st.wsState !== 'open') return st.wsState === 'error' ? 'Can\'t reach CoreScope right now. Retrying…' : 'Connecting to CoreScope…';
    if (src !== 'scope' && !radio.connected) return src === 'radio' ? 'Connect your radio to see what it hears.' : 'Waiting for traffic…';
    return 'Waiting for traffic…';
  }
  $('#liveCards').onclick = e => {
    const el = e.target.closest('[data-id]'); if (!el) return;
    const c = st.cardByHash.get(el.dataset.id);
    if (c && c.pts && c.pts.length) {
      if (c.pts.length > 1) map.fitBounds(c.pts, { padding: [60, 60], maxZoom: 12 }); else map.setView(c.pts[0], 12);
      const wasPaused = st.paused; st.paused = false; streak(c.pts, TYPES[c.k].color); st.paused = wasPaused;
    } else toast('No location known for this one');
  };
  setInterval(() => { if (S.tab === 'live') { renderFeed(); drawNodes(); } }, 1000);

  // ---------- controls ----------
  $('#liveZoomIn').onclick = () => map.zoomIn();
  $('#liveZoomOut').onclick = () => map.zoomOut();
  $('#liveMe').onclick = () => { if (S.fix) map.setView([S.fix.lat, S.fix.lon], Math.max(map.getZoom(), 10)); else toast('No GPS fix yet'); };
  $('#livePause').onclick = () => { st.paused = !st.paused; $('#livePause').textContent = st.paused ? '▶' : '❚❚'; renderFeed(); };
  $('#liveDay').onclick = () => {
    st.night = !st.night;
    if (st.night) { map.removeLayer(dayLayer); nightLayer.addTo(map); } else { map.removeLayer(nightLayer); dayLayer.addTo(map); }
    $('#liveDay').textContent = st.night ? 'DAY' : 'NIGHT';
  };
  $('#liveAdvert').onclick = () => ctx.advertPrompt && ctx.advertPrompt();
  $('#liveFeedToggle').onclick = () => { st.showFeed = !st.showFeed; $('#view-live').classList.toggle('nofeed', !st.showFeed); $('#liveFeedToggle').textContent = st.showFeed ? '‹' : '›'; setTimeout(() => map.invalidateSize(), 250); };
  $('#liveLegend').innerHTML = Object.entries(TYPES).map(([k, t]) => `<button data-k="${k}" class="${st.filters[k] ? 'on' : ''}"><i style="background:${t.color}"></i>${t.label}</button>`).join('');
  $('#liveLegend').onclick = e => {
    const b = e.target.closest('button'); if (!b) return;
    st.filters[b.dataset.k] = !st.filters[b.dataset.k];
    b.classList.toggle('on', st.filters[b.dataset.k]);
    renderFeed();
  };
  $('#liveSrc').onclick = () => {
    if (curNet() === 'meshtastic') return toast('Meshtastic mode shows what your own radio hears. Regional feeds are MeshCore only.');
    $('#liveSrcMenu').hidden = !$('#liveSrcMenu').hidden; paintSrc();
  };
  function paintSrc() {
    $$('#liveSrcMenu [data-src]').forEach(b => b.classList.toggle('on', b.dataset.src === S.settings.liveSource));
    const n = (S.settings.scopeUrls || []).length;
    const reg = n === 1 ? (ctx.regionName ? ctx.regionName(S.settings.scopeUrls[0]) : 'CoreScope') : `${n} regions`;
    $('#liveSrc').textContent = curNet() === 'meshtastic' ? 'Meshtastic · my radio' : { both: `${reg} + my radio`, scope: reg, radio: 'My radio only' }[S.settings.liveSource];
  }
  const $$ = s => [...document.querySelectorAll(s)];
  $('#liveSrcMenu').onclick = e => {
    const b = e.target.closest('[data-src]');
    if (b) { S.settings.liveSource = b.dataset.src; ctx.saveSettings(); paintSrc(); $('#liveSrcMenu').hidden = true; connectScope(); }
    if (e.target.closest('#liveSrcClose')) $('#liveSrcMenu').hidden = true;
    if (e.target.closest('#liveRegions')) { $('#liveSrcMenu').hidden = true; ctx.openRegions && ctx.openRegions(); }
  };

  // ---------- CoreScope (one or more regions) ----------
  const srv = new Map(); // url -> {url, label, state, retry, timer, loaded, ws}
  const clean = u => String(u || '').trim().replace(/\/+$/, '');
  const wanted = () => (source() === 'radio' || !st.started || st.bgSleep) ? [] : (S.settings.scopeUrls || []).map(clean).filter(Boolean);
  st.servers = srv;
  const loadedUrls = new Set();
  async function loadScopeNodes(s) {
    if (s.loaded) return;
    loadedUrls.add(s.url);
    try {
      for (let off = 0, page = 0; page < 40; page++) {
        const d = await httpJson(`${s.url}/api/nodes?limit=500&offset=${off}`);
        const list = d.nodes || [];
        for (const o of list) {
          const t = Math.max(Date.parse(o.last_heard || '') || 0, Date.parse(o.last_seen || '') || 0) || null;
          addNode({ key: o.public_key || o.pubKey, name: o.name, role: o.role, lat: o.lat, lon: o.lon, last: t });
        }
        off += list.length;
        if (!list.length || !(d.has_more || d.hasMore)) break;
      }
      const ob = await httpJson(`${s.url}/api/observers`);
      for (const o of ob.observers || []) st.observers.set(o.id, { name: o.name, lat: o.lat, lon: o.lon });
      s.loaded = true; nodesDirty = true; drawNodes();
    } catch (e) { console.warn('corescope nodes', s.url, e); }
  }
  function onScopeMessage(text) {
    let m; try { m = JSON.parse(text); } catch (e) { return; }
    if (m.type !== 'packet' || !m.data) return;
    const d = m.data;
    let pl = d.decoded && d.decoded.payload;
    if (!pl && typeof d.decoded_json === 'string') { try { pl = JSON.parse(d.decoded_json); } catch (e) { pl = null; } }
    pl = pl || {};
    const list = v => Array.isArray(v) ? v : (typeof v === 'string' && v[0] === '[' ? (() => { try { return JSON.parse(v); } catch (e) { return []; } })() : []);
    let hops = list(d.path_json); if (!hops.length && d.decoded && d.decoded.path) hops = list(d.decoded.path.hops);
    let resolved = list(d.resolved_path); if (resolved.length !== hops.length) resolved = [];
    const ob = st.observers.get(d.observer_id) || (d.observer_id ? st.nodes.get(String(d.observer_id).toLowerCase()) : null);
    handle({
      src: 'scope', hash: d.hash, type: (d.decoded && d.decoded.header && d.decoded.header.payloadTypeName) || d.payload_type_name || 'UNKNOWN',
      name: pl.name || pl.sender || '', channel: pl.channel, text: pl.text, senderKey: pl.pubKey,
      senderLat: isFinite(pl.lat) ? +pl.lat : null, senderLon: isFinite(pl.lon) ? +pl.lon : null, role: pl.type ?? pl.role,
      hops: hops.map(String), resolved, observerName: d.observer_name || (ob && ob.name) || '',
      obsLat: ob && ob.lat != null ? ob.lat : null, obsLon: ob && ob.lon != null ? ob.lon : null,
      snr: isFinite(d.snr) ? +d.snr : null,
    });
  }
  function closeServer(s) {
    clearTimeout(s.timer);
    s.state = 'off';
    if (native) Native.wsClose({ id: s.url }).catch(() => {}); else if (s.ws) { s.ws.onclose = null; s.ws.close(); }
  }
  function openServer(s) {
    if (s.state === 'open' || s.state === 'connecting') return;
    s.state = 'connecting';
    loadScopeNodes(s);
    const url = s.url.replace(/^http/, 'ws') + '/ws';
    if (native) Native.wsOpen({ id: s.url, url }).catch(e => onWsState({ id: s.url, state: 'error', message: e.message }));
    else {
      try {
        s.ws = new WebSocket(url);
        s.ws.onopen = () => onWsState({ id: s.url, state: 'open' });
        s.ws.onmessage = ev => onScopeMessage(ev.data);
        s.ws.onerror = () => onWsState({ id: s.url, state: 'error', message: 'blocked' });
        s.ws.onclose = () => onWsState({ id: s.url, state: 'closed' });
      } catch (e) { onWsState({ id: s.url, state: 'error', message: e.message }); }
    }
  }
  function connectScope() {
    const want = new Set(wanted());
    for (const [u, s] of srv) if (!want.has(u)) { closeServer(s); srv.delete(u); }
    for (const u of want) {
      if (!srv.has(u)) srv.set(u, { url: u, state: 'closed', retry: 0, timer: null, loaded: loadedUrls.has(u) });
      openServer(srv.get(u));
    }
    st.wsState = [...srv.values()].some(s => s.state === 'open') ? 'open' : srv.size ? ([...srv.values()].every(s => s.state === 'error') ? 'error' : 'connecting') : 'off';
    if (ctx.onServers) ctx.onServers();
  }
  function onWsState(d) {
    const s = srv.get(d.id); if (!s) return;
    s.state = d.state === 'open' ? 'open' : d.state === 'error' ? 'error' : 'closed';
    s.error = d.message || null;
    if (s.state === 'open') s.retry = 0;
    else {
      const wait = Math.min(60000, 3000 * 2 ** s.retry++);
      clearTimeout(s.timer);
      s.timer = setTimeout(() => { if (srv.get(s.url) === s) { s.state = 'closed'; openServer(s); } }, wait);
    }
    st.wsState = [...srv.values()].some(x => x.state === 'open') ? 'open' : [...srv.values()].every(x => x.state === 'error') ? 'error' : 'connecting';
    if (ctx.onServers) ctx.onServers();
  }
  if (native) {
    Native.addListener('wsMessage', d => onScopeMessage(d.data)).catch(() => {});
    Native.addListener('wsState', d => onWsState(d)).catch(() => {});
  }

  // ---------- your own radio ----------
  radio.addEventListener('packet', ({ detail: i }) => {
    if (source() === 'scope') return;
    handle({
      src: 'radio', net: i.net, hash: null, type: i.ptype, name: i.sender || (i.mine ? 'Your packet' : ''), channel: i.channel, text: i.preview,
      senderKey: i.senderKey, senderLat: i.senderLat, senderLon: i.senderLon, role: i.advType,
      hops: i.path || [], resolved: [], observerName: S.radioName || 'your radio',
      obsLat: S.fix ? S.fix.lat : null, obsLon: S.fix ? S.fix.lon : null, snr: i.snr,
    });
  });


  // ---------- your advert, visualized ----------
  const advLayer = L.layerGroup().addTo(map);
  st.adv = null;
  const km = (a, b) => { const r = Math.PI / 180, x = Math.sin((b[0] - a[0]) * r / 2) ** 2 + Math.cos(a[0] * r) * Math.cos(b[0] * r) * Math.sin((b[1] - a[1]) * r / 2) ** 2; return 12742 * Math.asin(Math.sqrt(x)); };
  function trackAdvert(selfKey, origin, flood) {
    map.invalidateSize();
    advLayer.clearLayers();
    st.adv = { key: selfKey.toLowerCase(), origin, flood, t: Date.now(), reps: new Set(), obs: new Set(), maxHops: 0, farKm: 0, seen: new Set() };
    if (origin) L.circleMarker([origin.lat, origin.lon], { renderer: svg, radius: 9, color: '#f7e463', weight: 3, fillColor: '#3aa0ff', fillOpacity: 1, className: 'advOrigin', interactive: false }).addTo(advLayer);
    if (origin) for (const r of [8, 16, 24]) L.circleMarker([origin.lat, origin.lon], { renderer: svg, radius: r, color: '#f7e463', weight: 2, fill: false, className: 'advRing', interactive: false }).addTo(advLayer);
    if (origin) map.setView([origin.lat, origin.lon], 11);
    map.once('dragstart', () => { if (st.adv) st.adv.userMoved = true; });
    renderAdv();
    clearTimeout(st.advT); st.advT = setTimeout(() => { if (st.adv) { st.adv.done = true; renderAdv(); } }, 120000);
  }
  function trackAdvertPacket(p, k, hopNames) {
    const a = st.adv;
    if (!a || a.done || k !== 'advert' || !p.senderKey || p.senderKey.toLowerCase() !== a.key) return;
    if (Date.now() - a.t > 120000) return;
    // build the path from where you are, through each repeater, to whoever heard it
    const pts = a.origin ? [[a.origin.lat, a.origin.lon]] : [];
    let prev = a.origin;
    (p.hops || []).forEach((h, i) => {
      let n = p.resolved && p.resolved[i] ? st.nodes.get(String(p.resolved[i]).toLowerCase()) : null;
      if (!hasLoc(n)) n = byPrefix(h, prev);
      if (hasLoc(n)) { pts.push([n.lat, n.lon]); prev = n; }
      a.reps.add(n && n.name ? n.name : String(h).toUpperCase());
    });
    const mine = p.src === 'radio';
    if (!mine && p.obsLat != null) pts.push([p.obsLat, p.obsLon]);
    if (!mine) a.obs.add(p.observerName || 'station');
    a.maxHops = Math.max(a.maxHops, (p.hops || []).length);
    for (const q of pts) if (a.origin) a.farKm = Math.max(a.farKm, km([a.origin.lat, a.origin.lon], q));
    const sig = pts.map(q => q.join(',')).join('|');
    if (pts.length > 1 && !a.seen.has(sig)) {
      a.seen.add(sig);
      L.polyline(pts, { renderer: svg, color: '#f7e463', weight: 4, opacity: 0.9, className: 'routeLine', interactive: false }).addTo(advLayer);
      const end = pts[pts.length - 1];
      L.circleMarker(end, { renderer: svg, radius: 6, color: '#33363c', weight: 2, fillColor: mine ? '#f5a524' : '#4fd18b', fillOpacity: 1, interactive: false })
        .bindTooltip(esc(mine ? (hopNames[hopNames.length - 1] || 'repeater') : (p.observerName || 'station')), { direction: 'top', className: 'rlab', offset: [0, -6] }).addTo(advLayer);
      if (S.tab === 'live') streak(pts, '#f7e463');
      // keep the whole spread in view (until you move the map yourself)
      a.all = (a.all || []).concat(pts);
      map.invalidateSize();
      if (!a.userMoved) map.fitBounds(a.all, { paddingTopLeft: [50, 50], paddingBottomRight: [60, 190], maxZoom: 12, animate: true });
    }
    renderAdv();
  }
  function renderAdv() {
    const a = st.adv, el = $('#advPanel');
    if (!a) { el.hidden = true; return; }
    el.hidden = false;
    const mi = a.farKm / 1.609;
    const live = source() !== 'radio';
    el.innerHTML = `<div class="advTop"><b>📣 Your ${a.flood ? 'flood' : 'zero-hop'} advert</b><button id="advClose">✕</button></div>
      <div class="advStats"><div><b>${a.reps.size}</b><span>repeaters</span></div><div><b>${a.obs.size}</b><span>stations heard it</span></div><div><b>${a.maxHops}</b><span>max hops</span></div><div><b>${mi ? mi.toFixed(mi < 10 ? 1 : 0) : '–'}</b><span>miles reached</span></div></div>
      <p class="meta">${a.done ? 'Done listening.' : 'Listening for 2 minutes…'} ${!live ? 'Turn on CoreScope in the Live source to see how far it spread.' : a.obs.size || a.reps.size ? 'Yellow lines are the paths your advert took.' : 'Nothing heard yet. Flood adverts can take a few seconds to cross the mesh.'}</p>`;
    $('#advClose').onclick = () => { st.adv = null; advLayer.clearLayers(); renderAdv(); };
  }

  // ---------- lifecycle ----------
  async function start() {
    if (!st.started) {
      st.started = true;
      st.watch = new Set(await db.getMeta('watch', []));
      seedLocalNodes();
      paintSrc();
      if (S.fix) map.setView([S.fix.lat, S.fix.lon], 9);
    }
    setTimeout(() => map.invalidateSize(), 40);
    if (S.fix) meMarker.setLatLng([S.fix.lat, S.fix.lon]).addTo(map);
    connectScope();
    nodesDirty = true; drawNodes(); renderFeed();
  }
  function onFix(f) { if (st.started) meMarker.setLatLng([f.lat, f.lon]).addTo(map); }

  function setNet() {
    seedLocalNodes(); nodesDirty = true; drawNodes(); paintSrc(); renderFeed();
    connectScope();
  }
  // While mapping in the background, drop the internet feed so nothing competes with pings.
  function sleep(on) { if (st.bgSleep === on) return; st.bgSleep = on; connectScope(); }
  return { sleep, start, onFix, handle, st, map, TYPES, trackAdvert, paintSrc, setNet, reconnect: () => { for (const s of srv.values()) closeServer(s); srv.clear(); connectScope(); }, servers: srv };
}

function fmtAgo(ms, short) {
  const s = Math.max(0, Math.round(ms / 1000));
  if (s < 60) return s + 's';
  if (s < 3600) return Math.round(s / 60) + 'm';
  if (s < 86400 * 2) return Math.round(s / 3600) + 'h';
  return Math.round(s / 86400) + 'd';
}
