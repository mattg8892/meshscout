// Meshtastic engine. Talks to a Meshtastic radio over Bluetooth and presents
// the same events and methods as the MeshCore engine (radio.js), so the rest
// of the app works with either network.
//
// Bluetooth: write ToRadio protobufs to TORADIO, read FromRadio frames from
// FROMRADIO until empty, and drain again whenever FROMNUM notifies.

import { BleClient } from '@capacitor-community/bluetooth-le';
import { create, toBinary, fromBinary } from '@bufbuild/protobuf';
import { Mesh, Portnums, Config, Admin } from '@meshtastic/protobufs';

export const MT_SVC = '6ba1b218-15a8-461f-9fa8-5dcae273eafd';
const TORADIO = 'f75c76d2-129e-4dad-a1dd-7866124401e7';
const FROMRADIO = '2c55e69e-4993-11ed-b878-0242ac120002';
const FROMNUM = 'ed9da18b-a800-4f66-a670-aa7547e34453';
const BROADCAST = 0xFFFFFFFF;
const P = Portnums.PortNum;
const PRESET = ['LongFast', 'LongSlow', 'VeryLongSlow', 'MediumSlow', 'MediumFast', 'ShortSlow', 'ShortFast', 'LongModerate', 'ShortTurbo', 'LongTurbo'];
const ROUTER_ROLES = new Set([2, 3, 4, 11]);
const enc = new TextEncoder(), dec = new TextDecoder();

export const mtId = num => 'mt:' + (num >>> 0).toString(16).padStart(8, '0');
const idNum = id => parseInt(String(id).replace(/^mt:/, ''), 16) >>> 0;
const short = num => '!' + (num >>> 0).toString(16).padStart(8, '0');
const portName = p => ({ [P.TEXT_MESSAGE_APP]: 'TEXT', [P.POSITION_APP]: 'POSITION', [P.NODEINFO_APP]: 'NODEINFO', [P.ROUTING_APP]: 'ROUTING', [P.TELEMETRY_APP]: 'TELEMETRY', [P.TRACEROUTE_APP]: 'TRACEROUTE', [P.NEIGHBORINFO_APP]: 'NEIGHBORINFO', [P.ADMIN_APP]: 'ADMIN', [P.RANGE_TEST_APP]: 'RANGE_TEST', [P.WAYPOINT_APP]: 'WAYPOINT' }[p] || ('PORT_' + p));

export class MtRadio {
  constructor(emit) {
    this.emitEv = emit;          // (type, detail) => void, provided by the hub
    this.kind = 'meshtastic';
    this.deviceId = null;
    this.live = false;
    this.self = null; this.myNum = null; this.selfKeyHex = null;
    this.nodes = new Map();      // num -> NodeInfo-ish
    this.chans = [];             // [{idx,name,role}]
    this.channels = [];
    this.contacts = new Map();   // mt:id -> contact
    this.lora = null;
    this.battery = null;
    this.pending = null; this.windowMs = 8000; this.target = null;
    this.acks = new Map(); this.sends = new Map();
    this.draining = false; this.drainAgain = false;
    this.discovery = false; this.leaveOnRadio = false;
  }
  get connected() { return this.live; }
  get mapChannel() { return { idx: 0 }; }

  // ---------- link ----------
  async connect(deviceId) {
    this.deviceId = deviceId;
    await BleClient.startNotifications(deviceId, MT_SVC, FROMNUM, () => this.drain());
    this.live = true;
    this.configId = (Math.random() * 0x7fffffff) >>> 0;
    this.configDone = new Promise(res => { this._configDone = res; });
    await this.send({ case: 'wantConfigId', value: this.configId });
    await this.drain();
    await Promise.race([this.configDone, new Promise(r => setTimeout(r, 20000))]);
    this.publishContacts(); this.publishChannels();
    this.emitEv('connected', { name: this.self ? this.self.name : 'Meshtastic', deviceId });
    this.emitStats();
    return { name: this.self ? this.self.name : 'Meshtastic', deviceId, secretHex: null };
  }
  async disconnect() {
    if (!this.live) return;
    this.live = false;
    try { await BleClient.disconnect(this.deviceId); } catch (e) { /* ignore */ }
    this.checkPing(true);
    this.emitEv('disconnected');
  }
  onLinkLost() { if (this.live) { this.live = false; this.checkPing(true); this.emitEv('disconnected'); } }

  async send(variant) {
    const bytes = toBinary(Mesh.ToRadioSchema, create(Mesh.ToRadioSchema, { payloadVariant: variant }));
    await BleClient.write(this.deviceId, MT_SVC, TORADIO, new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength));
  }
  async drain() {
    if (this.draining) { this.drainAgain = true; return; }
    this.draining = true;
    try {
      do {
        this.drainAgain = false;
        for (let i = 0; i < 500; i++) {
          const dv = await BleClient.read(this.deviceId, MT_SVC, FROMRADIO);
          if (!dv || dv.byteLength === 0) break;
          let fr;
          try { fr = fromBinary(Mesh.FromRadioSchema, new Uint8Array(dv.buffer, dv.byteOffset, dv.byteLength)); } catch (e) { continue; }
          this.onFromRadio(fr);
        }
      } while (this.drainAgain);
    } catch (e) { console.warn('mt drain', e); }
    this.draining = false;
  }

  // ---------- incoming ----------
  onFromRadio(fr) {
    const v = fr.payloadVariant;
    switch (v.case) {
      case 'myInfo': this.myNum = v.value.myNodeNum >>> 0; this.selfKeyHex = mtId(this.myNum); break;
      case 'nodeInfo': this.onNode(v.value); break;
      case 'channel': {
        const c = v.value;
        this.chans[c.index] = { idx: c.index, role: c.role, name: c.settings && c.settings.name ? c.settings.name : '' };
        break;
      }
      case 'config':
        if (v.value.payloadVariant.case === 'lora') this.lora = v.value.payloadVariant.value;
        break;
      case 'configCompleteId':
        if (v.value === this.configId && this._configDone) this._configDone();
        break;
      case 'packet': this.onPacket(v.value); break;
      default: break;
    }
  }

  onNode(n) {
    const num = n.num >>> 0;
    const prev = this.nodes.get(num) || {};
    const pos = n.position && n.position.latitudeI ? { lat: n.position.latitudeI / 1e7, lon: n.position.longitudeI / 1e7 } : null;
    const node = {
      num, name: n.user && n.user.longName ? n.user.longName : (prev.name || short(num)),
      shortName: n.user ? n.user.shortName : prev.shortName, role: n.user ? n.user.role : prev.role,
      lat: pos ? pos.lat : prev.lat ?? null, lon: pos ? pos.lon : prev.lon ?? null,
      lastHeard: n.lastHeard ? n.lastHeard * 1000 : prev.lastHeard || null,
      hopsAway: n.hopsAway ?? prev.hopsAway, snr: n.snr, viaMqtt: n.viaMqtt,
      battery: n.deviceMetrics ? n.deviceMetrics.batteryLevel : prev.battery, voltage: n.deviceMetrics ? n.deviceMetrics.voltage : prev.voltage,
    };
    this.nodes.set(num, node);
    if (num === this.myNum) {
      this.self = { name: node.name, shortName: node.shortName, advLat: node.lat ? Math.round(node.lat * 1e6) : 0, advLon: node.lon ? Math.round(node.lon * 1e6) : 0 };
      if (node.voltage) this.battery = Math.round(node.voltage * 1000);
    }
  }

  nodeName(num) { const n = this.nodes.get(num >>> 0); return n ? n.name : short(num); }
  // relayNode is only the last byte of the relaying node's number: guess the nearest match
  relayGuess(byte) {
    if (!byte) return null;
    const c = [...this.nodes.values()].filter(n => (n.num & 0xFF) === byte && n.num !== this.myNum);
    if (!c.length) return { id: (byte).toString(16).padStart(2, '0').toUpperCase(), name: null };
    c.sort((a, b) => (a.hopsAway ?? 9) - (b.hopsAway ?? 9) || (b.lastHeard || 0) - (a.lastHeard || 0));
    return { id: mtId(c[0].num), name: c[0].name, node: c[0] };
  }

  onPacket(p) {
    if (p.payloadVariant.case !== 'decoded') {
      this.emitEv('packet', { t: Date.now(), snr: p.rxSnr || 0, rssi: p.rxRssi, ptype: 'ENCRYPTED', route: 'flood', path: [], lastHop: null, hops: p.hopStart ? p.hopStart - p.hopLimit : null, net: 'mt' });
      return;
    }
    const d = p.payloadVariant.value;
    const from = p.from >>> 0, to = p.to >>> 0, now = Date.now();
    const hops = p.hopStart ? Math.max(0, p.hopStart - p.hopLimit) : null;
    const relay = this.relayGuess(p.relayNode);
    const fromNode = this.nodes.get(from);
    const isMine = from === this.myNum;

    // node info / position updates keep the contact list fresh
    try {
      if (d.portnum === P.NODEINFO_APP) {
        const u = fromBinary(Mesh.UserSchema, d.payload);
        this.onNode({ num: from, user: u, lastHeard: Math.floor(now / 1000), hopsAway: hops, snr: p.rxSnr });
        this.publishContactsSoon();
      } else if (d.portnum === P.POSITION_APP) {
        const pos = fromBinary(Mesh.PositionSchema, d.payload);
        this.onNode({ num: from, position: pos, lastHeard: Math.floor(now / 1000), hopsAway: hops, snr: p.rxSnr });
        this.publishContactsSoon();
      } else if (fromNode) { fromNode.lastHeard = now; if (hops != null) fromNode.hopsAway = hops; }
    } catch (e) { /* malformed */ }

    // routing: delivery confirmations and failures
    if (d.portnum === P.ROUTING_APP && d.requestId) {
      let r = null; try { r = fromBinary(Mesh.RoutingSchema, d.payload); } catch (e) { /* ignore */ }
      const err = r && r.variant.case === 'errorReason' ? r.variant.value : 0;
      const ack = this.acks.get(d.requestId >>> 0);
      if (ack) {
        if (err === 0 && (from === ack.to || ack.to === BROADCAST)) { this.acks.delete(d.requestId >>> 0); ack.cb(now - ack.t, from); }
        else if (err !== 0) { this.acks.delete(d.requestId >>> 0); ack.cb(null); }
      }
      const s = this.sends.get(d.requestId >>> 0);
      if (s && err === 0) this.emitEv('sendRepeat', { id: s, first: from === this.myNum ? 'Mesh' : this.nodeName(from), hops: 1, snr: from === this.myNum ? null : p.rxSnr });
    }

    // traceroute replies close a coverage ping
    if (d.portnum === P.TRACEROUTE_APP && this.pending && d.requestId >>> 0 === this.pending.pid) {
      try {
        const rd = fromBinary(Mesh.RouteDiscoverySchema, d.payload);
        const fwd = rd.route.map(n => this.nodeName(n));
        const snrThere = rd.snrTowards.length ? rd.snrTowards[rd.snrTowards.length - 1] / 4 : null;
        const snrBack = rd.snrBack.length ? rd.snrBack[rd.snrBack.length - 1] / 4 : p.rxSnr;
        const first = rd.route.length ? rd.route[0] : from;
        this.pending.heard.set(String(from), {
          first: this.nodeName(first), full: mtId(first), last: this.nodeName(from), hops: rd.route.length + 1,
          snr: snrThere ?? snrBack, snrUs: snrBack, rssi: p.rxRssi, via: 'traceroute', route: fwd,
        });
        this.pending.replied = true;
        this.checkPing(true);
      } catch (e) { /* ignore */ }
    }

    // text messages
    if (d.portnum === P.TEXT_MESSAGE_APP && !isMine) {
      const text = dec.decode(d.payload);
      const ch = this.channels.find(c => c.idx === p.channel);
      const dm = to === this.myNum;
      const route = { path: relay ? [relay.name || relay.id] : [], snr: p.rxSnr, rssi: p.rxRssi, t: now, route: 'flood' };
      this.emitEv('message', dm ? {
        conv: 'dm:' + mtId(from), dmName: this.nodeName(from), dir: 'in', senderTs: Math.floor(now / 1000), sender: this.nodeName(from), text,
        hops, snr: p.rxSnr, routes: [route], key: `mt|${from}|${p.id}`, direct: hops === 0, net: 'mt',
      } : {
        conv: 'ch:' + (ch ? ch.name : 'MT/Channel ' + p.channel), chName: ch ? ch.name : 'MT/Channel ' + p.channel, dir: 'in', senderTs: Math.floor(now / 1000),
        sender: this.nodeName(from), text, full: text, hops, snr: p.rxSnr, routes: [route], key: `mt|${from}|${p.id}`, net: 'mt',
      });
    }

    // everything goes to the live feed and dashboard
    const pt = portName(d.portnum);
    const ptype = pt === 'TEXT' ? (to === BROADCAST ? 'GRP_TXT' : 'TXT_MSG') : pt === 'NODEINFO' || pt === 'POSITION' ? 'ADVERT' : pt === 'TRACEROUTE' ? 'TRACE' : pt;
    this.emitEv('packet', {
      t: now, snr: p.rxSnr || 0, rssi: p.rxRssi, ptype, route: 'flood', net: 'mt',
      path: relay && relay.name ? [relay.name] : [], lastHop: relay ? relay.id : null, hops,
      sender: fromNode ? fromNode.name : this.nodeName(from), senderKey: mtId(from),
      senderLat: fromNode && fromNode.lat != null ? fromNode.lat : null, senderLon: fromNode && fromNode.lon != null ? fromNode.lon : null,
      channel: to === BROADCAST ? (this.channels.find(c => c.idx === p.channel) || {}).name : null,
      preview: pt === 'TEXT' ? dec.decode(d.payload).slice(0, 60) : null, mine: isMine, toMe: to === this.myNum,
    });
    this.checkPing();
  }

  // ---------- shared shapes for the app ----------
  publishChannels() {
    const preset = this.lora ? (PRESET[this.lora.modemPreset] || 'Primary') : 'Primary';
    this.channels = this.chans.filter(c => c && c.role !== 0).map(c => ({ idx: c.idx, name: 'MT/' + (c.name || (c.idx === 0 ? preset : 'Channel ' + c.idx)) }));
    this.emitEv('channels', this.channels.map(c => ({ idx: c.idx, name: c.name })));
  }
  publishContactsSoon() { clearTimeout(this.pcT); this.pcT = setTimeout(() => this.publishContacts(), 2000); }
  publishContacts() {
    this.contacts.clear();
    for (const n of this.nodes.values()) {
      if (n.num === this.myNum) continue;
      const id = mtId(n.num);
      this.contacts.set(id, {
        id, name: n.name, type: ROUTER_ROLES.has(n.role) ? 2 : 1, lat: n.lat, lon: n.lon, lastAdvert: n.lastHeard,
        path: n.hopsAway == null ? null : Array.from({ length: n.hopsAway }, () => '?'), net: 'mt', battery: n.battery, viaMqtt: n.viaMqtt,
      });
    }
    this.emitEv('contacts', [...this.contacts.values()]);
  }
  repeaterContacts() {
    return [...this.contacts.values()].filter(c => c.type === 2 && c.lat != null).map(c => ({ id: c.id, name: c.name, lat: c.lat, lon: c.lon, seen: c.lastAdvert || Date.now(), source: 'Meshtastic' }));
  }
  chatContacts() { return [...this.contacts.values()]; }

  emitStats() {
    const me = this.nodes.get(this.myNum);
    if (me && me.voltage) this.battery = Math.round(me.voltage * 1000);
    this.emitEv('stats', { battery: this.battery, net: 'mt' });
  }
  refreshStats() { this.emitStats(); }
  async loadContacts() { this.publishContacts(); }
  async syncMessages() { /* Meshtastic pushes messages as they arrive */ }

  // ---------- sending ----------
  packetId() { return (crypto.getRandomValues(new Uint32Array(1))[0] & 0x7fffffff) >>> 0 || 1; }
  async sendPacket({ to, channel = 0, portnum, payload, wantAck = true, wantResponse = false }) {
    const id = this.packetId();
    const pkt = create(Mesh.MeshPacketSchema, {
      to: to >>> 0, channel, id, wantAck, hopLimit: this.lora && this.lora.hopLimit ? this.lora.hopLimit : 3,
      payloadVariant: { case: 'decoded', value: create(Mesh.DataSchema, { portnum, payload, wantResponse }) },
    });
    await this.send({ case: 'packet', value: pkt });
    return id;
  }
  async sendChannel(idx, text) {
    const id = await this.sendPacket({ to: BROADCAST, channel: idx, portnum: P.TEXT_MESSAGE_APP, payload: enc.encode(text) });
    const sid = 'mt' + id;
    this.sends.set(id, sid);
    return sid;
  }
  async sendDm(contactId, text, onAck) {
    const to = idNum(contactId);
    const id = await this.sendPacket({ to, channel: 0, portnum: P.TEXT_MESSAGE_APP, payload: enc.encode(text) });
    this.acks.set(id, { to, t: Date.now(), cb: rt => onAck && onAck(rt) });
    setTimeout(() => { const a = this.acks.get(id); if (a) { this.acks.delete(id); a.cb(null); } }, 60000);
    return { expectedAckCrc: id };
  }

  // ---------- coverage ping: traceroute to a chosen node ----------
  async ping(pos) {
    if (!this.live) throw new Error('Radio not connected');
    if (this.pending) return null;
    const target = this.target ? idNum(this.target) : null;
    if (!target) throw new Error('Pick a Meshtastic ping target in Setup → Radio');
    let done; const result = new Promise(r => { done = r; });
    const p = { t: Date.now(), lat: pos.lat, lon: pos.lon, acc: pos.acc, heard: new Map(), sentAt: null, done, pid: null };
    this.pending = p;
    try {
      p.pid = await this.sendPacket({ to: target, channel: 0, portnum: P.TRACEROUTE_APP, payload: toBinary(Mesh.RouteDiscoverySchema, create(Mesh.RouteDiscoverySchema, {})), wantAck: false, wantResponse: true });
      p.sentAt = Date.now();
    } catch (e) { this.pending = null; throw e; }
    const tick = setInterval(() => { if (this.checkPing()) clearInterval(tick); }, 500);
    return result;
  }
  checkPing(force = false) {
    const p = this.pending;
    if (!p || !p.sentAt) return !p;
    // traceroutes take longer than MeshCore repeats: wait at least 20 s
    if (!force && Date.now() - p.sentAt < Math.max(20000, this.windowMs * 2.5)) return false;
    this.pending = null;
    p.done({ t: p.t, lat: p.lat, lon: p.lon, acc: p.acc, heard: [...p.heard.values()], disc: [] });
    return true;
  }

  // ---------- not available on Meshtastic (handled in the official app) ----------
  async advert() {
    const me = this.nodes.get(this.myNum);
    const user = create(Mesh.UserSchema, { id: short(this.myNum), longName: me ? me.name : '', shortName: me && me.shortName ? me.shortName : '' });
    await this.sendPacket({ to: BROADCAST, portnum: P.NODEINFO_APP, payload: toBinary(Mesh.UserSchema, user), wantAck: false });
  }
  // ---------- local admin (to our own node over Bluetooth) ----------
  async admin(variant) {
    const msg = create(Admin.AdminMessageSchema, { payloadVariant: variant });
    return this.sendPacket({ to: this.myNum, portnum: P.ADMIN_APP, payload: toBinary(Admin.AdminMessageSchema, msg), wantAck: false, wantResponse: false });
  }
  get regionSet() { return !!(this.lora && this.lora.region); }
  // First-time setup: region, modem preset, name. The radio reboots to apply LoRa changes.
  async setup({ longName, shortName, region = Config.Config_LoRaConfig_RegionCode.US, preset = Config.Config_LoRaConfig_ModemPreset.LONG_FAST }) {
    await this.admin({ case: 'beginEditSettings', value: true });
    if (longName) await this.admin({ case: 'setOwner', value: create(Mesh.UserSchema, { longName, shortName: shortName || longName.replace(/[^A-Za-z0-9]/g, '').slice(0, 4) }) });
    const { $typeName, ...cur } = this.lora || {};
    const lora = create(Config.Config_LoRaConfigSchema, { ...cur, region, usePreset: true, modemPreset: preset, txEnabled: true, hopLimit: (this.lora && this.lora.hopLimit) || 3 });
    await this.admin({ case: 'setConfig', value: create(Config.ConfigSchema, { payloadVariant: { case: 'lora', value: lora } }) });
    await this.admin({ case: 'commitEditSettings', value: true });
  }
  // MeshMap dual-boot firmware: reboot into MeshCore (an OTA request carrying a magic hash).
  async switchFirmware() {
    const hash = new Uint8Array(32); hash.set(enc.encode('MESHMAP-SWITCH-TO-MESHCORE'));
    await this.admin({ case: 'otaRequest', value: create(Admin.AdminMessage_OTAEventSchema, { rebootOtaMode: Admin.OTAMode.OTA_BLE, otaHash: hash }) });
    return true;
  }

  freeSlot() { return null; }
  channelLink() { return null; }
  contactLink() { return null; }
  getCustomVars() { return Promise.resolve(null); }
}
