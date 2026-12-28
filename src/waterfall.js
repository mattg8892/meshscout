// Packet waterfall: an SDR-style scrolling view of every packet your radio
// hears. The LoRa chip can't sweep a band, so instead of frequency the x axis
// is signal quality (SNR): each repeater tends to land in its own "lane".
// Top of the screen is now; packets fall downward as they age.
// All data comes from your own radio (RX log); nothing from the internet.

const SNR_MIN = -20, SNR_MAX = 16;
const KEEP_MS = 60 * 60 * 1000, KEEP_MAX = 3000;
const TYPE_COL = { chan: '#4cc3ff', advert: '#f5a524', dm: '#3fe0c5', trace: '#a87cff', path: '#3fbf6a', other: '#9a9aa0' };
const typeKey = n => {
  n = String(n || '').toUpperCase();
  if (n.startsWith('GRP')) return 'chan';
  if (n.startsWith('ADVERT')) return 'advert';
  if (n.startsWith('TXT')) return 'dm';
  if (n.startsWith('TRACE')) return 'trace';
  if (n.startsWith('PATH')) return 'path';
  return 'other';
};
const TYPE_NAME = { chan: 'Channel msg', advert: 'Advert', dm: 'DM', trace: 'Trace', path: 'Path', other: 'Packet' };

// SDR-style heat palette for RSSI: deep blue (weak) -> cyan -> green -> yellow -> red (strong)
const HEAT = [[0, [20, 40, 140]], [0.25, [30, 140, 230]], [0.5, [40, 220, 140]], [0.72, [245, 230, 70]], [1, [255, 70, 50]]];
function heat(f) {
  f = Math.max(0, Math.min(1, f));
  for (let i = 1; i < HEAT.length; i++) {
    const [b, cb] = HEAT[i], [a, ca] = HEAT[i - 1];
    if (f <= b) { const k = (f - a) / (b - a); return `rgb(${ca.map((v, j) => Math.round(v + (cb[j] - v) * k)).join(',')})`; }
  }
  return 'rgb(255,70,50)';
}
const rssiFrac = r => r == null ? 0.4 : (r + 125) / 65; // -125 dBm .. -60 dBm

// LoRa time-on-air, SF7 / 62.5 kHz / CR 4/5 (Chicagoland MeshCore), in ms
function airtimeMs(len) {
  const sf = 7, ts = (2 ** sf) / 62.5; // ms per symbol
  const n = 8 + Math.max(Math.ceil((8 * (len || 40) - 4 * sf + 28 + 16) / (4 * sf)) * 5, 0);
  return (16 + 4.25 + n) * ts;
}

export function createWaterfall({ radio, S, nameFor, esc }) {
  const buf = [];
  let el = null, cv, sp, raf = 0, open = false, paused = false, pausedAt = 0, colorBy = 'rssi', sel = null, lastDraw = 0, mini = null;
  let winMin = 5, view = 'lanes', setView = () => {};
  const rf = { img: null, last: null, hold: null, timer: 0, supported: null, msg: '', n: 0 };
  try { view = localStorage.getItem('wfView') || 'lanes'; } catch (e) { /* storage blocked */ }
  try { winMin = +(localStorage.getItem('wfWin') || 5) || 5; } catch (e) { /* storage blocked */ }

  radio.addEventListener('packet', ({ detail: p }) => {
    if (p.snr == null || !isFinite(p.snr)) return;
    const k = typeKey(p.ptype);
    let via = null;
    if (p.lastHop) via = nameFor(p.lastHop) || String(p.lastHop).toUpperCase();
    else if (k === 'advert' && p.hops === 0 && p.sender) via = p.sender;
    buf.push({
      t: p.t || Date.now(), snr: +p.snr, rssi: p.rssi, k, via, hops: p.hops, route: p.route,
      sender: p.sender, channel: p.channel, preview: p.preview, mine: p.mine, len: p.len, net: p.net,
    });
    const cut = Date.now() - KEEP_MS;
    while (buf.length && (buf.length > KEEP_MAX || buf[0].t < cut)) buf.shift();
    if (open) renderStats();
    if (open && view === 'rf') rfTag(buf[buf.length - 1]);
  });

  const now = () => paused ? pausedAt : Date.now();
  const winMs = () => winMin * 60000;

  function build() {
    el = document.createElement('div');
    el.id = 'wfView';
    el.innerHTML = `
      <div class="wfHead">
        <div><b>〰 Waterfall</b><div class="meta" id="wfSub"></div></div>
        <button id="wfClose" class="round small" aria-label="Close">✕</button>
      </div>
      <div class="wfStats" id="wfStats"></div>
      <div class="wfPlot">
        <canvas id="wfSpec"></canvas>
        <canvas id="wfCv"></canvas>
        <div class="wfInfo" id="wfInfo" hidden></div>
      </div>
      <div class="wfCtl">
        <div class="wfWin">
          <button id="wfLess" class="round small" aria-label="Shorter">◀</button>
          <input id="wfRange" type="range" min="1" max="30" step="1">
          <button id="wfMore" class="round small" aria-label="Longer">▶</button>
          <span id="wfWinLab" class="wfWinLab"></span>
        </div>
        <div class="wfLegend" id="wfLegend"></div>
        <div class="wfBtns">
          <button id="wfViewBtn">〰 SNR lanes</button>
          <button id="wfColor">🎨 Strength</button>
          <button id="wfPause">❚❚ Pause</button>
        </div>
        <p class="meta wfHelp">Each streak is one packet your radio heard. Left to right is signal quality (SNR); top is now. The red line is the SF7 decode limit: packets near it are barely making it, and anything weaker never shows up at all.</p>
      </div>`;
    document.body.appendChild(el);
    cv = el.querySelector('#wfCv'); sp = el.querySelector('#wfSpec');
    el.querySelector('#wfClose').onclick = close;
    const range = el.querySelector('#wfRange');
    const setWin = v => {
      winMin = Math.max(1, Math.min(30, v)); range.value = winMin;
      el.querySelector('#wfWinLab').textContent = winMin + ' min';
      try { localStorage.setItem('wfWin', winMin); } catch (e) { /* ignore */ }
      renderStats(); draw(true);
    };
    range.oninput = () => setWin(+range.value);
    el.querySelector('#wfLess').onclick = () => setWin(winMin - 1);
    el.querySelector('#wfMore').onclick = () => setWin(winMin + 1);
    setWin(winMin);
    legend();
    el.querySelector('#wfColor').onclick = e => {
      colorBy = colorBy === 'rssi' ? 'type' : 'rssi';
      e.currentTarget.textContent = colorBy === 'rssi' ? '🎨 Strength' : '🎨 Type';
      legend(); draw(true);
    };
    const vb = el.querySelector("#wfViewBtn");
    const paintView = () => {
      vb.textContent = view === 'spec' ? '📈 Spectrum' : view === 'rf' ? '📡 Live RF' : '〰 SNR lanes'; help();
      el.querySelector('.wfWin').hidden = view === 'rf';
      requestAnimationFrame(() => { size(); rf.img = null; draw(true); });
      clearTimeout(rf.timer); if (view === 'rf' && open) rfLoop();
    };
    vb.onclick = () => {
      view = view === 'lanes' ? 'spec' : view === 'spec' && rf.supported !== false ? 'rf' : 'lanes';
      try { localStorage.setItem('wfView', view); } catch (e) {}
      paintView();
    };
    setView = v => { view = v; paintView(); };
    paintView();
    el.querySelector('#wfPause').onclick = e => {
      paused = !paused; if (paused) pausedAt = Date.now();
      e.currentTarget.textContent = paused ? '▶ Resume' : '❚❚ Pause';
    };
    cv.addEventListener('click', ev => pick(ev));
    el.querySelector('#wfInfo').onclick = () => { sel = null; el.querySelector('#wfInfo').hidden = true; draw(true); };
    window.addEventListener('resize', () => { if (open) { size(); draw(true); } });
  }

  function help() {
    const hp = el && el.querySelector('.wfHelp'); if (!hp) return;
    hp.textContent = view === 'rf'
      ? 'Live RF: your radio really sweeps 500 kHz around your channel about three times a second, so you see actual energy, including signals it can\'t decode and noise. Packets it does decode are tagged on the channel. Needs the Meshscout spectrum firmware; it misses a little traffic while sweeping.'
      : view === 'spec'
      ? 'Spectrum view, like a tinySA: every packet sits on your channel, as wide as the signal (62.5 kHz) and as tall as it was long on air. Height in the top trace is signal strength in dBm. Drawn from what your radio decoded.'
      : 'Each streak is one packet your radio heard. Left to right is signal quality (SNR); top is now. The red line is the SF7 decode limit: packets near it are barely making it, and anything weaker never shows up at all.';
  }
  function legend() {
    const L = el && el.querySelector('#wfLegend'); if (!L) return;
    if (colorBy === 'type') {
      L.innerHTML = Object.keys(TYPE_COL).map(k => `<span><i style="background:${TYPE_COL[k]}"></i>${TYPE_NAME[k]}</span>`).join('') + '<span><i class="mine"></i>Yours</span>';
    } else {
      const stops = [0, .25, .5, .72, 1].map(f => heat(f)).join(',');
      L.innerHTML = `<span class="wfGrad"><em>weak −125</em><b style="background:linear-gradient(90deg,${stops})"></b><em>−60 dBm strong</em></span><span><i class="mine"></i>Yours</span>`;
    }
  }
  function size(T = { cv, sp }) {
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    for (const c of [T.cv, T.sp]) {
      const r = c.getBoundingClientRect();
      c.width = Math.max(1, Math.round(r.width * dpr)); c.height = Math.max(1, Math.round(r.height * dpr));
      c._dpr = dpr; c._w = r.width; c._h = r.height;
    }
    // static noise texture, scrolled behind the packets like a real waterfall
    const noise = document.createElement('canvas'); T.cv._noise = noise;
    noise.width = Math.max(1, Math.round(T.cv._w / 2)); noise.height = 256;
    const nx = noise.getContext('2d'), img = nx.createImageData(noise.width, noise.height);
    for (let i = 0; i < img.data.length; i += 4) {
      const v = Math.random() ** 3;
      img.data[i] = 8 + v * 18; img.data[i + 1] = 14 + v * 40; img.data[i + 2] = 48 + v * 90; img.data[i + 3] = 255;
    }
    nx.putImageData(img, 0, 0);
  }

  const xOf = (snr, w) => (Math.max(SNR_MIN, Math.min(SNR_MAX, snr)) - SNR_MIN) / (SNR_MAX - SNR_MIN) * w;

  function drawAxes(c, w, h, labels) {
    c.font = '11px system-ui, sans-serif'; c.textBaseline = 'top';
    for (let s = -20; s <= SNR_MAX; s += 5) {
      const x = xOf(s, w);
      c.strokeStyle = 'rgba(255,255,255,.08)'; c.lineWidth = 1;
      c.beginPath(); c.moveTo(x, 0); c.lineTo(x, h); c.stroke();
      if (labels) { c.fillStyle = 'rgba(230,232,238,.7)'; c.fillText((s > 0 ? '+' : '') + s, x + 3, 3); }
    }
    // decode limit for SF7 (~ -7.5 dB)
    const lx = xOf(-7.5, w);
    c.fillStyle = 'rgba(232,69,44,.10)'; c.fillRect(0, 0, lx, h);
    c.strokeStyle = 'rgba(232,69,44,.85)'; c.setLineDash([5, 4]); c.lineWidth = 1.5;
    c.beginPath(); c.moveTo(lx, 0); c.lineTo(lx, h); c.stroke(); c.setLineDash([]);
  }

  function colorOf(p) { return colorBy === 'type' ? TYPE_COL[p.k] : heat(rssiFrac(p.rssi)); }

  // ---------- spectrum view: packets drawn the way a spectrum analyzer shows them ----------
  const D_MIN = -130, D_MAX = -30, SPAN = 0.5;
  const chan = () => {
    const me = radio.self || {};
    return { f: me.radioFreq ? me.radioFreq / 1000 : 910.525, bw: me.radioBw ? me.radioBw / 1e6 : 0.0625 };
  };
  const nfloor = () => (S.stats && S.stats.noiseFloor != null ? S.stats.noiseFloor : -120);
  function specTop(t, sp) {
    const c = sp.getContext('2d'), w = sp._w, h = sp._h, { f, bw } = chan(), nf = nfloor();
    c.setTransform(sp._dpr, 0, 0, sp._dpr, 0, 0);
    c.fillStyle = '#0a0f24'; c.fillRect(0, 0, w, h);
    const Y = v => 4 + (1 - (Math.max(D_MIN, Math.min(D_MAX, v)) - D_MIN) / (D_MAX - D_MIN)) * (h - 8);
    c.strokeStyle = 'rgba(150,170,255,.13)'; c.lineWidth = 1; c.font = '10px system-ui, sans-serif'; c.textBaseline = 'middle';
    for (let d = -120; d <= -40; d += 20) { c.beginPath(); c.moveTo(0, Y(d)); c.lineTo(w, Y(d)); c.stroke(); c.fillStyle = 'rgba(230,232,238,.55)'; c.textAlign = 'right'; c.fillText(d, w - 3, Y(d)); }
    for (let i = 1; i < 10; i++) { const x = i / 10 * w; c.beginPath(); c.moveTo(x, 0); c.lineTo(x, h); c.stroke(); }
    c.textAlign = 'left';
    const N = Math.max(60, Math.round(w / 2)), live = new Float32Array(N).fill(-200), hold = new Float32Array(N).fill(-200), win = winMs();
    const half = bw / 2 / SPAN * (N - 1), cx = (N - 1) / 2;
    for (const p of buf) {
      const age = t - p.t; if (age < 0 || age > win || p.rssi == null) continue;
      const on = airtimeMs(p.len), dec = age < on ? 1 : Math.exp(-(age - on) / 500);
      for (let i = 0; i < N; i++) {
        const d = Math.abs(i - cx), sk = d <= half ? 0 : (d - half) * 3.2; // flat top, steep skirts
        const v = p.rssi - sk;
        if (v > hold[i]) hold[i] = v;
        if (dec > 0.02) live[i] = Math.max(live[i], nf + (v - nf) * dec);
      }
    }
    const tr = i => Math.max(live[i], nf + (Math.random() - 0.5) * 4);
    c.strokeStyle = 'rgba(160,190,255,.35)'; c.beginPath();
    for (let i = 0; i < N; i++) { const x = i / (N - 1) * w, y = Y(Math.max(hold[i], nf)); i ? c.lineTo(x, y) : c.moveTo(x, y); } c.stroke();
    const grd = c.createLinearGradient(0, 0, 0, h); grd.addColorStop(0, 'rgba(255,230,80,.8)'); grd.addColorStop(1, 'rgba(40,140,230,.12)');
    const pts = Array.from({ length: N }, (_, i) => [i / (N - 1) * w, Y(tr(i))]);
    c.beginPath(); c.moveTo(0, h); pts.forEach(([x, y]) => c.lineTo(x, y)); c.lineTo(w, h); c.closePath(); c.fillStyle = grd; c.fill();
    c.strokeStyle = '#ffe866'; c.lineWidth = 1.3; c.beginPath(); pts.forEach(([x, y], i) => i ? c.lineTo(x, y) : c.moveTo(x, y)); c.stroke(); c.lineWidth = 1;
    let pk = -999; for (let i = 0; i < N; i++) pk = Math.max(pk, live[i]);
    c.fillStyle = '#ffe866'; c.font = '11px ui-monospace, monospace'; c.textBaseline = 'top';
    c.fillText(`${f.toFixed(3)} MHz  ${pk > nf + 1 ? pk.toFixed(0) : nf.toFixed(0)} dBm`, 6, 3);
    c.fillStyle = 'rgba(230,232,238,.6)'; c.textBaseline = 'bottom'; c.fillText(`SPAN ${SPAN * 1000} kHz`, 6, h - 2);
  }
  function specFall(t, cv, small) {
    const c = cv.getContext('2d'), w = cv._w, h = cv._h, win = winMs(), noise = cv._noise, { bw } = chan();
    c.setTransform(cv._dpr, 0, 0, cv._dpr, 0, 0);
    const off = ((t / win) * h) % noise.height;
    for (let y = -noise.height + off; y < h; y += noise.height) c.drawImage(noise, 0, y, w, noise.height);
    c.strokeStyle = 'rgba(150,170,255,.10)';
    for (let i = 1; i < 10; i++) { const x = i / 10 * w; c.beginPath(); c.moveTo(x, 0); c.lineTo(x, h); c.stroke(); }
    const cw = Math.max(10, bw / SPAN * w), x0 = w / 2 - cw / 2;
    const hits = [], labY = [];
    for (let i = buf.length - 1; i >= 0; i--) {
      const p = buf[i], age = t - p.t;
      if (age < 0) continue; if (age > win) break;
      const y = age / win * h, hh = Math.max(4, airtimeMs(p.len) / win * h), col = colorOf(p);
      c.save();
      c.shadowColor = col; c.shadowBlur = age < 3000 ? 16 : 6; c.globalAlpha = 0.6 + 0.4 * Math.exp(-age / win * 2);
      const g = c.createLinearGradient(x0, 0, x0 + cw, 0);
      g.addColorStop(0, 'rgba(0,0,0,0)'); g.addColorStop(0.12, col); g.addColorStop(0.88, col); g.addColorStop(1, 'rgba(0,0,0,0)');
      c.fillStyle = g; c.fillRect(x0, y, cw, hh);
      if (hh > 10) { // LoRa chirps: diagonal sweeps across the channel
        c.shadowBlur = 0; c.globalAlpha = 0.35; c.strokeStyle = '#fff'; c.lineWidth = 1;
        for (let k = 0; k < hh; k += 6) { c.beginPath(); c.moveTo(x0 + cw * 0.1, y + k + 6); c.lineTo(x0 + cw * 0.9, y + k); c.stroke(); }
      }
      if (p.mine) { c.globalAlpha = 1; c.shadowBlur = 0; c.strokeStyle = '#fff'; c.lineWidth = 1.5; c.strokeRect(x0, y, cw, hh); }
      c.restore();
      hits.push({ p, x: w / 2, y: y + hh / 2 });
      const name = p.via || (p.route === 'direct' ? 'direct' : TYPE_NAME[p.k]);
      if (!small && !labY.some(q => Math.abs(q - y) < 13)) {
        labY.push(y);
        c.font = '11px system-ui, sans-serif'; c.textBaseline = 'top';
        const tx = x0 + cw + 6, tw = c.measureText(name).width;
        c.fillStyle = 'rgba(0,0,0,.55)'; c.fillRect(tx - 2, y - 1, tw + 4 + 44, 14);
        c.fillStyle = '#eef0f4'; c.fillText(name, tx, y);
        c.fillStyle = '#ffe866'; c.fillText(p.rssi != null ? ` ${p.rssi}` : '', tx + tw, y);
      }
    }
    if (!small) {
      c.fillStyle = 'rgba(230,232,238,.55)'; c.font = '10px system-ui, sans-serif'; c.textBaseline = 'middle';
      const step = winMin <= 2 ? 0.5 : winMin <= 10 ? 1 : 5;
      for (let m = step; m < winMin; m += step) { const y = m * 60000 / win * h; c.fillRect(0, y, 6, 1); c.fillText(`-${m}m`, 8, y); }
    }
    cv._hits = hits;
    if (sel) { const q = hits.find(z => z.p === sel); if (q) { c.strokeStyle = '#fff'; c.lineWidth = 2; c.beginPath(); c.arc(q.x, q.y, 14, 0, Math.PI * 2); c.stroke(); } }
  }

  function drawSpectrum(t, sp) {
    if (view === 'spec' || (view === 'rf' && sp.classList.contains('wfmSpec'))) return specTop(t, sp);
    if (view === 'rf') return rfTop(sp);
    const c = sp.getContext('2d'), w = sp._w, h = sp._h;
    c.setTransform(sp._dpr, 0, 0, sp._dpr, 0, 0);
    c.fillStyle = '#0a0f24'; c.fillRect(0, 0, w, h);
    drawAxes(c, w, h, true);
    const N = Math.max(40, Math.round(w / 3)), live = new Float32Array(N), hold = new Float32Array(N);
    const win = winMs();
    for (const p of buf) {
      const age = t - p.t; if (age < 0 || age > win) continue;
      const cx = (Math.max(SNR_MIN, Math.min(SNR_MAX, p.snr)) - SNR_MIN) / (SNR_MAX - SNR_MIN) * (N - 1);
      const amp = 0.35 + 0.65 * Math.max(0, Math.min(1, rssiFrac(p.rssi)));
      const decay = Math.exp(-age / 4000);
      for (let i = Math.max(0, Math.floor(cx - 6)); i <= Math.min(N - 1, Math.ceil(cx + 6)); i++) {
        const g = amp * Math.exp(-((i - cx) ** 2) / 4);
        if (g > hold[i]) hold[i] = g;
        live[i] = Math.max(live[i], g * decay);
      }
    }
    const base = h - 4, top = 20, Y = v => base - v * (base - top);
    // max hold over the window (dim)
    c.strokeStyle = 'rgba(160,190,255,.35)'; c.lineWidth = 1; c.beginPath();
    for (let i = 0; i < N; i++) { const x = i / (N - 1) * w; i ? c.lineTo(x, Y(hold[i])) : c.moveTo(x, Y(hold[i])); }
    c.stroke();
    // live trace with fill
    const grd = c.createLinearGradient(0, top, 0, base);
    grd.addColorStop(0, 'rgba(255,230,80,.85)'); grd.addColorStop(1, 'rgba(40,140,230,.15)');
    c.beginPath(); c.moveTo(0, base);
    for (let i = 0; i < N; i++) c.lineTo(i / (N - 1) * w, Y(live[i] + (Math.random() * 0.012)));
    c.lineTo(w, base); c.closePath(); c.fillStyle = grd; c.fill();
    c.strokeStyle = '#ffe866'; c.lineWidth = 1.4; c.beginPath();
    for (let i = 0; i < N; i++) { const x = i / (N - 1) * w, y = Y(live[i] + (Math.random() * 0.012)); i ? c.lineTo(x, y) : c.moveTo(x, y); }
    c.stroke();
    c.fillStyle = 'rgba(232,69,44,.9)'; c.font = '10px system-ui, sans-serif'; c.textBaseline = 'bottom';
    c.textAlign = 'right'; c.fillText('decode limit', xOf(-7.5, w) - 4, base - 2); c.textAlign = 'left';
    c.fillStyle = 'rgba(230,232,238,.6)'; c.textAlign = 'right'; c.fillText('SNR dB', w - 4, base); c.textAlign = 'left';
  }

  function drawFall(t, cv, small) {
    if (view === 'spec' || (view === 'rf' && small)) return specFall(t, cv, small);
    if (view === 'rf') return rfFall(cv);
    const c = cv.getContext('2d'), w = cv._w, h = cv._h, win = winMs(), noise = cv._noise;
    c.setTransform(cv._dpr, 0, 0, cv._dpr, 0, 0);
    c.imageSmoothingEnabled = false;
    // scrolling noise floor
    const off = ((t / win) * h) % noise.height;
    for (let y = -noise.height + off; y < h; y += noise.height) c.drawImage(noise, 0, y, w, noise.height);
    drawAxes(c, w, h, false);
    // time ticks on the left
    c.fillStyle = 'rgba(230,232,238,.55)'; c.font = '10px system-ui, sans-serif'; c.textBaseline = 'middle';
    const step = winMin <= 2 ? 0.5 : winMin <= 10 ? 1 : 5;
    for (let m = step; m < winMin && !small; m += step) {
      const y = m * 60000 / win * h;
      c.fillRect(0, y, 6, 1); c.fillText(`-${m}m`, 8, y);
    }
    const labY = [];
    const hits = [];
    for (let i = buf.length - 1; i >= 0; i--) {
      const p = buf[i], age = t - p.t;
      if (age < 0) continue;
      if (age > win) break;
      const x = xOf(p.snr, w), y = age / win * h;
      const hh = Math.max(5, airtimeMs(p.len) / win * h), ww = 16;
      const col = colorOf(p);
      c.save();
      c.shadowColor = col; c.shadowBlur = age < 3000 ? 18 : 8;
      c.fillStyle = col; c.globalAlpha = 0.55 + 0.45 * Math.exp(-age / win * 2);
      c.beginPath(); c.roundRect ? c.roundRect(x - ww / 2, y, ww, hh, 3) : c.rect(x - ww / 2, y, ww, hh); c.fill();
      if (p.mine) { c.shadowBlur = 0; c.strokeStyle = '#fff'; c.lineWidth = 1.5; c.stroke(); }
      c.restore();
      hits.push({ p, x, y: y + hh / 2 });
      // label, if there's room
      const name = p.via || (p.route === 'direct' ? 'direct' : null);
      if (name && !small && !labY.some(q => Math.abs(q.y - y) < 13 && Math.abs(q.x - x) < 120)) {
        labY.push({ x, y });
        c.font = '11px system-ui, sans-serif'; c.textBaseline = 'top';
        const tx = x + ww / 2 + 4 > w - 90 ? x - ww / 2 - 4 - c.measureText(name).width : x + ww / 2 + 4;
        c.fillStyle = 'rgba(0,0,0,.55)'; c.fillRect(tx - 2, y - 1, c.measureText(name).width + 4, 14);
        c.fillStyle = '#eef0f4'; c.fillText(name, tx, y);
      }
    }
    cv._hits = hits;
    if (sel) {
      const s = hits.find(q => q.p === sel);
      if (s) { c.strokeStyle = '#fff'; c.lineWidth = 2; c.beginPath(); c.arc(s.x, s.y, 14, 0, Math.PI * 2); c.stroke(); }
    }
  }

  function draw(force) {
    if (!open) return;
    const t = now();
    if (!force && t - lastDraw < 30 && !paused) return;
    lastDraw = t;
    drawSpectrum(t, sp); drawFall(t, cv);
  }

  function loop() {
    if (!open) return;
    draw();
    raf = requestAnimationFrame(loop);
  }

  function pick(ev) {
    const r = cv.getBoundingClientRect(), x = ev.clientX - r.left, y = ev.clientY - r.top;
    let best = null, bd = 28;
    for (const h of cv._hits || []) { const d = Math.hypot(h.x - x, h.y - y); if (d < bd) { bd = d; best = h; } }
    const box = el.querySelector('#wfInfo');
    if (!best) { sel = null; box.hidden = true; draw(true); return; }
    sel = best.p; const p = best.p;
    const ago = Math.round((Date.now() - p.t) / 1000);
    const agoTxt = ago < 60 ? ago + 's ago' : Math.round(ago / 60) + ' min ago';
    const q = p.snr >= 5 ? 'strong' : p.snr >= 0 ? 'good' : p.snr >= -7.5 ? 'weak but decodable' : 'below the decode limit';
    box.innerHTML = `<b>${TYPE_NAME[p.k]}${p.mine ? ' · yours' : ''}</b>
      ${p.sender ? `<div>From <b>${esc(p.sender)}</b>${p.channel ? ' on ' + esc(p.channel) : ''}</div>` : p.channel ? `<div>${esc(p.channel)}</div>` : ''}
      <div>${p.via ? 'Heard via <b>' + esc(p.via) + '</b>' : p.route === 'direct' ? 'Direct (routed) packet' : 'Last hop unknown'}${p.hops != null ? ` · ${p.hops} hop${p.hops === 1 ? '' : 's'}` : ''}</div>
      <div>SNR <b>${p.snr.toFixed(1)} dB</b> (${q}) · RSSI <b>${p.rssi != null ? p.rssi + ' dBm' : '–'}</b></div>
      ${p.preview ? `<div class="meta">“${esc(p.preview)}”</div>` : ''}
      <div class="meta">${agoTxt} · ${p.len || '?'} bytes · ~${Math.round(airtimeMs(p.len))} ms on air</div>`;
    box.hidden = false;
    draw(true);
  }

  function renderStats() {
    if (!el) return;
    const t = now(), win = winMs(), list = buf.filter(p => t - p.t <= win && p.t <= t);
    const rate = list.length / winMin;
    const lost = list.filter(p => p.snr < -5).length;
    const by = new Map();
    for (const p of list) {
      if (!p.via) continue;
      const v = by.get(p.via) || { n: 0, snr: 0 };
      v.n++; v.snr += p.snr; by.set(p.via, v);
    }
    const top = [...by.entries()].sort((a, b) => b[1].n - a[1].n).slice(0, 4);
    const nf = S.stats && S.stats.noiseFloor != null ? S.stats.noiseFloor + ' dBm' : '–';
    el.querySelector('#wfSub').textContent = radio.connected ? `${S.radioName || 'Your radio'} · last ${winMin} min` : 'Radio not connected · showing what was heard earlier';
    el.querySelector('#wfStats').innerHTML = `
      <div><b>${list.length}</b><span>packets</span></div>
      <div><b>${rate.toFixed(rate < 10 ? 1 : 0)}</b><span>per min</span></div>
      <div><b>${nf}</b><span>noise floor</span></div>
      <div><b class="${lost ? 'wfBad' : ''}">${lost}</b><span>weak &lt;−5 dB</span></div>
      ${top.length ? `<p class="wfTop">${top.map(([n, v]) => `<span><b>${esc(n)}</b> ${v.n}× · ${(v.snr / v.n).toFixed(1)} dB</span>`).join('')}</p>` : '<p class="wfTop meta">No repeaters heard in this window yet.</p>'}`;
  }

  function openView() {
    if (!el) build();
    el.hidden = false; open = true; sel = null; el.querySelector('#wfInfo').hidden = true;
    requestAnimationFrame(() => { size(); renderStats(); draw(true); cancelAnimationFrame(raf); raf = requestAnimationFrame(loop); });
    clearInterval(openView.si); openView.si = setInterval(() => open && renderStats(), 5000);
    if (view === 'rf') setTimeout(rfLoop, 300);
  }
  function close() {
    clearTimeout(rf.timer);
    open = false; cancelAnimationFrame(raf); clearInterval(openView.si);
    if (el) el.hidden = true;
  }


  // ---------- Live RF: real narrow sweeps from the MeshMap spectrum firmware ----------
  const RF_STEP = 25, RF_N = 21;
  async function rfLoop() {
    clearTimeout(rf.timer);
    if (!open || view !== 'rf') return;
    if (!radio.connected) rf.msg = 'Connect your radio to see live RF.';
    else if (!paused) {
      const { f } = chan(), start = Math.round(f * 1000) - RF_STEP * (RF_N - 1) / 2;
      let r = null; try { r = await radio.spectrum(start, RF_STEP, RF_N, 3); } catch (e) { r = null; }
      if (r && r !== 'busy') {
        rf.supported = true; rf.msg = ''; rf.n++; rf.last = r;
        if (!rf.hold || rf.hold.length !== r.levels.length) rf.hold = Array.from(r.levels);
        else for (let i = 0; i < r.levels.length; i++) rf.hold[i] = Math.max(rf.hold[i] - 0.3, r.levels[i]);
        rfRow(r);
      } else if (!r) {
        rf.supported = false;
        rf.msg = 'Live RF needs the Meshscout spectrum firmware on your radio (GitHub releases, "spectrum-fw"). Switching back to the spectrum view.';
        draw(true); setTimeout(() => { if (view === 'rf') setView('spec'); }, 3500); return;
      }
    }
    draw(true);
    rf.timer = setTimeout(rfLoop, 300);
  }
  const rfX = (khz, w) => { const r = rf.last; if (!r) return w / 2; return (khz - r.startKhz) / (r.stepKhz * (r.levels.length - 1)) * w; };
  function rfImg() {
    if (!cv._w) return null;
    if (!rf.img || rf.img.width !== cv.width || rf.img.height !== cv.height) {
      rf.img = document.createElement('canvas'); rf.img.width = cv.width; rf.img.height = cv.height;
      const g = rf.img.getContext('2d'); g.fillStyle = '#0a0f24'; g.fillRect(0, 0, cv.width, cv.height);
    }
    return rf.img;
  }
  function rfRow(r) {
    const img = rfImg(); if (!img) return;
    const g = img.getContext('2d'), w = img.width, h = img.height, rowH = Math.max(3, Math.round(4 * (cv._dpr || 1)));
    g.drawImage(img, 0, 0, w, h - rowH, 0, rowH, w, h - rowH);
    const n = r.levels.length, nf = Math.min(...r.levels);
    // smooth between sweep points so blips look like a real analyzer, not blocks
    for (let x = 0; x < w; x++) {
      const fi = x / (w - 1) * (n - 1), i = Math.floor(fi), k = fi - i;
      const v = r.levels[i] * (1 - k) + (r.levels[Math.min(n - 1, i + 1)]) * k;
      g.fillStyle = heat((v - (nf - 3)) / 45);
      g.fillRect(x, 0, 1, rowH);
    }
  }
  function rfTag(p) {
    const img = rf.img; if (!img || !rf.last || !p) return;
    const g = img.getContext('2d'), d = cv._dpr || 1, x = rfX(chan().f * 1000, img.width);
    const name = (p.via || TYPE_NAME[p.k]) + (p.rssi != null ? ` ${p.rssi}` : '');
    g.font = `${11 * d}px system-ui, sans-serif`; g.textBaseline = 'top';
    const tw = g.measureText(name).width;
    g.fillStyle = 'rgba(0,0,0,.6)'; g.fillRect(x + 26 * d, 0, tw + 6 * d, 14 * d);
    g.fillStyle = '#eef0f4'; g.fillText(name, x + 29 * d, 1 * d);
    g.fillStyle = heat(rssiFrac(p.rssi)); g.fillRect(x + 20 * d, 3 * d, 4 * d, 8 * d);
  }
  function rfTop(sp) {
    const c = sp.getContext('2d'), w = sp._w, h = sp._h;
    c.setTransform(sp._dpr, 0, 0, sp._dpr, 0, 0);
    c.fillStyle = '#0a0f24'; c.fillRect(0, 0, w, h);
    const Y = v => 4 + (1 - (Math.max(D_MIN, Math.min(D_MAX, v)) - D_MIN) / (D_MAX - D_MIN)) * (h - 8);
    c.strokeStyle = 'rgba(150,170,255,.13)'; c.font = '10px system-ui, sans-serif'; c.textBaseline = 'middle';
    for (let d = -120; d <= -40; d += 20) { c.beginPath(); c.moveTo(0, Y(d)); c.lineTo(w, Y(d)); c.stroke(); c.fillStyle = 'rgba(230,232,238,.55)'; c.textAlign = 'right'; c.fillText(d, w - 3, Y(d)); }
    for (let i = 1; i < 10; i++) { const x = i / 10 * w; c.beginPath(); c.moveTo(x, 0); c.lineTo(x, h); c.stroke(); }
    c.textAlign = 'left';
    const r = rf.last;
    if (r) {
      const n = r.levels.length, pts = [];
      for (let x = 0; x <= w; x += 2) { const fi = x / w * (n - 1), i = Math.floor(fi), k = fi - i; pts.push([x, Y(r.levels[i] * (1 - k) + r.levels[Math.min(n - 1, i + 1)] * k)]); }
      c.strokeStyle = 'rgba(160,190,255,.35)'; c.beginPath();
      rf.hold.forEach((v, i) => { const x = i / (n - 1) * w; i ? c.lineTo(x, Y(v)) : c.moveTo(x, Y(v)); }); c.stroke();
      const grd = c.createLinearGradient(0, 0, 0, h); grd.addColorStop(0, 'rgba(255,230,80,.8)'); grd.addColorStop(1, 'rgba(40,140,230,.12)');
      c.beginPath(); c.moveTo(0, h); pts.forEach(([x, y]) => c.lineTo(x, y)); c.lineTo(w, h); c.closePath(); c.fillStyle = grd; c.fill();
      c.strokeStyle = '#ffe866'; c.lineWidth = 1.3; c.beginPath(); pts.forEach(([x, y], i) => i ? c.lineTo(x, y) : c.moveTo(x, y)); c.stroke(); c.lineWidth = 1;
      let pk = -999, pi = 0; r.levels.forEach((v, i) => { if (v > pk) { pk = v; pi = i; } });
      c.fillStyle = '#ffe866'; c.font = '11px ui-monospace, monospace'; c.textBaseline = 'top';
      c.fillText(`PK ${((r.startKhz + pi * r.stepKhz) / 1000).toFixed(3)} MHz ${pk} dBm`, 6, 3);
    }
    c.strokeStyle = 'rgba(247,228,99,.7)'; c.setLineDash([4, 3]); const cx = rfX(chan().f * 1000, w); c.beginPath(); c.moveTo(cx, 0); c.lineTo(cx, h); c.stroke(); c.setLineDash([]);
    c.fillStyle = 'rgba(230,232,238,.6)'; c.font = '10px system-ui, sans-serif'; c.textBaseline = 'bottom'; c.fillText(`LIVE · SPAN ${RF_STEP * (RF_N - 1)} kHz · ${rf.n} sweeps`, 6, h - 2);
  }
  function rfFall(cv) {
    const c = cv.getContext('2d');
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.fillStyle = '#0a0f24'; c.fillRect(0, 0, cv.width, cv.height);
    if (rf.img) c.drawImage(rf.img, 0, 0);
    c.setTransform(cv._dpr, 0, 0, cv._dpr, 0, 0);
    c.strokeStyle = 'rgba(247,228,99,.45)'; c.setLineDash([4, 4]); const cx = rfX(chan().f * 1000, cv._w); c.beginPath(); c.moveTo(cx, 0); c.lineTo(cx, cv._h); c.stroke(); c.setLineDash([]);
    cv._hits = [];
    if (rf.msg) {
      c.fillStyle = 'rgba(18,24,51,.94)'; c.fillRect(12, cv._h / 2 - 50, cv._w - 24, 100);
      c.fillStyle = '#eef0f4'; c.font = '13px system-ui, sans-serif'; c.textBaseline = 'top';
      let line = '', y = cv._h / 2 - 40;
      for (const word of rf.msg.split(' ')) { const t = line ? line + ' ' + word : word; if (c.measureText(t).width > cv._w - 44 && line) { c.fillText(line, 22, y); y += 17; line = word; } else line = t; }
      c.fillText(line, 22, y);
    }
  }

  // ---------- small always-on version for the home screen ----------
  function mountMini(wrap, visible) {
    const T = { cv: wrap.querySelector('canvas.wfmFall'), sp: wrap.querySelector('canvas.wfmSpec') };
    mini = { T, visible, w: 0 };
    wrap.addEventListener('click', () => openView());
    setInterval(() => {
      if (open || !visible() || document.hidden) return;
      const r = T.cv.getBoundingClientRect();
      if (!r.width) return;
      if (r.width !== mini.w || !T.cv._noise) { size(T); mini.w = r.width; }
      const t = Date.now();
      drawSpectrum(t, T.sp); drawFall(t, T.cv, true);
      const meta = wrap.querySelector('.wfmMeta');
      if (meta) {
        const n = buf.filter(p => t - p.t <= winMs()).length;
        meta.textContent = radio.connected ? `${n} pkts · ${winMin} min` : 'radio not connected';
      }
    }, 200);
  }
  return { open: openView, close, isOpen: () => open, buf, mountMini };
}
