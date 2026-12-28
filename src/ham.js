// Ham radio repeaters: downloaded once from HearHam's free open listing
// (hearham.com, "free to use in your application"), kept on the phone so it
// works with no internet. Each repeater gets plain-language radio settings.
import { CapacitorHttp, Capacitor } from '@capacitor/core';

const URL = 'https://hearham.com/api/repeaters/v1';
const native = Capacitor.isNativePlatform();

export async function downloadHam() {
  let data;
  if (native) {
    const r = await CapacitorHttp.get({ url: URL, responseType: 'json', connectTimeout: 20000, readTimeout: 90000 });
    if (r.status !== 200) throw new Error('HearHam HTTP ' + r.status);
    data = typeof r.data === 'string' ? JSON.parse(r.data) : r.data;
  } else {
    const r = await fetch(URL);
    if (!r.ok) throw new Error('HearHam HTTP ' + r.status);
    data = await r.json();
  }
  const list = Array.isArray(data) ? data : data.repeaters || data.data || [];
  return list.map(norm).filter(Boolean);
}

function norm(r) {
  const f = +r.frequency, lat = +r.latitude, lon = +r.longitude;
  if (!f || !isFinite(lat) || !isFinite(lon)) return null;
  return {
    id: r.id, call: (r.callsign || '').trim(), city: (r.city || '').trim(), lat, lon,
    rx: f / 1e6, off: (+r.offset || 0) / 1e6, enc: tone(r.encode), dec: tone(r.decode),
    mode: (r.mode || 'FM').trim(), node: (r.internet_node || '').trim(), group: (r.group || '').trim(),
    desc: (r.description || '').trim(), restr: (r.restriction || '').trim(), on: r.operational !== 0 && r.operational !== '0',
  };
}
function tone(v) {
  const s = String(v ?? '').trim().toUpperCase();
  if (!s || s === '0' || s === '0.0' || s === '0.00') return null;
  if (/^D?\d{3}[NI]?$/.test(s) && (s.startsWith('D') || s.length === 3) && !s.includes('.')) return { dcs: s.replace(/^D/, '').replace(/[NI]$/, '') };
  const n = parseFloat(s);
  return isFinite(n) && n > 0 ? { pl: n.toFixed(1) } : null;
}

export const band = r => r.rx >= 144 && r.rx < 148 ? '2m' : r.rx >= 420 && r.rx < 450 ? '70cm' : r.rx >= 222 && r.rx < 225 ? '1.25m' : r.rx >= 50 && r.rx < 54 ? '6m' : r.rx >= 28 && r.rx < 30 ? '10m' : r.rx >= 902 && r.rx < 928 ? '33cm' : r.rx >= 1240 && r.rx < 1300 ? '23cm' : 'other';
export const isDigital = r => /DMR|D-?STAR|FUSION|YSF|C4FM|P25|NXDN|M17|DIGITAL/i.test(r.mode);
const mhz = v => v.toFixed(4).replace(/0$/, '');
const toneTxt = t => !t ? null : t.pl ? `${t.pl} Hz` : `DCS ${t.dcs}`;

// Step-by-step settings a non-ham can follow on any radio.
export function setupSteps(r) {
  const tx = r.rx + r.off, steps = [];
  steps.push(['Receive frequency (RX)', `${mhz(r.rx)} MHz`, 'Type this in on your radio\'s frequency (VFO) mode. This is what you listen to.']);
  if (Math.abs(r.off) > 0.0001) {
    steps.push(['Offset / shift', `${r.off > 0 ? '+' : '−'} ${mhz(Math.abs(r.off))} MHz`, `Set the shift direction to "${r.off > 0 ? '+' : '−'}" and the offset to ${mhz(Math.abs(r.off))}. Your radio then transmits on ${mhz(tx)} MHz.`]);
    steps.push(['Transmit frequency (TX)', `${mhz(tx)} MHz`, 'For radios that want RX and TX typed separately instead of an offset.']);
  } else steps.push(['Offset / shift', 'None (simplex)', 'Transmit and receive on the same frequency.']);
  const enc = toneTxt(r.enc), dec = toneTxt(r.dec);
  if (enc) steps.push(['Transmit tone', enc, r.enc.pl ? 'Called CTCSS, PL or "T" tone. Turn on TX tone and set it to this, or the repeater ignores you.' : 'Called DCS or DTCS. Set TX code to this, or the repeater ignores you.']);
  else steps.push(['Transmit tone', 'None listed', 'Try with no tone first. If the repeater doesn\'t answer, the tone may just be missing from the listing.']);
  if (dec && (!enc || toneTxt(r.dec) !== enc)) steps.push(['Receive tone (optional)', dec, 'Optional: filters out other stations on the same frequency.']);
  else if (dec) steps.push(['Receive tone (optional)', dec, 'Optional: set RX tone the same to filter out other stations ("TSQL").']);
  steps.push(['Mode', isDigital(r) ? r.mode + ' (digital)' : 'FM', isDigital(r) ? 'Digital voice: an ordinary FM handheld like a Baofeng can\'t talk on this one.' : 'Standard analog FM. Any 2m/70cm handheld works. Use "wide" (25 kHz) if your radio asks.']);
  return steps;
}

export function hamCard(r, from) {
  const d = from ? dist(from, r) : null;
  const tags = [band(r), isDigital(r) ? r.mode : 'FM', r.node ? 'Node ' + r.node : '', r.restr ? 'Restricted: ' + r.restr : '', r.on ? '' : 'Reported OFF the air'].filter(Boolean);
  return `<div class="hamCard"><div class="hamHead"><b>${esc(r.call || 'Repeater')}</b><span class="hamFreq">${mhz(r.rx)}</span></div>
    <div class="meta">${esc(r.city)}${d != null ? ` · ${fmtMi(d)} ${bearing(from, r)}` : ''}</div>
    <div class="hamTags">${tags.map(t => `<span>${esc(t)}</span>`).join('')}</div>
    <table class="hamSteps">${setupSteps(r).map(([k, v, why]) => `<tr><th>${esc(k)}</th><td><b>${esc(v)}</b><div class="dim small">${esc(why)}</div></td></tr>`).join('')}</table>
    ${r.desc ? `<p class="dim small">${esc(r.desc)}</p>` : ''}</div>`;
}

// Frequencies that need no repeater, good to have written down.
export const EMERGENCY_HTML = `
  <details class="hRow emer"><summary><b>🚨 Emergency: how to call for help</b><em>Steps, what to say, and the legal note</em></summary><div class="hamCard emer">
  <p class="small">Transmitting on ham frequencies normally needs an FCC license (the Technician test is the easy first one). Calling for help when someone's life is in immediate danger and phones and 911 don't work is the accepted exception. Listening is always legal and needs no license.</p>
  <ol class="small">
    <li>Set the repeater's settings from a card below (nearest first).</li>
    <li>Listen for 10–20 seconds so you don't talk over someone.</li>
    <li>Press and hold the side button (PTT), wait one second, then speak slowly: <i>"Emergency, emergency. This is [your name] at [location]. I need help: [what's wrong]."</i></li>
    <li>Let go of the button to hear replies. Repeat every minute or two.</li>
  </ol></div></details>
  <details class="hRow"><summary><b>📡 No repeater? Try these</b><em>146.520 · 446.000 simplex · NOAA weather</em></summary><div class="hamCard">
  <table class="hamSteps">
    <tr><th>2m national calling (simplex)</th><td><b>146.520 MHz</b><div class="dim small">FM, no offset, no tone. Talk radio-to-radio, a few miles.</div></td></tr>
    <tr><th>70cm national calling (simplex)</th><td><b>446.000 MHz</b><div class="dim small">FM, no offset, no tone.</div></td></tr>
    <tr><th>NOAA weather radio (listen only)</th><td><b>162.400 – 162.550 MHz</b><div class="dim small">Seven channels: 162.400, .425, .450, .475, .500, .525, .550. Never transmit here.</div></td></tr>
  </table></div></details>`;

const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
export function dist(a, b) {
  const R = 6371000, la = a.lat * Math.PI / 180, lb = b.lat * Math.PI / 180, dl = (b.lat - a.lat) * Math.PI / 180, dn = (b.lon - a.lon) * Math.PI / 180;
  const h = Math.sin(dl / 2) ** 2 + Math.cos(la) * Math.cos(lb) * Math.sin(dn / 2) ** 2;
  return 2 * R * Math.asin(Math.sqrt(h));
}
const fmtMi = m => (m / 1609.34 < 10 ? (m / 1609.34).toFixed(1) : Math.round(m / 1609.34)) + ' mi';
function bearing(a, b) {
  const y = Math.sin((b.lon - a.lon) * Math.PI / 180) * Math.cos(b.lat * Math.PI / 180);
  const x = Math.cos(a.lat * Math.PI / 180) * Math.sin(b.lat * Math.PI / 180) - Math.sin(a.lat * Math.PI / 180) * Math.cos(b.lat * Math.PI / 180) * Math.cos((b.lon - a.lon) * Math.PI / 180);
  return ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][Math.round(((Math.atan2(y, x) * 180 / Math.PI) + 360) % 360 / 45) % 8];
}

// One-line summary that expands to the full setup card.
export function hamRow(r, from) {
  const d = from ? dist(from, r) : null, tone = toneTxt(r.enc);
  const bits = [Math.abs(r.off) > 0.0001 ? (r.off > 0 ? '+' : '−') + mhz(Math.abs(r.off)) : 'simplex', tone ? 'tone ' + tone : 'no tone', isDigital(r) ? r.mode : ''].filter(Boolean);
  return `<details class="hRow"><summary><b>${esc(r.call || 'Repeater')}</b><span class="hamFreq">${mhz(r.rx)}</span><em>${esc(bits.join(' · '))}${d != null ? ' · ' + fmtMi(d) + ' ' + bearing(from, r) : ''}${r.city ? ' · ' + esc(r.city) : ''}</em></summary>${hamCard(r, from)}</details>`;
}
