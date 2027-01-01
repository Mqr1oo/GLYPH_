// glyph-sats.js - LoRa satellites: where they are, when they pass, and the
// medical card. Loaded after glyph.js, whose globals it uses.
//
// The orbits come from CelesTrak whenever there is internet (at most every
// 6 hours), are kept for offline use, and go to GLYPH (firmware with "sat" in
// SYS_CAPS), which then works alone: Arduino/glyph_satellite.ino lists the
// lines. The sums are the same as in Arduino/glyph_orbit_core.h; change both.

// Radio settings as TinyGS lists them. Those above 800 MHz are in GLYPH's
// band; the others are only followed.
const SATELLITES = [
    { id: 67264, name: 'KOSAR 1.5', tab: 'Kosar', mhz: 863.4,   bw: 125, sf: 11, cr: 5, sync: '34' },
    { id: 66683, name: '6GSTARLAB', tab: '6GStar', mhz: 865.034, bw: 250, sf: 9,  cr: 5, sync: '12' },
    { id: 60524, name: 'CONNECTA IOT-4', tab: 'Connecta', mhz: 869.525, bw: 125, sf: 10, cr: 5, sync: '12' },
    { id: 57179, name: 'NORBY-2', tab: 'Norby', mhz: 436.5,   bw: 250, sf: 10, cr: 5, sync: '12' }
];
const SAT_STORE = 'glyph_sat_orbits';
const SAT_REFRESH_MS = 6 * 3600 * 1000;
const SAT_MIN_EL = 10;

let satOrbits = {};                 // id -> elements
let satFetchedAt = 0;
let satChosen = 0;
let satHeardLog = [];
let satPassCache = {};              // id -> {key, passes}
let satTrack = null;
let satSentKey = '';

try {
    const kept = JSON.parse(localStorage.getItem(SAT_STORE) || '{}');
    satOrbits = kept.orbits || {};
    satFetchedAt = kept.at || 0;
} catch (e) { /* nothing kept yet */ }

// ------------------------------------------------------------ orbits
const SRAD = Math.PI / 180, S_MU = 398600.8, S_RE = 6378.135, S_J2 = 1.082616e-3;
const satWrap = a => { a %= 2 * Math.PI; return a < 0 ? a + 2 * Math.PI : a; };

function satPosition(e, t) {
    const dt = t - e.epoch, day = dt / 86400;
    const i = e.incl * SRAD, ci = Math.cos(i), si = Math.sin(i), ec = e.ecc;
    const nk = e.n * 2 * Math.PI / 86400;
    const a1 = Math.cbrt(S_MU / (nk * nk)), beta2 = 1 - ec * ec;
    const k = 0.75 * S_J2 * (S_RE / a1) ** 2 * (3 * ci * ci - 1) / (beta2 * Math.sqrt(beta2));
    const a0 = a1 * (1 - k / 3 - k * k - 134 / 81 * k * k * k);
    const n0 = nk / (1 + k * (a1 / a0) ** 2);
    const a = Math.cbrt(S_MU / (n0 * n0)) * (1 - 4 / 3 * e.ndot * day / e.n);
    const pr = S_RE / (a * beta2), q = 1.5 * S_J2 * pr * pr * n0;
    const raan = e.raan * SRAD - q * ci * dt;
    const argp = e.argp * SRAD + q * (2 - 2.5 * si * si) * dt;
    const M = satWrap(e.ma * SRAD + nk * dt + 2 * Math.PI * e.ndot * day * day);
    let E = M;
    for (let it = 0; it < 6; it++) E -= (E - ec * Math.sin(E) - M) / (1 - ec * Math.cos(E));
    let r = a * (1 - ec * Math.cos(E));
    let u = argp + Math.atan2(Math.sqrt(beta2) * Math.sin(E), Math.cos(E) - ec);
    const h = 0.5 * S_J2 * pr * pr, c2u = Math.cos(2 * u), s2u = Math.sin(2 * u);
    r = r * (1 - 1.5 * h * (3 * ci * ci - 1)) + 0.5 * h * a * beta2 * (1 - ci * ci) * c2u;
    u -= 0.25 * h * (7 * ci * ci - 1) * s2u;
    const node = raan + 1.5 * h * ci * s2u, inc = i + 1.5 * h * ci * si * c2u;
    const cn = Math.cos(node), sn = Math.sin(node), cu = Math.cos(u), su = Math.sin(u), cinc = Math.cos(inc);
    const x = r * (cu * cn - su * cinc * sn), y = r * (cu * sn + su * cinc * cn);
    const g = satWrap((280.46061837 + 360.98564736629 * (t / 86400 - 10957.5)) * SRAD);
    return [x * Math.cos(g) + y * Math.sin(g), -x * Math.sin(g) + y * Math.cos(g), r * su * Math.sin(inc)];
}

function satLook(e, t, place) {
    const s = satPosition(e, t), la = place.lat * SRAD, lo = place.lng * SRAD;
    const f = 1 / 298.26, e2 = f * (2 - f), N = S_RE / Math.sqrt(1 - e2 * Math.sin(la) ** 2);
    const d = [s[0] - N * Math.cos(la) * Math.cos(lo), s[1] - N * Math.cos(la) * Math.sin(lo), s[2] - N * (1 - e2) * Math.sin(la)];
    const south = Math.sin(la) * Math.cos(lo) * d[0] + Math.sin(la) * Math.sin(lo) * d[1] - Math.cos(la) * d[2];
    const east = -Math.sin(lo) * d[0] + Math.cos(lo) * d[1];
    const up = Math.cos(la) * Math.cos(lo) * d[0] + Math.cos(la) * Math.sin(lo) * d[1] + Math.sin(la) * d[2];
    const km = Math.hypot(...d);
    return {
        km, el: Math.asin(up / km) / SRAD, az: satWrap(Math.atan2(east, -south)) / SRAD,
        lat: Math.atan2(s[2], Math.hypot(s[0], s[1]) * (1 - e2)) / SRAD, lng: Math.atan2(s[1], s[0]) / SRAD
    };
}

// Every pass above SAT_MIN_EL in the next days, one under way included.
function satFindPasses(e, from, days, place) {
    const el = t => satLook(e, t, place).el, out = [], limit = from + days * 86400;
    const cross = (a, b) => {
        const up = el(b) > SAT_MIN_EL;
        for (let i = 0; i < 9; i++) { const m = (a + b) / 2; if ((el(m) > SAT_MIN_EL) === up) b = m; else a = m; }
        return (a + b) / 2;
    };
    let t = from;
    if (el(t) > SAT_MIN_EL) while (el(t) > SAT_MIN_EL && from - t < 1800) t -= 30;
    while (t < limit && out.length < 30) {
        const now = el(t);
        if (now > SAT_MIN_EL || el(t + 30) <= SAT_MIN_EL) { t += now < -25 ? 180 : 30; continue; }
        const start = cross(t, t + 30);
        let u = t + 30;
        while (el(u) > SAT_MIN_EL && u - start < 1800) u += 30;
        const end = cross(u - 30, u);
        let a = start, b = end;
        for (let i = 0; i < 14; i++) { const m1 = a + (b - a) / 3, m2 = b - (b - a) / 3; if (el(m1) < el(m2)) a = m1; else b = m2; }
        const top = (a + b) / 2;
        out.push({ start, top, end, max: el(top), azIn: satLook(e, start, place).az, azOut: satLook(e, end, place).az });
        t = u;
    }
    return out;
}

// ------------------------------------------------------------ where, when
// The real place when one is known. Until then the middle of Romania for a
// phone on Romanian time: right to a minute or two, and said so on the card.
function satKnownPlace() {
    if (lastDeviceFix) return lastDeviceFix;
    try { return JSON.parse(localStorage.getItem('glyph_sat_place')); } catch (e) { return null; }
}
function satPlace() {
    const p = satKnownPlace();
    if (p) return p;
    return Intl.DateTimeFormat().resolvedOptions().timeZone === 'Europe/Bucharest' ? { lat: 45.94, lng: 24.97 } : null;
}

function satPasses(s) {
    const e = satOrbits[s.id], place = satPlace();
    if (!e || !place) return [];
    const now = Date.now() / 1000;
    const key = [e.epoch, place.lat.toFixed(1), place.lng.toFixed(1)].join();
    let c = satPassCache[s.id];
    if (!c || c.key !== key || now - c.at > 6 * 3600) {
        c = satPassCache[s.id] = { key, at: now, passes: satFindPasses(e, now, 3, place) };
    }
    return c.passes.filter(p => p.end > now);
}

async function refreshSatellites(byHand) {
    if (!byHand && Date.now() - satFetchedAt < SAT_REFRESH_MS && SATELLITES.every(s => satOrbits[s.id])) return;
    let got = 0;
    for (const s of SATELLITES) {
        try {
            const r = await fetch('https://celestrak.org/NORAD/elements/gp.php?CATNR=' + s.id + '&FORMAT=JSON',
                { signal: AbortSignal.timeout(15000), cache: 'no-store' });
            if (!r.ok) continue;
            const g = (await r.json())[0];
            const e = { epoch: Date.parse(g.EPOCH + 'Z') / 1000, incl: +g.INCLINATION, raan: +g.RA_OF_ASC_NODE,
                ecc: +g.ECCENTRICITY, argp: +g.ARG_OF_PERICENTER, ma: +g.MEAN_ANOMALY, n: +g.MEAN_MOTION, ndot: +g.MEAN_MOTION_DOT };
            if (Object.values(e).some(v => !isFinite(v))) continue;
            satOrbits[s.id] = e;
            got++;
        } catch (e) { /* offline, or the satellite is missing: the kept orbit stays */ }
    }
    if (got) {
        satFetchedAt = Date.now();
        try { localStorage.setItem(SAT_STORE, JSON.stringify({ at: satFetchedAt, orbits: satOrbits })); } catch (e) { /* full */ }
        sendSatellites();
    }
    if (byHand) showToast(got ? 'Orbits updated' : 'Could not download the orbits. Is there internet?', got ? 'success' : 'warning');
    renderSatellites();
}

// The list goes to GLYPH when it connects and when the orbits are new.
async function sendSatellites() {
    if (!deviceCaps.has('sat')) return;
    const list = SATELLITES.filter(s => satOrbits[s.id]);
    if (!list.length) return;
    const key = list.map(s => satOrbits[s.id].epoch).join();
    const place = satKnownPlace();             // never a guess on GLYPH
    if (place) await sendCmd('CMD_SATPOS:' + place.lat.toFixed(4) + '|' + place.lng.toFixed(4), { quiet: true });
    if (key !== satSentKey) {
        await sendCmd('CMD_SATCLR', { quiet: true });
        for (let i = 0; i < list.length; i++) {
            const s = list[i], e = satOrbits[s.id];
            await sendCmd('CMD_SAT:' + [i, s.name, s.mhz, s.bw, s.sf, s.cr, s.sync, e.epoch.toFixed(1), e.incl, e.raan,
                e.ecc.toFixed(7), e.argp, e.ma, e.n.toFixed(8), e.ndot.toFixed(8)].join('|'), { quiet: true });
        }
        if (await sendCmd('CMD_SATEND', { quiet: true })) satSentKey = key;
    }
    sendCmd('CMD_SATS', { quiet: true });
}

// ------------------------------------------------------------ lines from GLYPH
function satLine(val) {
    if (val.startsWith('SYS_MED')) return medLine(val);
    if (!val.startsWith('SYS_SAT')) return false;
    if (val.startsWith('SYS_SATAUTO:')) document.getElementById('sw-satauto').checked = val.endsWith('1');
    else if (val.startsWith('SYS_SATON:')) document.getElementById('sat-status').textContent = 'GLYPH is listening now';
    else if (val === 'SYS_SATOFF') document.getElementById('sat-status').textContent = '';
    else if (val.startsWith('SYS_SATRX:')) {
        const p = val.substring(10).split('|');
        satHeardLog.unshift({ name: p[0], rssi: p[1], snr: p[2], len: p[3], hex: p[4] || '', at: Date.now() });
        satHeardLog = satHeardLog.slice(0, 20);
        showToast('Heard ' + p[0] + ' from space!', 'success');
        renderSatellites();
    }
    return true;
}

function satCaps() {
    satSentKey = '';                            // another GLYPH, or one that restarted
    const sat = deviceCaps.has('sat'), med = deviceCaps.has('med');
    document.getElementById('row-satauto').classList.toggle('hidden', !sat);
    document.getElementById('card-medical').classList.toggle('hidden', !med);
    if (sat) setTimeout(() => refreshSatellites(false).then(sendSatellites), 2500);
    if (med) setTimeout(() => sendCmd('CMD_MED?', { quiet: true }), 1800);
}

function toggleSatAuto(input) {
    const on = input.checked;
    input.checked = !on;                        // GLYPH answers with SYS_SATAUTO
    sendCmd('CMD_SATAUTO:' + (on ? 1 : 0));
}

// ------------------------------------------------------------ the card
const satDir = az => ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][Math.round(az / 45) % 8];
const satClock = t => new Date(t * 1000).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
function satWait(s) {
    const m = Math.floor(s / 60);
    return m >= 60 ? Math.floor(m / 60) + ' h ' + (m % 60) + ' min' : m >= 1 ? m + ' min' : Math.floor(s) + ' s';
}
function satDay(t) {
    const d = new Date(t * 1000), days = Math.round((new Date(d).setHours(0, 0, 0, 0) - new Date().setHours(0, 0, 0, 0)) / 864e5);
    return days === 0 ? 'Today' : days === 1 ? 'Tomorrow' : d.toLocaleDateString([], { weekday: 'long' });
}

function renderSatellites() {
    const tabs = document.getElementById('sat-tabs');
    if (!tabs) return;
    const s = SATELLITES[satChosen], e = satOrbits[s.id], place = satPlace(), now = Date.now() / 1000;
    if (!tabs.children.length) {
        SATELLITES.forEach((x, i) => {
            const b = document.createElement('button');
            b.textContent = x.tab;
            b.addEventListener('click', () => { satChosen = i; renderSatellites(); });
            tabs.appendChild(b);
        });
    }
    [...tabs.children].forEach((b, i) => b.classList.toggle('active', i === satChosen));
    const big = document.getElementById('sat-big'), sub = document.getElementById('sat-sub');
    const arc = document.getElementById('sat-arc'), dot = document.getElementById('sat-dot'), list = document.getElementById('sat-passes');
    arc.setAttribute('points', '');
    dot.classList.add('hidden');
    document.getElementById('sat-age').textContent = satFetchedAt ? 'Orbits from ' + agoText(Date.now() - satFetchedAt).replace('now', 'just now') : '';
    document.getElementById('sat-name').textContent = s.name;
    document.getElementById('sat-place').textContent = satKnownPlace() ? '' : place ? 'now: the middle of Romania' : 'needed for the times';
    drawSatsOnMap(now);
    if (!e || !place) {
        big.textContent = !e ? 'No orbits yet' : 'Where are you?';
        sub.textContent = !e ? 'They download by themselves when there is internet.' : 'Connect GLYPH outdoors, or use the centre of the map.';
        list.textContent = '';
        return;
    }
    const passes = satPasses(s), p = passes[0], o = satLook(e, now, place);
    const xy = l => {
        const r = 90 * (90 - Math.max(0, l.el)) / 90, a = l.az * SRAD;
        return [(100 + r * Math.sin(a)).toFixed(1), (100 - r * Math.cos(a)).toFixed(1)];
    };
    if (p) {
        const pts = [];
        for (let k = 0; k <= 24; k++) pts.push(xy(satLook(e, p.start + (p.end - p.start) * k / 24, place)).join());
        arc.setAttribute('points', pts.join(' '));
    }
    if (o.el > 0) {
        const c = xy(o);
        dot.setAttribute('cx', c[0]);
        dot.setAttribute('cy', c[1]);
        dot.classList.remove('hidden');
    }
    const up = p && p.start <= now;
    big.textContent = up ? 'Overhead, ' + Math.round(o.el) + '° up in the ' + satDir(o.az) : p ? 'Rises in ' + satWait(p.start - now) : 'No pass in 3 days';
    sub.textContent = p ? (up ? 'until ' + satClock(p.end) : satClock(p.start) + ', ' + satDir(p.azIn) + ' to ' + satDir(p.azOut)) + ', up to ' + Math.round(p.max) + '°'
        : Math.round(o.km).toLocaleString() + ' km away';
    list.textContent = '';
    passes.slice(0, 4).forEach(q => {
        const d = document.createElement('div');
        d.className = 'row sat-pass' + (q.max >= 40 ? ' good' : '');
        d.innerHTML = `<span class="row-label"><span>${escapeHtml(satDay(q.start))} ${satClock(q.start)}<span class="sub">${satDir(q.azIn)} to ${satDir(q.azOut)}, `
            + `${Math.max(1, Math.round((q.end - q.start) / 60))} min</span></span></span><span class="row-value">${Math.round(q.max)}°</span>`;
        list.appendChild(d);
    });
    satHeardLog.slice(0, 3).forEach(h => {
        const d = document.createElement('div');
        d.className = 'row';
        d.innerHTML = `<span class="row-label"><span>Heard ${escapeHtml(h.name)}<span class="sub">${escapeHtml(h.len)} bytes, ${escapeHtml(h.rssi)} dBm, ${agoText(Date.now() - h.at)}</span></span></span>`;
        list.appendChild(d);
    });
}

// Without a GPS fix the middle of the map stands for where we are.
function useMapAsPlace() {
    if (typeof map === 'undefined' || !map) { switchTab('tab-map'); showToast('Move the map to where you are, then tap again', 'warning'); return; }
    const c = map.getCenter();
    localStorage.setItem('glyph_sat_place', JSON.stringify({ lat: c.lat, lng: c.lng }));
    renderSatellites();
    sendSatellites();
}

function toggleSatCard() {
    const open = document.getElementById('sat-more').classList.toggle('hidden') === false;
    document.getElementById('sat-foot').classList.toggle('hidden', !open);
    document.getElementById('sat-toggle').setAttribute('aria-expanded', open);
}

// ------------------------------------------------------------ on the map
// Every satellite at once; the chosen one with its path and the area that can
// hear it. A tap on another one chooses it.
let satOnMap = false, satPins = {}, satArea = null;

function showSatOnMap() {
    satOnMap = true;
    switchTab('tab-map');
    setTimeout(() => {
        if (!SATELLITES.some(s => satOrbits[s.id])) { showToast('No orbits yet: connect to the internet', 'warning'); refreshSatellites(true); return; }
        const place = satPlace();
        if (map) map.setView([20, place ? place.lng : 20], 1);
        renderSatellites();
    }, 400);
}

function hideSatMap() {
    satOnMap = false;
    Object.values(satPins).concat(satTrack || [], satArea || []).forEach(l => l.remove());
    satPins = {};
    satTrack = satArea = null;
    document.getElementById('sat-chip').classList.add('hidden');
}

// A line over the 180th meridian is cut there, or it would cross the map.
function satSplit(points) {
    const parts = [[]];
    points.forEach(p => {
        const last = parts[parts.length - 1], prev = last[last.length - 1];
        if (prev && Math.abs(prev[1] - p[1]) > 180) parts.push([]);
        parts[parts.length - 1].push(p);
    });
    return parts;
}

// The edge of the area where the satellite is above the horizon.
function satFootprint(e, now) {
    const s = satPosition(e, now), r = Math.hypot(...s), c = Math.acos(S_RE / r);
    const la = Math.asin(s[2] / r), lo = Math.atan2(s[1], s[0]), out = [];
    for (let b = 0; b <= 360; b += 6) {
        const a = b * SRAD, lat = Math.asin(Math.sin(la) * Math.cos(c) + Math.cos(la) * Math.sin(c) * Math.cos(a));
        const lng = lo + Math.atan2(Math.sin(a) * Math.sin(c) * Math.cos(la), Math.cos(c) - Math.sin(la) * Math.sin(lat));
        out.push([lat / SRAD, satWrap(lng + Math.PI) / SRAD - 180]);
    }
    return out;
}

function drawSatsOnMap(now) {
    if (!satOnMap || typeof map === 'undefined' || !map) return;
    const at0 = { lat: 0, lng: 0 };                     // only the point below matters here
    SATELLITES.forEach((s, i) => {
        const e = satOrbits[s.id];
        if (!e) return;
        const o = satLook(e, now, at0), on = i === satChosen;
        const icon = L.divIcon({ className: '', iconSize: [30, 30], iconAnchor: [15, 15],
            html: `<div class="sat-pin${on ? ' on' : ''}${s.mhz < 800 ? ' deaf' : ''}"><i></i><span>${escapeHtml(s.tab)}</span></div>` });
        if (satPins[s.id]) satPins[s.id].setLatLng([o.lat, o.lng]).setIcon(icon);
        else satPins[s.id] = L.marker([o.lat, o.lng], { icon, title: s.name }).addTo(map)
            .on('click', () => { satChosen = i; renderSatellites(); });
    });
    const s = SATELLITES[satChosen], e = satOrbits[s.id];
    if (!e) return;
    const path = [];
    for (let m = 0; m <= 95; m++) { const l = satLook(e, now + m * 60, at0); path.push([l.lat, l.lng]); }
    const track = satSplit(path), area = satSplit(satFootprint(e, now));
    if (satTrack) { satTrack.setLatLngs(track); satArea.setLatLngs(area); }
    else {
        satTrack = L.polyline(track, { color: '#FF9F0A', weight: 2, dashArray: '4 6', interactive: false }).addTo(map);
        satArea = L.polyline(area, { color: '#FF9F0A', weight: 1.5, opacity: .8, interactive: false }).addTo(map);
    }
    const p = satPasses(s)[0];
    document.getElementById('sat-chip-name').textContent = s.name;
    document.getElementById('sat-chip-text').textContent = !p ? 'No pass in 3 days' : p.start <= now
        ? 'Overhead until ' + satClock(p.end) : 'Over you in ' + satWait(p.start - now);
    document.getElementById('sat-chip').classList.remove('hidden');
}

setInterval(() => { if (!document.hidden) renderSatellites(); }, 2000);
setInterval(() => refreshSatellites(false), 30 * 60 * 1000);
window.addEventListener('online', () => refreshSatellites(false));
setTimeout(() => { renderSatellites(); refreshSatellites(false); }, 1500);

// ------------------------------------------------------------ medical card
const medSaved = ['', '', '', '', ''];          // as GLYPH has them

function medLine(val) {
    if (val.startsWith('SYS_MED:')) {
        const f = +val[8], input = document.getElementById('med-' + f);
        medSaved[f] = val.substring(10);
        if (input && document.activeElement !== input) input.value = medSaved[f];
        medSummary();
    }
    return true;
}

function medSummary() {
    const filled = medSaved.slice(1).some(Boolean);
    document.getElementById('med-title').textContent = filled ? (medSaved[0] || 'Medical card') + (medSaved[1] ? ' · ' + medSaved[1] : '') : 'Fill it in';
    document.getElementById('med-summary').textContent = filled ? 'saved on GLYPH, tap to change it' : 'shown on GLYPH when the battery runs out';
}

// Closed it is one row; what was not saved goes back to what GLYPH has.
function openMedical(open) {
    document.getElementById('med-closed').classList.toggle('hidden', open);
    document.getElementById('med-open').classList.toggle('hidden', !open);
    document.getElementById('med-foot').classList.toggle('hidden', !open);
    if (!open) medSaved.forEach((v, f) => { document.getElementById('med-' + f).value = v; });
}

async function saveMedical() {
    const btn = document.getElementById('btn-med-save');
    btn.disabled = true;
    try {
        if (document.activeElement) document.activeElement.blur();
        for (let f = 0; f < 5; f++) {
            const text = document.getElementById('med-' + f).value.replace(/[\r\n|]+/g, ' ').trim();
            if (!await sendCmd('CMD_MED:' + f + ':' + text)) { showToast('Not saved: GLYPH did not get it', 'error'); return; }
            medSaved[f] = text;
        }
        medSummary();
        openMedical(false);
        sendCmd('CMD_MEDSHOW', { quiet: true });
        showToast('Saved. GLYPH is showing it now', 'success');
    } finally { btn.disabled = false; }
}
