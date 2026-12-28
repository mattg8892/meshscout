import { Capacitor } from '@capacitor/core';
// One "radio" for the whole app, whichever firmware it runs. Connects over
// Bluetooth, looks at the radio's services to tell MeshCore from Meshtastic,
// then hands the link to the matching engine. Every other part of the app
// talks to this hub and gets the same events either way.

import { BleClient } from '@capacitor-community/bluetooth-le';
import { Radio, MC_SVC } from './radio.js';
import { MtRadio, MT_SVC } from './meshtastic.js';

async function ensureBond(deviceId, force, onLost) {
  if (Capacitor.getPlatform() !== 'android') return;
  let bonded = false;
  try { bonded = await BleClient.isBonded(deviceId); } catch (e) { return; }
  if (bonded && !force) return;
  await BleClient.createBond(deviceId, { timeout: 60000 });
  // Meshtastic drops the link right after a new pairing; start a fresh, encrypted one.
  await BleClient.disconnect(deviceId).catch(() => {});
  await new Promise(r => setTimeout(r, 1500));
  await BleClient.connect(deviceId, () => onLost && onLost(), { timeout: 20000 });
}

export function createHub() {
  const bus = new EventTarget();
  const fire = (type, detail) => bus.dispatchEvent(new CustomEvent(type, { detail }));
  const mc = new Radio();
  const mt = new MtRadio((type, detail) => { if (active === mt) fire(type, detail); });
  mc.emitEv = (type, detail) => { if (active === mc) fire(type, detail); };
  let active = mc;

  async function connectNet(host, port, savedSecretHex) {
    active = mc;
    const r = await mc.connectNet(host, port, savedSecretHex);
    return { ...r, kind: 'meshcore' };
  }

  async function connect(savedSecretHex, preferredDeviceId) {
    if (preferredDeviceId && preferredDeviceId.startsWith('tcp:')) {
      const [, host, port] = preferredDeviceId.match(/^tcp:(.+):(\d+)$/) || [];
      return connectNet(host, +port, savedSecretHex);
    }
    await BleClient.initialize({ androidNeverForLocation: false });
    let deviceId = preferredDeviceId;
    if (!deviceId) {
      const dev = await BleClient.requestDevice({ services: [MC_SVC, MT_SVC], optionalServices: [MC_SVC, MT_SVC] });
      deviceId = dev.deviceId;
    }
    await BleClient.connect(deviceId, () => active.onLinkLost(), { timeout: 20000 });
    // Both firmwares only talk to a paired phone. Android doesn't always start
    // pairing on its own (you get "Writing descriptor failed"), so ask for it here:
    // this shows the PIN prompt; enter the PIN on the radio's screen.
    await ensureBond(deviceId, false, () => active.onLinkLost());
    let kind = 'meshcore';
    try {
      const svcs = await BleClient.getServices(deviceId);
      if (svcs.some(s => String(s.uuid).toLowerCase() === MT_SVC)) kind = 'meshtastic';
    } catch (e) { /* assume MeshCore */ }
    // A dual-boot radio can change firmware between connections, and Android may
    // hand back its old service list. If the first guess fails, try the other one.
    const tryKind = async k => { active = k === 'meshtastic' ? mt : mc; return { ...(k === 'meshtastic' ? await mt.connect(deviceId) : await mc.connect(savedSecretHex, deviceId, true)), kind: k }; };
    try { return await tryKind(kind); }
    catch (e) {
      if (/descriptor|auth|bond|encrypt/i.test(String(e && e.message || e))) {
        // pairing problem, not the wrong firmware: pair, then retry the same kind once
        try { await ensureBond(deviceId, true, () => active.onLinkLost()); return await tryKind(kind); } catch (e3) { /* fall through */ }
      }
      const other = kind === 'meshtastic' ? 'meshcore' : 'meshtastic';
      try { await BleClient.disconnect(deviceId).catch(() => {}); await BleClient.connect(deviceId, () => active.onLinkLost(), { timeout: 20000 }); return await tryKind(other); }
      catch (e2) { throw e; }
    }
  }

  const own = {
    addEventListener: bus.addEventListener.bind(bus),
    removeEventListener: bus.removeEventListener.bind(bus),
    dispatchEvent: bus.dispatchEvent.bind(bus),
    connect,
    connectNet,
    emitEv: fire,
  };
  return new Proxy(bus, {
    get(_, prop) {
      if (prop in own) return own[prop];
      if (prop === 'kind') return active.kind;
      if (prop === 'isMt') return active === mt;
      if (prop === 'engines') return { mc, mt };
      const v = active[prop];
      return typeof v === 'function' ? v.bind(active) : v;
    },
    set(_, prop, val) { for (const e of [mc, mt]) { try { e[prop] = val; } catch (err) { /* read-only on this engine */ } } return true; },
  });
}
