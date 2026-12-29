// "Listen" frequencies: nearby airports (OurAirports, public domain, saved
// for offline use) plus fixed FM channels any ham handheld can receive.
import { CapacitorHttp, Capacitor } from '@capacitor/core';

const BASE = 'https://davidmegginson.github.io/ourairports-data/';
const native = Capacitor.isNativePlatform();

async function getText(url) {
  if (native) {
    const r = await CapacitorHttp.get({ url, responseType: 'text', connectTimeout: 20000, readTimeout: 120000 });
    if (r.status !== 200) throw new Error('HTTP ' + r.status);
    return typeof r.data === 'string' ? r.data : String(r.data);
  }
  const r = await fetch(url); if (!r.ok) throw new Error('HTTP ' + r.status); return r.text();
}

// Small CSV parser (quoted fields, commas inside quotes).
function* csvRows(text) {
  let i = 0, row = [], f = '', q = false;
  for (; i < text.length; i++) {
    const c = text[i];
    if (q) { if (c === '"') { if (text[i + 1] === '"') { f += '"'; i++; } else q = false; } else f += c; }
    else if (c === '"') q = true;
    else if (c === ',') { row.push(f); f = ''; }
    else if (c === '\n' || c === '\r') { if (c === '\r' && text[i + 1] === '\n') i++; row.push(f); f = ''; yield row; row = []; }
    else f += c;
  }
  if (f || row.length) { row.push(f); yield row; }
}

// Returns [{id, name, type, lat, lon, city, region, freqs:[{t, d, f}]}] for airports that list frequencies.
export async function downloadAirports(onStep) {
  onStep && onStep('Downloading airport frequencies…');
  const ftext = await getText(BASE + 'airport-frequencies.csv');
  const freqs = new Map();
  let head = null;
  for (const r of csvRows(ftext)) {
    if (!head) { head = r; continue; }
    const [, ref, , type, desc, mhz] = r;
    const f = parseFloat(mhz); if (!ref || !f) continue;
    (freqs.get(ref) || freqs.set(ref, []).get(ref)).push({ t: (type || '').toUpperCase(), d: desc || '', f });
  }
  onStep && onStep('Downloading airport list (about 13 MB, one time)…');
  const atext = await getText(BASE + 'airports.csv');
  const out = []; head = null;
  for (const r of csvRows(atext)) {
    if (!head) { head = r; continue; }
    const [id, ident, type, name, lat, lon, , , , region, city] = r;
    const fl = freqs.get(id); if (!fl || type === 'closed_airport') continue;
    out.push({ id: ident, name, type, lat: +lat, lon: +lon, city, region, freqs: fl });
  }
  return out;
}

const TYPE = { TWR: 'Tower', GND: 'Ground', ATIS: 'ATIS (recorded weather)', CTAF: 'CTAF (pilots talk to each other)', UNIC: 'UNICOM', UNICOM: 'UNICOM', ATF: 'Traffic (CTAF)', APP: 'Approach', DEP: 'Departure', ARR: 'Arrival', 'A/D': 'Approach / Departure', CLD: 'Clearance', CNTR: 'Center', AWOS: 'AWOS (automated weather)', ASOS: 'ASOS (automated weather)', RMP: 'Ramp', FSS: 'Flight service' };
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const isAir = f => f >= 108 && f < 137;

export function airportRow(a, distTxt) {
  const key = a.freqs.find(x => x.t === 'TWR') || a.freqs.find(x => /CTAF|ATF|UNIC/.test(x.t)) || a.freqs[0];
  const lab = key ? `${(TYPE[key.t] || key.t).split(' (')[0]} ${key.f.toFixed(3)}` : '';
  return `<details class="hRow"><summary><b>✈ ${esc(a.name)}</b><span class="meta">${esc(a.id)}</span><em>${esc(lab)}${a.freqs.length > 1 ? ' +' + (a.freqs.length - 1) + ' more' : ''}${distTxt ? ' · ' + distTxt : ''}</em></summary>${airportCard(a, distTxt)}</details>`;
}
export function airportCard(a, distTxt) {
  const order = ['ATIS', 'AWOS', 'ASOS', 'TWR', 'CTAF', 'ATF', 'UNIC', 'UNICOM', 'GND', 'CLD', 'APP', 'DEP', 'A/D', 'ARR', 'CNTR', 'RMP'];
  const fl = [...a.freqs].sort((x, y) => ((order.indexOf(x.t) + 1) || 99) - ((order.indexOf(y.t) + 1) || 99));
  return `<div class="hamCard"><div class="hamHead"><b>✈ ${esc(a.name)}</b><span class="meta">${esc(a.id)}</span></div>
    <div class="meta">${esc([a.city, a.region].filter(Boolean).join(', '))}${distTxt ? ' · ' + distTxt : ''}</div>
    <table class="hamSteps">${fl.map(x => `<tr><th>${esc(TYPE[x.t] || x.t || 'Freq')}${x.d && !TYPE[x.t] ? '' : ''}</th><td><b>${x.f.toFixed(3)} MHz</b> <span class="mod ${isAir(x.f) ? 'am' : 'fm'}">${isAir(x.f) ? 'AM' : 'FM'}</span>${x.d ? `<div class="dim small">${esc(x.d)}</div>` : ''}</td></tr>`).join('')}</table></div>`;
}

const row = (k, f, note, mod = 'fm') => `<tr><th>${k}</th><td><b>${f}</b> <span class="mod ${mod}">${mod.toUpperCase()}</span>${note ? `<div class="dim small">${note}</div>` : ''}</td></tr>`;

export const LISTEN_INTRO = `
<details class="hRow"><summary><b>❓ Can my radio hear it?</b><em><span class="mod fm">FM</span> = any ham handheld · <span class="mod am">AM</span> = air-band radios only</em></summary><div class="hamCard">
<p class="small"><span class="mod fm">FM</span> channels below work on any 2m/70cm ham handheld (Baofeng, Yaesu, Kenwood and so on), as long as the frequency is inside what the radio can receive. Most cover about 136–174 and 400–520 MHz.</p>
<p class="small"><span class="mod am">AM</span> Aircraft use AM on 118–137 MHz. Most ham handhelds <b>can't</b> receive AM, so you'll hear nothing or noise. You need a radio that lists "AIR band" or "AM receive" in its specs, or a scanner. Check your manual.</p>
<p class="small dim">Listening is legal. Transmitting on any of these (aviation, marine, FRS/GMRS, MURS, railroad, public safety) is <b>not</b>, except ham frequencies with a license, or a true emergency.</p></div></details>`;

export const LISTEN_FIXED = `
<details class="hRow"><summary><b>🌦 NOAA Weather Radio</b><em>FM · 24/7 forecasts and alerts</em></summary><div class="hamCard">
<table class="hamSteps">${row('WX 1–7', '162.400 · 162.425 · 162.450 · 162.475 · 162.500 · 162.525 · 162.550 MHz', 'Try each; the strongest is your local station.')}</table></div></details>

<details class="hRow"><summary><b>🚤 Marine VHF</b><em>FM · coasts, Great Lakes and big rivers</em></summary><div class="hamCard">
<table class="hamSteps">
${row('Ch 16', '156.800 MHz', 'Distress, safety and calling. The Coast Guard monitors it.')}
${row('Ch 22A', '157.100 MHz', 'Coast Guard information and safety broadcasts.')}
${row('Ch 13', '156.650 MHz', 'Bridge-to-bridge: freighters and drawbridges.')}
${row('Ch 9', '156.450 MHz', 'Recreational boater calling.')}
</table></div></details>

<details class="hRow"><summary><b>🛰 Space station & satellites</b><em>FM</em></summary><div class="hamCard">
<table class="hamSteps">
${row('ISS voice / SSTV', '145.800 MHz', 'During a pass (5–10 min), crew contacts with schools and slow-scan TV pictures. Pass times are listed online, so check before you lose internet.')}
${row('APRS', '144.390 MHz', 'Ham packet data (sounds like buzzing). Not voice, but proof that your radio receives.')}
</table></div></details>

<details class="hRow"><summary><b>📻 License-free radio services</b><em>FM · listen only on a ham radio</em></summary><div class="hamCard">
<table class="hamSteps">
${row('MURS 1–5', '151.820 · 151.880 · 151.940 · 154.570 · 154.600 MHz', 'Farms, businesses and some preppers.')}
${row('FRS/GMRS 1–7', '462.5625 – 462.7125 MHz (12.5 kHz apart)', 'Family walkie-talkies. In an emergency, channel 1 or 3 is a common first try.')}
${row('FRS 8–14', '467.5625 – 467.7125 MHz', 'Low-power walkie-talkies.')}
${row('FRS/GMRS 15–22', '462.550 – 462.725 MHz', 'GMRS repeaters listen on 467.xxx.')}
</table></div></details>

<details class="hRow"><summary><b>🚂 Railroad</b><em>FM</em></summary><div class="hamCard">
<p class="small">Railroads use about <b>159.8–161.6 MHz</b> in 15 kHz steps. Scan that range near a busy line to find the dispatcher and road channels. Some lines are switching to digital, which you can't hear.</p>
<p class="small"><b>Chicago, Kenosha, Racine and Milwaukee</b></p>
<table class="hamSteps">
${row('UP North (Metra)', '161.040 MHz', 'Union Pacific Kenosha Sub, Clybourn to Kenosha and on north (AAR 62). Metra UP-North trains and UP freight.')}
${row('UP North, Chicago', '160.890 MHz', 'Ogilvie to Clybourn (AAR 52).')}
${row('UP Milwaukee Sub', '160.485 MHz', 'Union Pacific freight line west of the lakeshore, north end (AAR 25).')}
${row('CPKC C&M Sub', '160.770 MHz', 'Chicago to Milwaukee through Sturtevant: Amtrak Hiawatha, Borealis, Empire Builder and CPKC freight (AAR 44).')}
${row('Chicago Union Station', '160.305 MHz', 'Station and approach (AAR 13).')}
${row('Metra Police', '160.605 MHz', 'Metra police control (AAR 33).')}
</table>
<p class="small"><b>CTA "L" trains (Chicago)</b> · UHF, set narrow FM</p>
<table class="hamSteps">
${row('Blue / Pink', '471.0375 MHz', 'Blue and Pink Line operations.')}
${row('Green / Orange', '471.0625 MHz', '')}
${row('Brown / Purple / Yellow', '471.0875 MHz', '')}
${row('Red', '471.1125 MHz', '')}
${row('Rail emergency', '470.9875 MHz', 'Emergency and power control.')}
</table></div></details>

<details class="hRow"><summary><b>🚒 Police, fire, EMS</b><em></em></summary><div class="hamCard">
<p class="small">Many agencies across the US are now <b>digital</b> (P25 and statewide trunked systems), which an ordinary FM radio can't decode. Some rural fire paging and county channels are still analog FM around 150–160 and 453–460 MHz. Search "[your county] scanner frequencies" while you have internet, and write down any analog ones.</p>
<p class="small"><b>Racine County</b></p>
<table class="hamSteps">
${row('Racine police (county F2)', '154.755 MHz', 'Racine County dispatch, police. Analog FM where you can hear it.')}
</table></div></details>`;
