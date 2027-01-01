// glyph-group.js - the private group: a standard Meshtastic channel that
// friends join by scanning a QR code with the Meshtastic app. Loaded after
// glyph.js. Firmware 01.01.27.4 and later ("grp" in SYS_CAPS,
// Arduino/glyph_group.ino):
//   CMD_GRP:<name>|<base64 key>, CMD_GRP:, CMD_GRP?   -> SYS_GRP:<name>|<base64 key>
//   CMD_CHAT:0|1|2                                     -> SYS_CHAT:0|1|2

let group = null;                   // {name, key: Uint8Array}
let chatMode = 0;                   // 0 public, 1 team, 2 group

const GROUP_LINK = 'https://meshtastic.org/e/?add=true#';
const groupB64 = bytes => btoa(String.fromCharCode(...bytes));
const groupBytes = b64 => Uint8Array.from(atob(b64), c => c.charCodeAt(0));
const groupNumber = (name, key) => [...new TextEncoder().encode(name), ...key].reduce((h, b) => h ^ b, 0);

// The link Meshtastic shares: a ChannelSet with one channel (key = 2, name = 3).
function groupLink(g) {
    const name = new TextEncoder().encode(g.name);
    const channel = [0x12, g.key.length, ...g.key, 0x1A, name.length, ...name];
    return GROUP_LINK + groupB64([0x0A, channel.length, ...channel])
        .replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

// Reads such a link; null when it holds no private channel. Of several
// channels the first one with a real key is taken.
function readGroupLink(text) {
    const m = String(text).trim().match(/#([A-Za-z0-9_\-+/=]+)$/);
    if (!m) return null;
    let b;
    try { b = groupBytes(m[1].replace(/-/g, '+').replace(/_/g, '/').replace(/=+$/, '')); } catch (e) { return null; }
    const fields = (buf) => {
        const out = [];
        let i = 0;
        const num = () => { let v = 0, s = 1, c; do { c = buf[i++]; v += (c & 127) * s; s *= 128; } while (c > 127 && i < buf.length); return v; };
        while (i < buf.length) {
            const k = num(), w = k & 7, f = Math.floor(k / 8);
            if (w === 0) num();
            else if (w === 2) { const n = num(); out.push([f, buf.subarray(i, i + n)]); i += n; }
            else if (w === 5) i += 4;
            else if (w === 1) i += 8;
            else return out;
        }
        return out;
    };
    for (const [f, ch] of fields(b)) {
        if (f !== 1) continue;
        const parts = fields(ch), key = (parts.find(p => p[0] === 2) || [])[1], name = (parts.find(p => p[0] === 3) || [])[1];
        if (key && name && (key.length === 16 || key.length === 32)) return { name: new TextDecoder().decode(name), key: Uint8Array.from(key) };
    }
    return null;
}

function newGroup(name) {
    const key = new Uint8Array(32);
    // 8 is the public channel's number and 0 means a private message.
    do crypto.getRandomValues(key); while ([0, 8].includes(groupNumber(name, key)));
    return { name, key };
}

// ------------------------------------------------------------ lines from GLYPH
function groupLine(val) {
    if (val.startsWith('SYS_CHAT:')) { confirmChannel(+val[9]); return true; }
    if (val.startsWith('SYS_GRP_ERR:')) { showToast('That group cannot be used. Try another name', 'error'); return true; }
    if (!val.startsWith('SYS_GRP:')) return false;
    const a = val.substring(8), bar = a.lastIndexOf('|');
    group = bar > 0 ? { name: a.substring(0, bar), key: groupBytes(a.substring(bar + 1)) } : null;
    document.getElementById('sec-grp-name').textContent = group ? group.name : 'Group';
    if (!group || !document.getElementById('group-dialog').open) {
        document.getElementById('group-qr').replaceChildren();
    } else renderGroupSheet();
    if (group && document.getElementById('group-dialog').open) document.getElementById('group-link').value='';
    syncComposer();
    return true;
}

function groupCaps() {
    const on = deviceCaps.has('grp');
    document.getElementById('sec-grp').classList.toggle('hidden', !on);
    if (on) setTimeout(() => sendCmd('CMD_GRP?', { quiet: true }), 1200);
}

function pickGroup() {
    if (!isConnected) { showToast('Connect GLYPH first', 'warning'); return; }
    if (group) requestChannel(2);
    else openGroup();
}

// ------------------------------------------------------------ the sheet
function openGroup() {
    renderGroupSheet();
    document.getElementById('group-dialog').showModal();
}
function closeGroup() { document.getElementById('group-dialog').close(); }
document.getElementById('group-dialog').addEventListener('close', () => {
    document.getElementById('group-qr').replaceChildren();
    document.getElementById('group-link').value = '';
});

function renderGroupSheet() {
    const has = !!group;
    document.getElementById('group-has').classList.toggle('hidden', !has);
    document.getElementById('group-none').classList.toggle('hidden', has);
    document.getElementById('group-title').textContent = has ? group.name : 'Private group';
    if (!has) { document.getElementById('group-qr').replaceChildren(); return; }
    drawCode('group-qr',groupLink(group),'QR code to join the group');
}

function drawCode(id,value,label) {
    const modules = toQR(value), n = Math.sqrt(modules.length);
    let d = '';
    for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) if (modules[y * n + x]) d += `M${x + 4} ${y + 4}h1v1h-1z`;
    document.getElementById(id).innerHTML =
        `<svg viewBox="0 0 ${n + 8} ${n + 8}" role="img" aria-label="${escapeHtml(label)}" shape-rendering="crispEdges"><path fill="#fff" d="M0 0h${n + 8}v${n + 8}H0z"/><path d="${d}"/></svg>`;
}

async function keepGroup(g) {
    if (!await sendCmd('CMD_GRP:' + g.name + '|' + groupB64(g.key))) showToast('GLYPH did not get it. Try again', 'error');
}

function createGroup() {
    const name = document.getElementById('group-name').value.replace(/[|\r\n]/g, ' ').trim();
    if (!name) { showToast('Give the group a name', 'warning'); return; }
    if (new TextEncoder().encode(name).length > 11) { showToast('The name is too long: 11 letters at most', 'warning'); return; }
    keepGroup(newGroup(name));
}

function joinGroup() {
    const g = readGroupLink(document.getElementById('group-link').value);
    if (!g || /[|\x00-\x1f]/.test(g.name) || new TextEncoder().encode(g.name).length > 11) { showToast('That is not a link to a private Meshtastic channel', 'warning'); return; }
    keepGroup(g);
}

function shareGroup() {
    const link = groupLink(group);
    if (navigator.share) navigator.share({ title: group.name, text: link }).catch(() => {});
    else copyText(link, 'Link copied');
}

function leaveGroup() {
    closeGroup();
    showConfirm('Leave ' + escapeHtml(group.name) + '?', 'GLYPH forgets its key. To come back you need the QR code or the link from someone in it.',
        () => sendCmd('CMD_GRP:'), 'Leave');
}
