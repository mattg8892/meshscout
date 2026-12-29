// Talks to a MeshCore companion radio (T114, V4, ...) over Bluetooth LE.
// meshcore.js handles the companion protocol; the Capacitor BLE plugin is
// the transport. On top of that this adds:
//  - a command lock so pings, sends and syncs never trip over each other
//  - coverage pings on a private "MeshMap" channel
//  - message sync and sending (channels + DMs) with ACK tracking
//  - decrypting every overheard copy of a channel message, so each message
//    carries every route it arrived by (repeaters, SNR, RSSI, time)

import { BleClient } from '@capacitor-community/bluetooth-le';
import aesjs from 'aes-js';
import Connection from '@liamcottle/meshcore.js/src/connection/connection.js';
import SerialConnection from '@liamcottle/meshcore.js/src/connection/serial_connection.js';
import { registerPlugin } from '@capacitor/core';
const NativeTcp = registerPlugin('MeshMapNative');
import Constants from '@liamcottle/meshcore.js/src/constants.js';
import Packet from '@liamcottle/meshcore.js/src/packet.js';
import Advert from '@liamcottle/meshcore.js/src/advert.js';

const SVC = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const RX_CHR = '6e400002-b5a3-f393-e0a9-e50e24dcca9e'; // we write here
const TX_CHR = '6e400003-b5a3-f393-e0a9-e50e24dcca9e'; // radio notifies here

export const CHANNEL_NAME = 'MeshMap';
export const MC_SVC = SVC;
export const hex = b => Array.from(b || [], x => x.toString(16).padStart(2, '0')).join('').toUpperCase();
const unhex = h => Uint8Array.from((h.match(/../g) || []).map(x => parseInt(x, 16)));
const utf8 = new TextDecoder();

class CapBleConnection extends Connection {
  constructor(deviceId) {
    super();
    this.deviceId = deviceId;
    this.queue = Promise.resolve();
  }
  async start(preconnected) {
    if (!preconnected) await BleClient.connect(this.deviceId, () => this.onDisconnected(), { timeout: 20000 });
    await BleClient.startNotifications(this.deviceId, SVC, TX_CHR, dv => {
      this.onFrameReceived(new Uint8Array(dv.buffer, dv.byteOffset, dv.byteLength).slice());
    });
    await this.onConnected();
  }
  // One GATT write at a time: overlapping writes fail on Android.
  sendToRadioFrame(frame) {
    this.emit('tx', frame);
    const bytes = frame instanceof Uint8Array ? frame : new Uint8Array(frame);
    this.queue = this.queue
      .then(() => BleClient.write(this.deviceId, SVC, RX_CHR, new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)))
      .catch(e => console.warn('ble write failed', e));
    return this.queue;
  }
  async close() {
    try { await BleClient.disconnect(this.deviceId); } catch (e) { /* ignore */ }
  }
}

// A WiFi companion radio over TCP (same framing as USB serial). Reached
// through the native plugin so it works from anywhere the phone can route to
// it, e.g. over Tailscale.
const b64 = u8 => { let s = ''; for (const b of u8) s += String.fromCharCode(b); return btoa(s); };
const unb64 = t => Uint8Array.from(atob(t), c => c.charCodeAt(0));
class CapTcpConnection extends SerialConnection {
  constructor(host, port) { super(); this.host = host; this.port = port; this.subs = []; }
  async start() {
    this.subs.push(await NativeTcp.addListener('tcpData', d => this.onDataReceived(unb64(d.data))));
    this.subs.push(await NativeTcp.addListener('tcpClosed', () => this.onDisconnected()));
    try { await NativeTcp.tcpOpen({ host: this.host, port: this.port }); }
    catch (e) { this.unsub(); throw new Error(`Couldn't reach ${this.host}:${this.port}. ${(e && e.message) || ''}`.trim()); }
    await this.onConnected();
  }
  unsub() { for (const s of this.subs) try { s.remove(); } catch (e) { } this.subs = []; }
  async write(bytes) { await NativeTcp.tcpWrite({ data: b64(bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes)) }); }
  async close() { this.unsub(); try { await NativeTcp.tcpClose(); } catch (e) { } }
}

// A contact's known route out (repeater hashes). null = no path yet (flood).
function outPath(len, bytes) {
  if (len == null || len === -1) return null;
  len &= 0xFF;
  if (len === 0xFF) return null;
  const n = len & 63, size = (len >> 6) + 1, out = [];
  for (let i = 0; i < n; i++) out.push(hex(bytes.slice(i * size, i * size + size)));
  return out;
}

const withTimeout = (p, ms, what) => Promise.race([
  p, new Promise((_, rej) => setTimeout(() => rej(new Error(what + ' timed out')), ms)),
]);
const sha256 = async bytes => new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));

// ---------- channel crypto (AES-128-ECB + 2-byte HMAC-SHA256, as MeshCore) ----------
async function hmacKey(secret16) {
  const k = new Uint8Array(32); k.set(secret16.slice(0, 16));
  return crypto.subtle.importKey('raw', k, { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
}
export async function decryptGroupText(payload, channel) {
  if (payload.length < 3 + 16 || payload[0] !== channel.hash) return null;
  const mac = payload.slice(1, 3), ct = payload.slice(3);
  if (ct.length % 16) return null;
  const sig = new Uint8Array(await crypto.subtle.sign('HMAC', channel.hmac, ct));
  if (sig[0] !== mac[0] || sig[1] !== mac[1]) return null;
  const pt = new aesjs.ModeOfOperation.ecb(channel.secret.slice(0, 16)).decrypt(ct);
  const ts = (pt[0] | pt[1] << 8 | pt[2] << 16 | pt[3] << 24) >>> 0;
  let end = pt.indexOf(0, 5); if (end < 0) end = pt.length;
  const text = utf8.decode(pt.slice(5, end));
  const i = text.indexOf(': ');
  return { ts, full: text, sender: i > 0 && i < 40 ? text.slice(0, i) : null, body: i > 0 && i < 40 ? text.slice(i + 2) : text };
}

export class Radio extends EventTarget {
  constructor() {
    super();
    this.conn = null;
    this.self = null;
    this.selfKeyHex = null;
    this.channels = [];      // [{idx,name,secret,hash,hmac}]
    this.contacts = new Map(); // pubHex -> {id,name,type,lat,lon,lastAdvert}
    this.mapChannel = null;
    this.pending = null;     // active coverage ping
    this.sends = [];         // recent outgoing channel messages awaiting repeats
    this.acks = new Map();   // ackCrc -> callback
    this.recentDm = [];      // recent DM packets addressed to us
    this.battery = null;
    this.deviceId = null;
    this.windowMs = 8000;
    this.lockP = Promise.resolve();
    this.syncing = false;
    this.discovery = true;
  }

  get connected() { return !!this.conn; }
  emitEv(type, detail) { this.dispatchEvent(new CustomEvent(type, { detail })); }
  onLinkLost() { if (this.conn) this.conn.onDisconnected(); }
  get kind() { return 'meshcore'; }

  // Run radio commands one at a time.
  locked(fn) {
    const run = this.lockP.then(() => this.conn ? fn() : Promise.reject(new Error('Radio not connected')));
    this.lockP = run.catch(() => {});
    return run;
  }

  async connect(savedSecretHex, preferredDeviceId, preconnected = false) {
    await BleClient.initialize({ androidNeverForLocation: false });
    let deviceId = preferredDeviceId;
    if (!deviceId) {
      const dev = await BleClient.requestDevice({ services: [SVC], optionalServices: [SVC] });
      deviceId = dev.deviceId;
    }
    return this.attach(new CapBleConnection(deviceId), deviceId, savedSecretHex, preconnected);
  }

  async connectNet(host, port, savedSecretHex) {
    return this.attach(new CapTcpConnection(host, port || 5000), `tcp:${host}:${port || 5000}`, savedSecretHex, false);
  }

  async attach(conn, deviceId, savedSecretHex, preconnected) {
    this.sendRegion = '';
    conn.on('disconnected', () => {
      if (this.conn === conn) { this.conn = null; this.checkPing(true); this.emitEv('disconnected'); }
    });
    conn.on(Constants.PushCodes.LogRxData, d => this.onRxLog(d));
    conn.on(Constants.PushCodes.NewAdvert, a => {
      // auto-add is OFF on the radio: someone advertised but wasn't saved
      this.rememberAdvert(a);
      const id = hex(a.publicKey);
      if (!this.contacts.has(id) && a.type !== Constants.AdvType.Repeater) this.emitEv('newContact', { id, name: a.advName || id.slice(0, 6), type: a.type, added: false, direct: a.outPathLen === 0 });
      this.onContact(a);
    });
    conn.on(Constants.PushCodes.Advert, a => {
      // auto-add is ON: a brand-new key here means the radio just saved a new contact
      try { this.rememberAdvert(a); } catch (e) { }
      const id = a && a.publicKey ? hex(a.publicKey) : null;
      if (id && this.contactsLoaded && !this.contacts.has(id)) (this.newIds = this.newIds || new Set()).add(id);
    });
    conn.on(Constants.PushCodes.Advert, () => this.scheduleContacts());
    conn.on(Constants.PushCodes.MsgWaiting, () => this.syncMessages());
    conn.on(Constants.PushCodes.ControlData, d => this.onControlData(d));
    conn.on(Constants.PushCodes.SendConfirmed, d => {
      const cb = this.acks.get(d.ackCode);
      if (cb) { this.acks.delete(d.ackCode); cb(d.roundTrip); }
    });
    await conn.start(preconnected);
    this.conn = conn;
    this.deviceId = deviceId;

    this.self = await this.locked(() => withTimeout(conn.getSelfInfo(8000), 10000, 'Reading radio info'));
    this.selfKeyHex = hex(this.self.publicKey);
    this.syncClock().catch(() => {}); // radio clocks drift; keep it on phone time
    const secretHex = await this.loadChannels(savedSecretHex);
    await this.loadContacts().catch(() => {});
    this.refreshStats();
    this.emitEv('connected', { name: this.self.name, deviceId });
    this.syncMessages();
    return { name: this.self.name, secretHex, deviceId };
  }

  async disconnect() {
    const c = this.conn;
    this.conn = null; this.checkPing(true);
    if (c) await c.close();
    this.emitEv('disconnected');
  }

  // Read all channels; create the private MeshMap channel in a free slot if needed.
  async loadChannels(savedSecretHex) {
    const chans = await this.locked(() => withTimeout(this.conn.getChannels(), 15000, 'Reading channels'));
    let map = chans.find(c => c.name === CHANNEL_NAME);
    if (!map) {
      const free = chans.find(c => !c.name && c.secret.every(b => b === 0));
      if (!free) throw new Error('No free channel slot on the radio. Delete one channel in the MeshCore app, then reconnect.');
      const secret = savedSecretHex ? unhex(savedSecretHex) : crypto.getRandomValues(new Uint8Array(16));
      await this.locked(() => withTimeout(this.conn.setChannel(free.channelIdx, CHANNEL_NAME, secret), 8000, 'Creating channel'));
      free.name = CHANNEL_NAME; free.secret = secret;
      map = free;
    }
    this.slots = chans;
    this.channels = [];
    for (const c of chans) {
      if (!c.name && c.secret.every(b => b === 0)) continue;
      const secret = c.secret.slice(0, 16);
      this.channels.push({ idx: c.channelIdx, name: c.name || `Channel ${c.channelIdx}`, secret, hash: (await sha256(secret))[0], hmac: await hmacKey(secret) });
    }
    this.mapChannel = this.channels.find(c => c.name === CHANNEL_NAME);
    this.emitEv('channels', this.channels.filter(c => c !== this.mapChannel).map(c => ({ idx: c.idx, name: c.name })));
    return hex(map.secret.slice(0, 16));
  }

  async loadContacts() {
    const list = await this.locked(() => withTimeout(this.conn.getContacts(), 20000, 'Reading contacts'));
    this.contacts.clear();
    for (const c of list) {
      const id = hex(c.publicKey);
      this.contacts.set(id, {
        id, name: c.advName || id.slice(0, 6), type: c.type,
        lat: c.advLat ? c.advLat / 1e6 : null, lon: c.advLon ? c.advLon / 1e6 : null,
        lastAdvert: c.lastAdvert ? c.lastAdvert * 1000 : null, pubKey: c.publicKey,
        path: outPath(c.outPathLen, c.outPath), raw: c,
      });
    }
    this.contactsLoaded = true;
    for (const id of this.newIds || []) {
      const c = this.contacts.get(id);
      if (c && c.type !== Constants.AdvType.Repeater) this.emitEv('newContact', { id, name: c.name, type: c.type, added: true, direct: Array.isArray(c.path) && c.path.length === 0 });
    }
    this.newIds = new Set();
    this.emitEv('contacts', [...this.contacts.values()]);
  }
  scheduleContacts() {
    clearTimeout(this.contactsT);
    this.contactsT = setTimeout(() => this.loadContacts().catch(() => {}), 3000);
  }

  async refreshStats() {
    if (!this.conn) return;
    try {
      const r = await this.locked(() => withTimeout(this.conn.getBatteryVoltage(), 5000, 'Battery'));
      this.battery = r.batteryMilliVolts;
    } catch (e) { /* older firmware */ }
    try {
      const s = await this.locked(() => withTimeout(this.conn.getStatsRadio(), 5000, 'Stats'));
      this.emitEv('stats', { ...s.data, battery: this.battery });
    } catch (e) { this.emitEv('stats', { battery: this.battery }); }
  }

  // Every advert the radio passes us, kept even if it isn't saved as a contact,
  // so a name seen in a channel can be matched to a key and added.
  rememberAdvert(c) {
    if (!c || !c.publicKey || c.publicKey.length !== 32) return;
    const id = hex(c.publicKey);
    if (!this.heardAdverts) this.heardAdverts = new Map();
    const prev = this.heardAdverts.get(id) || {};
    this.heardAdverts.set(id, { id, name: c.advName || prev.name || '', type: c.type ?? prev.type, t: Date.now() });
  }
  onContact(c) {
    const id = hex(c.publicKey);
    const v = { id, name: c.advName || id.slice(0, 6), type: c.type, lat: c.advLat ? c.advLat / 1e6 : null, lon: c.advLon ? c.advLon / 1e6 : null, lastAdvert: Date.now(), pubKey: c.publicKey };
    this.contacts.set(id, v);
    if (c.type === Constants.AdvType.Repeater) this.emitEv('repeater', { id, name: v.name, lat: v.lat, lon: v.lon, seen: Date.now(), source: 'advert' });
    this.emitEv('contacts', [...this.contacts.values()]);
  }

  repeaterContacts() {
    return [...this.contacts.values()].filter(c => c.type === Constants.AdvType.Repeater).map(c => ({
      id: c.id, name: c.name, lat: c.lat, lon: c.lon, seen: c.lastAdvert || Date.now(), source: 'contacts',
    }));
  }
  chatContacts() {
    return [...this.contacts.values()].filter(c => c.type === Constants.AdvType.Chat || c.type === Constants.AdvType.Room);
  }

  // ---------- coverage ping ----------
  // Event-driven on purpose: Android throttles timers when the app is in
  // the background, so the listen window is closed by checkPing(), which the
  // app calls on every GPS fix and every packet (both keep arriving in the
  // background), not by a setTimeout.
  // Direct ping to ONE repeater (MeshCore trace): goes only to that repeater and
  // back, no flood. Returns how well it heard us (up) and we heard it (down).
  async traceRepeater(id) {
    if (!this.conn) throw new Error('Radio not connected');
    const b = parseInt(String(id).slice(0, 2), 16);
    if (!(b >= 0)) throw new Error('Bad repeater ID');
    const t0 = Date.now();
    const r = await this.locked(() => withTimeout(this.conn.tracePath([b], 4000), 25000, 'Repeater ping'));
    const s8 = v => (v > 127 ? v - 256 : v) / 4;
    const up = r.pathSnrs && r.pathSnrs.length ? s8(r.pathSnrs[0]) : null;
    return { up, down: r.lastSnr, ms: Date.now() - t0 };
  }

  // ---------- repeater admin (remote, over the mesh) ----------
  repContact(id) {
    const c = this.contacts.get(id) || [...this.contacts.values()].find(x => x.id.startsWith(String(id).slice(0, 12)));
    if (!c || !c.pubKey) throw new Error('not-contact');
    return c;
  }
  async repLogin(id, password, onRetry) {
    const c = this.repContact(id);
    const once = () => this.locked(() => withTimeout(this.conn.login(c.pubKey, password || '', 4000), 40000, 'Login'));
    const ok = r => ({ admin: !!(r && (r.reserved & 1)), raw: r && r.reserved });
    try { return ok(await once()); }
    catch (e) {
      // A saved direct route goes stale when you move (e.g. "zero hops" from
      // right beside it). Forget it and try once more through the mesh.
      if (Array.isArray(c.path)) {
        try {
          if (onRetry) onRetry();
          await this.resetPath(c.id); c.path = null;
          return ok(await once());
        } catch (e2) { /* fall through */ }
      }
      throw new Error('No answer: wrong password, or it did not hear you');
    }
  }
  async repStatus(id) {
    const c = this.repContact(id);
    try { return await this.locked(() => withTimeout(this.conn.getStatus(c.pubKey, 4000), 40000, 'Status')); }
    catch (e) { throw new Error('No answer'); }
  }
  async repNeighbours(id) {
    const c = this.repContact(id);
    try { return await this.locked(() => withTimeout(this.conn.getNeighbours(c.pubKey, 30, 0, 2, 6), 40000, 'Neighbors')); }
    catch (e) { throw new Error('No answer (older firmware may not support this)'); }
  }
  // Send one CLI command and wait for its reply. One at a time, since replies
  // carry no request id.
  repCli(id, cmd, ms = 30000) {
    const c = this.repContact(id), prefix = c.id.slice(0, 12);
    const run = (this.cliP || Promise.resolve()).then(() => new Promise((resolve, reject) => {
      this.cliWaiting = (this.cliWaiting || 0) + 1;
      // Pull messages off the radio while we wait, in case the "message
      // waiting" signal was missed or messages are being left on the radio.
      const poll = setInterval(() => this.syncMessages(true), 3000);
      // Called directly from onContactMessage: this engine's events go to
      // the app's hub, not to this object, so listening here never fires.
      this.cliHandlers = this.cliHandlers || new Set();
      const done = () => { clearTimeout(t); clearInterval(poll); this.cliWaiting--; this.cliHandlers.delete(on); };
      const on = (from, text) => {
        if (from !== prefix) return;
        done(); resolve(String(text || '').replace(/^\s*>\s?/, '').trim());
      };
      const t = setTimeout(() => { done(); reject(new Error('No reply')); }, ms);
      this.cliHandlers.add(on);
      this.locked(() => withTimeout(this.conn.sendTextMessage(c.pubKey, cmd, Constants.TxtTypes.CliData), 8000, 'Send'))
        .then(r => { this.emitEv('cliDiag', `radio sent it (${r && r.result === 1 ? 'flood' : 'direct'}, ~${r && r.estTimeout ? Math.round(r.estTimeout / 1000) : '?'}s)`); setTimeout(() => this.syncMessages(true), 1500); })
        .catch(e => { done(); reject(new Error('Your radio refused to send it' + (e && e.message ? ': ' + e.message : ''))); });
    }));
    this.cliP = run.catch(() => {});
    return run;
  }

  async ping(pos, label = 'map') {
    if (!this.conn || !this.mapChannel) throw new Error('Radio not connected');
    if (this.pending) return null;
    const text = `${label} ${pos.lat.toFixed(4)},${pos.lon.toFixed(4)}`;
    let done;
    const result = new Promise(r => { done = r; });
    const p = { t: Date.now(), lat: pos.lat, lon: pos.lon, acc: pos.acc, text, repeats: new Map(), disc: new Map(), tag: null, sentAt: null, done };
    this.pending = p;
    try {
      await this.locked(() => withTimeout(this.conn.sendChannelTextMessage(this.mapChannel.idx, text), 6000, 'Sending ping'));
      p.sentAt = Date.now();
    } catch (e) { this.pending = null; throw e; }
    if (this.discovery) this.sendDiscover(p).catch(() => {});
    // foreground fallback; in the background checkPing() does the work
    const tick = setInterval(() => { if (this.checkPing()) clearInterval(tick); }, 500);
    return result;
  }

  // Zero-hop "who's there?" control packet. Repeaters that hear it answer
  // right away with their full public key and how well they heard us.
  // Layout (docs.meshcore.io/payloads): flags 0x80 (DISCOVER_REQ, full keys),
  // type filter (bit per ADV_TYPE; 1<<2 = repeater), 4-byte tag, 4-byte since.
  async sendDiscover(p) {
    const tag = crypto.getRandomValues(new Uint8Array(4));
    p.tag = hex(tag);
    const frame = new Uint8Array([55, 0x80, 1 << 2, ...tag, 0, 0, 0, 0]);
    await this.locked(() => this.conn.sendToRadioFrame(frame));
  }

  onControlData(d) {
    const pl = d.payload;
    if (!pl || pl.length < 6 || (pl[0] >> 4) !== 0x9) return;
    const tag = hex(pl.slice(2, 6));
    const key = hex(pl.slice(6));
    if (key.length < 16) return;
    const snrThem = (pl[1] << 24 >> 24) / 4;
    const r = { id: key, type: pl[0] & 0x0F, snrThem, snrUs: d.lastSnr, rssi: d.lastRssi, t: Date.now() };
    const p = this.pending;
    if (p && p.tag === tag) p.disc.set(key, r);
    this.emitEv('discovered', r);
  }

  checkPing(force = false) {
    const p = this.pending;
    if (!p || !p.sentAt) return !p;
    if (!force && Date.now() - p.sentAt < this.windowMs) return false;
    this.pending = null;
    const heard = [...p.repeats.values()].sort((a, b) => b.snr - a.snr);
    const disc = [...p.disc.values()].sort((a, b) => b.snrUs - a.snrUs);
    p.done({ t: p.t, lat: p.lat, lon: p.lon, acc: p.acc, heard, disc });
    return true;
  }


  // ---------- radio settings ----------
  async refreshSelf() {
    this.self = await this.locked(() => withTimeout(this.conn.getSelfInfo(8000), 10000, 'Reading radio info'));
    this.emitEv('self', this.self);
    return this.self;
  }
  setName(name) { return this.locked(() => withTimeout(this.conn.setAdvertName(name), 6000, 'Set name')).then(() => this.refreshSelf()); }
  setTxPower(dbm) { return this.locked(() => withTimeout(this.conn.setTxPower(dbm), 6000, 'Set power')).then(() => this.refreshSelf()); }
  setLocation(lat, lon) {
    return this.locked(() => withTimeout(this.conn.setAdvertLatLong(Math.round(lat * 1e6), Math.round(lon * 1e6)), 6000, 'Set location')).then(() => this.refreshSelf());
  }
  setRadio(freqMHz, bwKHz, sf, cr) {
    return this.locked(() => withTimeout(this.conn.setRadioParams(Math.round(freqMHz * 1000), Math.round(bwKHz * 1000), sf, cr), 6000, 'Set radio')).then(() => this.refreshSelf());
  }
  // Answer "where are you?" requests from contacts (MeshCore telemetry: base + location, allow all / deny)
  locShareOn() { const r = this.self && this.self.reserved; return !!(r && r.length >= 3 && ((r[2] >> 2) & 3) === 2 && (r[2] & 3) === 2); }
  setLocShare(on) {
    const r = this.self && this.self.reserved, cur = r && r.length >= 3 ? r[2] : 0;
    const bits = (cur & 0x30) | (on ? (2 << 2) | 2 : 0);              // keep the environment-sensor setting as it was
    const manual = this.self && this.self.manualAddContacts ? 1 : 0;
    return this.locked(() => withTimeout(new Promise((res, rej) => {
      const ok = () => { this.conn.off(Constants.ResponseCodes.Ok, ok); this.conn.off(Constants.ResponseCodes.Err, err); res(); };
      const err = () => { this.conn.off(Constants.ResponseCodes.Ok, ok); this.conn.off(Constants.ResponseCodes.Err, err); rej(new Error('The radio refused')); };
      this.conn.on(Constants.ResponseCodes.Ok, ok); this.conn.on(Constants.ResponseCodes.Err, err);
      this.conn.sendToRadioFrame(new Uint8Array([38, manual, bits])).catch(rej);   // CMD_SET_OTHER_PARAMS
    }), 6000, 'Set location sharing')).then(() => this.refreshSelf());
  }
  setAutoAdd(on) { return this.locked(() => withTimeout(this.conn.setOtherParams(on ? 0 : 1), 6000, 'Set contacts mode')).then(() => this.refreshSelf()); }
  syncClock() { return this.locked(() => withTimeout(this.conn.syncDeviceTime(), 6000, 'Sync clock')); }
  advert(flood) { return this.locked(() => withTimeout(flood ? this.conn.sendFloodAdvert() : this.conn.sendZeroHopAdvert(), 6000, 'Advert')); }
  reboot() { return this.locked(() => withTimeout(this.conn.reboot(), 6000, 'Reboot')); }

  // Custom vars (newer firmware): e.g. "gps:1". Raw frames because the
  // library doesn't wrap these commands. Resolves null if unsupported.
  getCustomVars() {
    return this.locked(() => new Promise(resolve => {
      const onRx = f => {
        if (f[0] === 21) { this.conn.off('rx', onRx); clearTimeout(t); resolve(Object.fromEntries(utf8.decode(f.slice(1)).split(',').filter(Boolean).map(kv => kv.split(':')))); }
        else if (f[0] === 1) { this.conn.off('rx', onRx); clearTimeout(t); resolve(null); }
      };
      const t = setTimeout(() => { this.conn && this.conn.off('rx', onRx); resolve(null); }, 3000);
      this.conn.on('rx', onRx);
      this.conn.sendToRadioFrame(new Uint8Array([40]));
    }));
  }
  setCustomVar(key, value) {
    return this.locked(() => new Promise((resolve, reject) => {
      const onRx = f => {
        if (f[0] === 0) { done(); resolve(); } else if (f[0] === 1) { done(); reject(new Error('Radio refused the change')); }
      };
      const done = () => { this.conn.off('rx', onRx); clearTimeout(t); };
      const t = setTimeout(() => { done(); reject(new Error('No reply from radio')); }, 4000);
      this.conn.on('rx', onRx);
      const body = new TextEncoder().encode(`${key}:${value}`);
      const frame = new Uint8Array(body.length + 1); frame[0] = 41; frame.set(body, 1);
      this.conn.sendToRadioFrame(frame);
    }));
  }


  // MeshMap spectrum firmware: receive-only band sweep (firmware/spectrum_patch.py).
  // Resolves {startKhz, stepKhz, levels} | 'busy' | null (firmware doesn't support it).
  spectrum(startKhz = 902000, stepKhz = 200, n = 131, dwell = 5) {
    if (!this.conn) return Promise.resolve(null);
    return this.locked(() => new Promise(resolve => {
      const done = v => { this.conn && this.conn.off('rx', onRx); clearTimeout(t); resolve(v); };
      const onRx = f0 => {
        const f = f0 instanceof Uint8Array ? f0 : Uint8Array.from(f0);
        if (f[0] === 0x70 && f.length >= 8) {
          const dv = new DataView(f.buffer, f.byteOffset, f.byteLength);
          const cnt = f[7];
          done({ startKhz: dv.getUint32(1, true), stepKhz: dv.getUint16(5, true), levels: Int8Array.from(f.slice(8, 8 + cnt), b => (b << 24) >> 24), t: Date.now() });
        } else if (f[0] === 1) done(f[1] === 4 ? 'busy' : null);
      };
      const t = setTimeout(() => done(null), 3000);
      this.conn.on('rx', onRx);
      const fr = new Uint8Array(9), dv = new DataView(fr.buffer);
      fr[0] = 0x70; dv.setUint32(1, startKhz, true); dv.setUint16(5, stepKhz, true); fr[7] = n; fr[8] = dwell;
      this.conn.sendToRadioFrame(fr);
    }));
  }

  // MeshMap screen firmware (V4 TFT): pings made on the radio's own touch screen.
  // Command 0x72 + start index; replies hold up to 8 pings each. Resolves [] if the
  // radio has none, null if its firmware doesn't support it.
  async screenPings() {
    if (!this.conn) return null;
    const out = [];
    for (let start = 0; start < 2000;) {
      const f = await this.locked(() => new Promise(resolve => {
        const done = v => { this.conn && this.conn.off('rx', onRx); clearTimeout(t); resolve(v); };
        const onRx = f0 => {
          const f = f0 instanceof Uint8Array ? f0 : Uint8Array.from(f0);
          if (f[0] === 0x72 && f.length >= 6) done(f);
          else if (f[0] === 1) done(null);
        };
        const t = setTimeout(() => done(null), 3000);
        this.conn.on('rx', onRx);
        this.conn.sendToRadioFrame(new Uint8Array([0x72, start & 0xff, start >> 8]));
      }));
      if (!f) return start ? out : null;
      const dv = new DataView(f.buffer, f.byteOffset, f.byteLength);
      const total = dv.getUint16(1, true), n = f[5];
      for (let k = 0; k < n; k++) {
        const o = 6 + k * 19;
        if (o + 19 > f.length) break;
        const kl = Math.min(4, f[o + 14]);
        out.push({
          ts: dv.getUint32(o, true), lat: dv.getInt32(o + 4, true) / 1e6, lon: dv.getInt32(o + 8, true) / 1e6,
          heard: f[o + 12], snr: ((f[o + 13] << 24) >> 24) / 4, key: hex(f.slice(o + 15, o + 15 + kl)),
        });
      }
      start += n;
      if (!n || start >= total) break;
    }
    return out;
  }

  // MeshMap dual-boot firmware: reboot into the Meshtastic side. Resolves true if
  // the radio accepted, false if its firmware isn't the dual-boot build.
  switchFirmware() {
    if (!this.conn) return Promise.resolve(false);
    return this.locked(() => new Promise(resolve => {
      const done = v => { this.conn && this.conn.off('rx', onRx); clearTimeout(t); resolve(v); };
      const onRx = f => { if (f[0] === 0) done(true); else if (f[0] === 1) done(false); };
      const t = setTimeout(() => done(false), 4000);
      this.conn.on('rx', onRx);
      this.conn.sendToRadioFrame(new Uint8Array([0x71]));
    }));
  }

  // ---------- channel management ----------
  freeSlot() {
    const f = (this.slots || []).find(c => !c.name && c.secret.every(b => b === 0));
    return f ? f.channelIdx : null;
  }
  async addChannel(name, secret) {
    const key = hex(secret.slice(0, 16));
    const dup = this.channels.find(c => hex(c.secret) === key);
    if (dup) throw new Error(`Already on your radio as ${dup.name}`);
    if (this.channels.find(c => c.name.toLowerCase() === name.toLowerCase())) throw new Error(`A different channel called ${name} is already on your radio. Remove it first.`);
    const idx = this.freeSlot();
    if (idx == null) throw new Error('No free channel slot on the radio. Remove a channel first.');
    await this.locked(() => withTimeout(this.conn.setChannel(idx, name, secret.slice(0, 16)), 8000, 'Adding channel'));
    await this.loadChannels(null);
    return idx;
  }
  async addHashtag(raw) {
    let name = String(raw).toLowerCase().replace(/\s+/g, '');
    if (!name || name === '#') throw new Error('Enter a channel name');
    if (name[0] !== '#') name = '#' + name;
    name = name.slice(0, 31);
    const secret = (await sha256(new TextEncoder().encode(name))).slice(0, 16);
    return { idx: await this.addChannel(name, secret), name };
  }
  async addPrivate(name, secretHex) {
    const secret = secretHex ? unhex(secretHex.replace(/[^0-9a-f]/gi, '')) : crypto.getRandomValues(new Uint8Array(16));
    if (secret.length !== 16) throw new Error('The key must be 32 hex characters');
    const idx = await this.addChannel(String(name).trim().slice(0, 31) || 'Private', secret);
    return { idx, secretHex: hex(secret) };
  }
  async removeChannel(idx) {
    await this.locked(() => withTimeout(this.conn.setChannel(idx, '', new Uint8Array(16)), 8000, 'Removing channel'));
    await this.loadChannels(null);
  }
  channelLink(idx) {
    const c = this.channels.find(x => x.idx === idx);
    return c ? `meshcore://channel/add?name=${encodeURIComponent(c.name)}&secret=${hex(c.secret).toLowerCase()}` : null;
  }

  // ---------- contact management ----------
  async importAdvert(bytes) {
    await this.locked(() => withTimeout(this.conn.importContact(bytes), 8000, 'Adding contact'));
    await this.loadContacts();
  }
  async addContactKey(pubHex, name, type) {
    const pk = unhex(pubHex);
    if (pk.length !== 32) throw new Error('Public key must be 64 hex characters');
    await this.locked(() => withTimeout(this.conn.addOrUpdateContact(pk, type || 1, 0, -1 & 0xFF, new Uint8Array(64), (name || pubHex.slice(0, 8)).slice(0, 31), 0, 0, 0), 8000, 'Adding contact'));
    await this.loadContacts();
  }
  // delete several at once (MeshCore contacts only); reloads the list once at the end
  async removeContacts(ids, onStep) {
    let n = 0;
    for (const id of ids) {
      const c = this.contacts.get(id); if (!c || !c.pubKey) continue;
      try { await this.locked(() => withTimeout(this.conn.removeContact(c.pubKey), 8000, 'Removing contact')); n++; } catch (e) { }
      if (onStep) onStep(n, ids.length);
    }
    await this.loadContacts();
    return n;
  }
  async removeContact(id) {
    const c = this.contacts.get(id); if (!c) throw new Error('Unknown contact');
    await this.locked(() => withTimeout(this.conn.removeContact(c.pubKey), 8000, 'Removing contact'));
    await this.loadContacts();
  }
  // Force a contact's route out through given repeaters (hex ids, nearest first), instead of
  // whatever path MeshCore learned (often "direct" even when that link is weak).
  async setPathVia(id, repIds, hashSize = 1) {
    const c = this.contacts.get(id); if (!c || !c.raw) throw new Error('Unknown contact');
    if (!repIds.length || repIds.length > 63 / 1) throw new Error('Pick at least one repeater');
    const bytes = new Uint8Array(64);
    repIds.forEach((r, i) => { const b = unhex(r); for (let k = 0; k < hashSize; k++) bytes[i * hashSize + k] = b[k]; });
    const len = ((hashSize - 1) << 6) | repIds.length;
    const r = c.raw;
    await this.locked(() => withTimeout(this.conn.addOrUpdateContact(r.publicKey, r.type, r.flags || 0, len, bytes,
      (r.advName || c.name).slice(0, 31), r.lastAdvert || 0, r.advLat || 0, r.advLon || 0), 8000, 'Setting route'));
    await this.loadContacts();
  }
  async resetPath(id) {
    const c = this.contacts.get(id); if (!c) throw new Error('Unknown contact');
    await this.locked(() => withTimeout(this.conn.resetPath(c.pubKey), 8000, 'Resetting path'));
    await this.loadContacts();
  }
  async myLink() {
    const r = await this.locked(() => withTimeout(this.conn.exportContact(null), 8000, 'Exporting'));
    return 'meshcore://' + hex(r.advertPacketBytes).toLowerCase();
  }
  contactLink(id) {
    const c = this.contacts.get(id); if (!c) return null;
    return `meshcore://contact/add?name=${encodeURIComponent(c.name)}&public_key=${c.id.toLowerCase()}&type=${c.type}`;
  }

  // ---------- messages ----------
  async syncMessages(force = false) {
    if (this.syncing || !this.conn || (this.leaveOnRadio && !force && !this.cliWaiting)) return;
    this.syncing = true;
    try {
      for (let i = 0; i < 200; i++) {
        const m = await this.locked(() => withTimeout(this.conn.syncNextMessage(), 6000, 'Sync'));
        if (!m) break;
        if (m.channelMessage) this.onChannelMessage(m.channelMessage);
        else if (m.contactMessage) this.onContactMessage(m.contactMessage);
      }
    } catch (e) { console.warn('sync', e); }
    this.syncing = false;
  }

  onChannelMessage(m) {
    const ch = this.channels.find(c => c.idx === m.channelIdx);
    if (ch === this.mapChannel) return; // someone else on our ping channel (none expected)
    const i = m.text.indexOf(': ');
    const hops = m.pathLen === 0xFF ? null : (m.pathLen & 63);
    this.emitEv('message', {
      conv: 'ch:' + (ch ? ch.name : m.channelIdx), chName: ch ? ch.name : `Channel ${m.channelIdx}`, dir: 'in',
      senderTs: m.senderTimestamp, sender: i > 0 && i < 40 ? m.text.slice(0, i) : null, text: i > 0 && i < 40 ? m.text.slice(i + 2) : m.text,
      full: m.text, hops, snr: m.snr, key: `${ch ? ch.idx : m.channelIdx}|${m.senderTimestamp}|${m.text}`,
    });
  }

  onContactMessage(m) {
    const prefix = hex(m.pubKeyPrefix);
    // Replies to repeater admin commands are not chat messages.
    if (this.cliWaiting) this.emitEv('cliDiag', `msg from ${prefix.slice(0, 6)} type ${m.txtType}`);
    if (m.txtType === Constants.TxtTypes.CliData || m.txtType === 3) {
      for (const h of [...(this.cliHandlers || [])]) h(prefix, m.text);
      this.emitEv('cli', { prefix, text: m.text }); return;
    }
    const c = [...this.contacts.values()].find(x => x.id.startsWith(prefix));
    const hops = m.pathLen === 0xFF ? 0 : (m.pathLen & 63);
    // Best match among DM packets heard addressed to us from this sender.
    const src = m.pubKeyPrefix[0];
    const now = Date.now();
    const cands = this.recentDm.filter(d => d.src === src && now - d.t < 90000);
    const exact = cands.filter(d => d.hops === hops);
    const routes = (exact.length ? exact : cands).slice(-1).map(d => ({ path: d.path, snr: d.snr, rssi: d.rssi, t: d.t, approx: !exact.length }));
    this.emitEv('message', {
      conv: 'dm:' + (c ? c.id : prefix), dmName: c ? c.name : prefix, dir: 'in',
      senderTs: m.senderTimestamp, sender: c ? c.name : prefix, text: m.text, hops, snr: m.snr,
      routes, key: `dm|${prefix}|${m.senderTimestamp}|${m.text}`, direct: m.pathLen === 0xFF,
    });
  }

  // ---------- network settings: path hash size and region scope ----------
  // Send one raw command frame; resolve with the first reply whose code is in `codes`.
  rawCmd(bytes, codes, ms = 6000) {
    return this.locked(() => new Promise((resolve, reject) => {
      const done = () => { clearTimeout(t); this.conn.off('rx', on); };
      const on = f => {
        if (codes.includes(f[0])) { done(); resolve(f); }
        else if (f[0] === 1) { done(); reject(new Error('Your radio refused it (firmware may be too old)')); }
      };
      const t = setTimeout(() => { done(); reject(new Error('No answer from the radio')); }, ms);
      this.conn.on('rx', on);
      this.conn.sendToRadioFrame(new Uint8Array(bytes));
    }));
  }
  // auto-add by type (used when "add manually" is on): bits 2 people, 4 repeaters, 8 rooms, 16 sensors (bit 1: overwrite oldest)
  async getAutoAdd() { const f = await this.rawCmd([59], [25]); return f[1] || 0; }
  async setAutoAddBits(bits) { const cur = await this.getAutoAdd().catch(() => 0); await this.rawCmd([58, (cur & 1) | (bits & 30)], [0]); }
  // the radio's identity: 64-byte private key (to back up before a full install)
  async exportKey() {
    const f = await this.rawCmd([23], [14, 15]);
    if (f[0] === 15) throw new Error('This radio\'s firmware has key backup turned off');
    return f.slice(1, 65);
  }
  async importKey(bytes) { await this.rawCmd([24, ...bytes], [0], 10000); }
  // send a saved contact's advert to radios in range, so they can add it
  async shareNearby(id) { const c = this.repContact(id); await this.rawCmd([16, ...c.pubKey], [0]); }
  // find a route: a flood request whose answer brings a fresh path back
  async findRoute(id) { const c = this.repContact(id); await this.rawCmd([52, 0, ...c.pubKey], [6], 8000); }
  async getNetSettings() {
    const info = await this.rawCmd([22, 3], [13]);
    const hashBytes = info.length >= 82 ? info[81] + 1 : null;
    let region = '';
    try {
      const f = await this.rawCmd([64], [28]);
      if (f.length > 1) region = new TextDecoder().decode(f.slice(1, 32)).replace(/\0.*$/s, '');
    } catch (e) { region = null; }
    return { hashBytes, region };
  }
  async setHashBytes(n) { await this.rawCmd([61, 0, n - 1], [0]); }
  static async regionKey(name) {
    const tag = '#' + String(name).replace(/^#/, '');
    return (await sha256(new TextEncoder().encode(tag))).slice(0, 16);
  }
  async setDefaultRegion(name) {
    name = String(name || '').trim().replace(/^#/, '');
    if (!name) { await this.rawCmd([63], [0]); return; }
    const nb = new TextEncoder().encode(name).slice(0, 30), frame = new Uint8Array(1 + 31 + 16);
    frame[0] = 63; frame.set(nb, 1); frame.set(await Radio.regionKey(name), 32);
    await this.rawCmd([...frame], [0]);
  }
  // Region for the next sends: a name, or '' to fall back to the radio's default.
  async setSendRegion(name) {
    name = String(name || '').trim().replace(/^#/, '');
    if ((this.sendRegion || '') === name) return;
    if (!name) await this.rawCmd([54, 0], [0]);
    else await this.rawCmd([54, 0, ...(await Radio.regionKey(name))], [0]);
    this.sendRegion = name;
  }

  async sendChannel(idx, text, region) {
    const ch = this.channels.find(c => c.idx === idx);
    if (region !== undefined) await this.setSendRegion(region).catch(() => {});
    const rec = { ch, text: `${this.self.name}: ${text}`, t: Date.now(), id: Math.random().toString(36).slice(2) };
    this.sends.push(rec);
    this.sends = this.sends.filter(s => Date.now() - s.t < 60000);
    await this.locked(() => withTimeout(this.conn.sendChannelTextMessage(idx, text), 8000, 'Sending'));
    return rec.id;
  }

  // Ask a contact's radio where it is (MeshCore telemetry request). Resolves {lat, lon} or null if it
  // answered without a location (it isn't sharing it with you); rejects on no answer.
  async askLocation(contactId) {
    const c = this.contacts.get(contactId);
    if (!c) throw new Error('Unknown contact');
    const r = await this.locked(() => withTimeout(this.conn.getTelemetry(c.pubKey, 6000), 40000, 'Asking location'));
    const d = r && r.lppSensorData ? new Uint8Array(r.lppSensorData) : new Uint8Array(0);
    const SZ = { 136: 9, 113: 6, 134: 6, 100: 4, 118: 4, 130: 4, 131: 4, 133: 4, 135: 3, 2: 2, 3: 2, 101: 2, 103: 2, 115: 2, 116: 2, 117: 2, 121: 2, 125: 2, 128: 2, 132: 2, 0: 1, 1: 1, 102: 1, 104: 1, 120: 1, 142: 1 };
    const s24 = i => { let v = (d[i] << 16) | (d[i + 1] << 8) | d[i + 2]; if (v & 0x800000) v -= 0x1000000; return v; };
    for (let i = 0; i + 2 <= d.length;) {
      const t = d[i + 1], n = SZ[t]; if (n == null || i + 2 + n > d.length) break;
      if (t === 136) { const lat = s24(i + 2) / 1e4, lon = s24(i + 5) / 1e4; if (lat || lon) return { lat, lon }; }
      i += 2 + n;
    }
    return null;
  }
  // attempt (0-3) and ts: a retry of the same message, the way the MeshCore app sends them
  async sendDm(contactId, text, onAck, attempt = 0, ts = null) {
    const c = this.contacts.get(contactId);
    if (!c) throw new Error('Unknown contact');
    const conn = this.conn;
    const sendOnce = () => new Promise((resolve, reject) => {
      const onSent = r => { conn.off(Constants.ResponseCodes.Sent, onSent); conn.off(Constants.ResponseCodes.Err, onErr); resolve(r); };
      const onErr = () => { conn.off(Constants.ResponseCodes.Sent, onSent); conn.off(Constants.ResponseCodes.Err, onErr); reject(new Error('Send failed')); };
      conn.once(Constants.ResponseCodes.Sent, onSent); conn.once(Constants.ResponseCodes.Err, onErr);
      conn.sendCommandSendTxtMsg(Constants.TxtTypes.Plain, attempt & 3, ts || Math.floor(Date.now() / 1000), c.pubKey, text).catch(onErr);
    });
    const res = await this.locked(() => withTimeout(sendOnce(), 8000, 'Sending'));
    if (res && res.expectedAckCrc != null) {
      this.acks.set(res.expectedAckCrc, rt => onAck && onAck(rt));
      const wait = Math.max(15000, (res.estTimeout || 0) * 2);
      setTimeout(() => { if (this.acks.delete(res.expectedAckCrc)) onAck && onAck(null); }, wait);
    }
    return res;
  }

  // ---------- everything the radio hears ----------
  async onRxLog({ lastSnr, lastRssi, raw }) {
    let pkt;
    try { pkt = Packet.fromBytes(raw); } catch (e) { return; }
    const flood = pkt.route_type === Packet.ROUTE_TYPE_FLOOD || pkt.route_type === Packet.ROUTE_TYPE_TRANSPORT_FLOOD;
    let path = [];
    try { path = pkt.getPathHashes().map(hex); } catch (e) { /* bad path */ }
    const now = Date.now();
    const info = {
      t: now, snr: lastSnr, rssi: lastRssi, ptype: pkt.payload_type_string || String(pkt.payload_type),
      route: flood ? 'flood' : 'direct', path: flood ? path : [], lastHop: flood && path.length ? path[path.length - 1] : null,
      hops: flood ? path.length : null, len: raw.length,
    };

    if (pkt.payload_type === Packet.PAYLOAD_TYPE_GRP_TXT) {
      for (const ch of this.channels) {
        if (pkt.payload[0] !== ch.hash) continue;
        let d = null;
        try { d = await decryptGroupText(pkt.payload, ch); } catch (e) { /* not ours */ }
        if (!d) continue;
        info.channel = ch.name;
        info.sender = d.sender;
        info.preview = d.body.slice(0, 60);
        // our coverage ping coming back
        if (ch === this.mapChannel) {
          const p = this.pending;
          if (p && flood && path.length && d.full.endsWith(p.text)) {
            const first = path[0], prev = p.repeats.get(first);
            const r = { first, last: path[path.length - 1], hops: path.length, snr: lastSnr, rssi: lastRssi };
            if (!prev || r.hops < prev.hops || (r.hops === prev.hops && r.snr > prev.snr)) p.repeats.set(first, r);
            info.mine = true;
          }
          break;
        }
        // one of our own messages being repeated
        const s = this.sends.find(x => x.ch === ch && d.full === x.text && Math.abs(d.ts * 1000 - x.t) < 5000);
        if (s && flood && path.length) {
          info.mine = true;
          this.emitEv('sendRepeat', { id: s.id, first: path[0], hops: path.length, snr: lastSnr, rssi: lastRssi });
          break;
        }
        // a copy of someone else's channel message: route info
        this.emitEv('route', { key: `${ch.idx}|${d.ts}|${d.full}`, path: info.path, snr: lastSnr, rssi: lastRssi, t: now, route: info.route });
        break;
      }
    } else if (pkt.payload_type === Packet.PAYLOAD_TYPE_TXT_MSG && this.self && pkt.payload.length > 2) {
      if (pkt.payload[0] === this.self.publicKey[0]) {
        this.recentDm.push({ src: pkt.payload[1], t: now, path: info.path, hops: flood ? path.length : 0, snr: lastSnr, rssi: lastRssi });
        this.recentDm = this.recentDm.filter(x => now - x.t < 120000);
        info.toMe = true;
      }
    } else if (pkt.payload_type === Packet.PAYLOAD_TYPE_ADVERT) {
      try {
        const adv = Advert.fromBytes(pkt.payload);
        const a = adv.parsed;
        info.sender = a.name;
        info.advType = a.type;
        info.senderKey = hex(adv.publicKey);
        if (a.lat || a.lon) { info.senderLat = a.lat / 1e6; info.senderLon = a.lon / 1e6; }
        if (a.type === 'REPEATER') {
          this.emitEv('repeater', { id: hex(adv.publicKey), name: a.name || '', lat: a.lat ? a.lat / 1e6 : null, lon: a.lon ? a.lon / 1e6 : null, seen: now, source: 'advert' });
        }
      } catch (e) { /* ignore */ }
    }
    this.emitEv('packet', info);
    this.checkPing();
  }
}
