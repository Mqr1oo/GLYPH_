// glyph-license.js - activating a GLYPH, and the code that installs its
// firmware. Loaded after glyph.js and glyph-device.js, whose globals
// (SITE_ORIGIN, fetchWithin, sendCmd, showToast, deviceCaps, ...) it uses.
//
// Every buyer gets one code (tools/make-codes.js), like GLYPH-K7QM-3XRA-WP9D-HT2E.
//  - Installing the firmware over USB-C asks for it once and checks it with
//    the activation server (POST /api/check).
//  - A GLYPH that is not activated says so on connect (SYS_LIC:none|<chip>).
//    The app sends the code and the chip ID to the server (POST /api/activate),
//    which keeps the code for the first GLYPH it activates and answers with a
//    signature for that chip; the app passes it on (CMD_LIC) and GLYPH checks
//    it itself (Arduino/glyph_license.ino).
// The code is kept on this phone, so a reinstall or a reset GLYPH activates
// again by itself. It needs internet once, the first time.

const LICENSE_API = SITE_ORIGIN + '/api';
const LICENSE_CODE_KEY = 'glyph_license_code';
const LICENSE_CHIPS_KEY = 'glyph_license_chips';
const LICENSE_CODE_RE = /^[A-HJ-NP-Z2-9]{16}$/;

let devChip = null;          // the connected GLYPH's chip ID, from SYS_LIC
let devLicensed = null;      // true / false once it said, null before
let licenseBusy = false;
let licenseAutoTried = false;   // one automatic try per link
let licenseSheetDismissed = false;

// "glyph-k7qm 3xra..." -> "K7QM3XRAWP9DHT2E", or null when it is not a code.
function normaliseLicenseCode(raw) {
    let s = String(raw || '').toUpperCase().replace(/[^A-Z0-9]/g, '');
    if (s.startsWith('GLYPH') && s.length === 21) s = s.slice(5);
    return LICENSE_CODE_RE.test(s) ? s : null;
}

function prettyLicenseCode(c) {
    return 'GLYPH-' + c.match(/.{4}/g).join('-');
}

function savedLicenseCode() {
    try { return normaliseLicenseCode(localStorage.getItem(LICENSE_CODE_KEY)); } catch (e) { return null; }
}

function saveLicenseCode(c) {
    try { localStorage.setItem(LICENSE_CODE_KEY, c); } catch (e) {}
}

// The GLYPHs this phone has seen activated, chip -> date.
function knownChips() {
    try { return JSON.parse(localStorage.getItem(LICENSE_CHIPS_KEY) || '{}') || {}; } catch (e) { return {}; }
}

function rememberChip(chip) {
    const all = knownChips();
    if (!all[chip]) all[chip] = new Date().toISOString().slice(0, 10);
    try { localStorage.setItem(LICENSE_CHIPS_KEY, JSON.stringify(all)); } catch (e) {}
}

// The server's answer, or an Error whose message says what to tell the user.
async function licenseCall(path, body) {
    let r;
    try {
        r = await fetchWithin(LICENSE_API + path, {
            method: 'POST', cache: 'no-store',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(body)
        }, 15000);
    } catch (e) {
        throw new Error(navigator.onLine
            ? 'The activation server did not answer. Try again in a moment.'
            : 'Checking the code needs internet, once. Connect and try again.');
    }
    let data = {};
    try { data = await r.json(); } catch (e) {}
    if (r.ok && data.ok) return data;
    throw new Error({
        format:  'A code looks like GLYPH-XXXX-XXXX-XXXX-XXXX.',
        unknown: 'That code does not exist. Check it letter by letter.',
        revoked: 'That code was cancelled. Ask whoever sold you the GLYPH.',
        used:    'That code already activated another GLYPH. Each code works for one GLYPH.',
        chip:    'GLYPH sent an ID the server did not accept.'
    }[data.error] || 'The activation server could not check the code. Try again later.');
}

// ---------------------------------------------------------------- install
// From the USB-C install screen (glyph.js startUsbFlash): true when a code
// this phone already has, or the one just typed, is genuine.
async function usbCodeOk() {
    if (savedLicenseCode()) return true;
    const input = document.getElementById('usb-code');
    const code = normaliseLicenseCode(input.value);
    if (!input.value.trim()) {
        setUsbNote('Enter the activation code that came with your GLYPH.', 'error');
        input.focus();
        return false;
    }
    if (!code) {
        setUsbNote('A code looks like GLYPH-XXXX-XXXX-XXXX-XXXX.', 'error');
        input.select();
        return false;
    }
    const btn = document.getElementById('btn-usb-flash');
    btn.disabled = true;
    btn.textContent = 'Checking…';
    try {
        await licenseCall('/check', { code });
    } catch (e) {
        setUsbNote(e.message, 'error');
        input.select();
        return false;
    } finally {
        btn.disabled = false;
        btn.textContent = 'Install';
    }
    saveLicenseCode(code);
    document.getElementById('usb-code-row').classList.add('hidden');
    input.value = '';
    setUsbNote('');
    return true;
}

function usbCodeKnown() { return !!savedLicenseCode(); }

// ---------------------------------------------------------------- activation
// SYS_LIC:<ok|none|bad>|<chip>, from CMD_STATE and after CMD_LIC.
function licenseLine(body) {
    const p = String(body).split('|');
    const state = (p[0] || '').trim();
    devChip = (p[1] || '').trim().toUpperCase() || null;

    if (state === 'ok') {
        const wasLocked = devLicensed === false;
        devLicensed = true;
        if (devChip) rememberChip(devChip);
        if (wasLocked || licenseBusy) {
            licenseBusy = false;
            closeLicenseSheet();
            showToast('GLYPH activated', 'success');
            // The rest of its state (setup, settings) comes now it is open.
            sendCmd('CMD_STATE', { quiet: true });
        }
    } else if (state === 'bad') {
        licenseBusy = false;
        devLicensed = false;
        licenseNote('GLYPH did not accept the activation. Update the app and try again.', 'error');
    } else {
        devLicensed = false;
        if (!licenseBusy) startActivation();
    }
    renderLicenseRow();
}

// A GLYPH that is not activated: with a code on this phone, activate it
// straight away; otherwise ask for one.
function startActivation() {
    const code = savedLicenseCode();
    if (code && !licenseAutoTried) {
        licenseAutoTried = true;
        activateWith(code, false);
        return;
    }
    if (!licenseSheetDismissed) openLicenseSheet();
}

async function activateWith(code, fromSheet) {
    if (!devChip) return;
    licenseBusy = true;
    if (fromSheet) setLicenseBusy(true);
    try {
        const r = await licenseCall('/activate', { code, chip: devChip });
        saveLicenseCode(code);
        const sent = await sendCmd('CMD_LIC:' + r.license, { quiet: true });
        if (!sent) throw new Error('GLYPH did not get the activation. Stay close and try again.');
        // GLYPH answers SYS_LIC:ok (licenseLine closes the sheet).
        setTimeout(() => {
            if (licenseBusy) {
                licenseBusy = false;
                setLicenseBusy(false);
                licenseNote('GLYPH did not answer. Stay close to it and try again.', 'error');
            }
        }, 8000);
    } catch (e) {
        licenseBusy = false;
        setLicenseBusy(false);
        if (!fromSheet) openLicenseSheet();
        licenseNote(e.message, 'error');
    }
}

function licenseOnConnected() {
    devChip = null;
    devLicensed = null;
    licenseBusy = false;
    licenseAutoTried = false;
    licenseSheetDismissed = false;
    renderLicenseRow();
}

function licenseOnDisconnected() {
    licenseBusy = false;
    closeLicenseSheet();
    devChip = null;
    devLicensed = null;
    renderLicenseRow();
}

// ---------------------------------------------------------------- sheet
function openLicenseSheet() {
    const el = document.getElementById('lic-setup');
    if (!el || el.classList.contains('show')) return;
    document.getElementById('lic-chip').textContent = devChip || '…';
    const input = document.getElementById('lic-code');
    const saved = savedLicenseCode();
    input.value = saved ? prettyLicenseCode(saved) : '';
    licenseNote('');
    setLicenseBusy(false);
    el.classList.add('show');
    el.setAttribute('aria-hidden', 'false');
}

function closeLicenseSheet() {
    const el = document.getElementById('lic-setup');
    if (!el) return;
    el.classList.remove('show');
    el.setAttribute('aria-hidden', 'true');
}

function laterLicenseSheet() {
    licenseSheetDismissed = true;
    closeLicenseSheet();
}

function submitLicenseSheet() {
    if (licenseBusy) return;
    const input = document.getElementById('lic-code');
    const code = normaliseLicenseCode(input.value);
    if (!code) {
        licenseNote(input.value.trim() ? 'A code looks like GLYPH-XXXX-XXXX-XXXX-XXXX.'
                                       : 'Enter the activation code that came with your GLYPH.', 'error');
        input.focus();
        return;
    }
    if (!isConnected || !devChip) {
        licenseNote('Connect to GLYPH first: tap the logo at the top.', 'error');
        return;
    }
    activateWith(code, true);
}

function licenseNote(text, kind) {
    const el = document.getElementById('lic-note');
    if (!el) return;
    el.textContent = text || '';
    el.className = 'setup-error' + (text ? '' : ' hidden') + (kind && kind !== 'error' ? ' ' + kind : '');
}

function setLicenseBusy(on) {
    const btn = document.getElementById('btn-lic');
    if (!btn) return;
    btn.disabled = on;
    btn.textContent = on ? 'Activating…' : 'Activate';
}

// Control > Device: which GLYPH this is, and whether it is activated.
function renderLicenseRow() {
    const row = document.getElementById('row-chip');
    if (!row) return;
    renderDeviceGroup();   // the Device section shows once the ID is known
    row.classList.toggle('hidden', !devChip);
    if (!devChip) return;
    document.getElementById('dev-chip-sub').textContent = devChip;
    const val = document.getElementById('dev-chip');
    val.textContent = devLicensed ? 'Activated' : 'Activate';
    val.className = 'action-val' + (devLicensed ? ' good' : ' warn');
}

function licenseRowTap() {
    if (devLicensed === false) { licenseSheetDismissed = false; openLicenseSheet(); }
    else if (devChip) copyText(devChip, 'GLYPH ID copied');
}

document.getElementById('lic-code').addEventListener('keydown', e => {
    if (e.key === 'Enter') { e.preventDefault(); submitLicenseSheet(); }
});
