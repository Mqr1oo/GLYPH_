// The GLYPH site on Cloudflare. Everything under /api/ is answered here;
// every other address is a static file from _site/ (tools/build-site.js).
//
// Activation. Every GLYPH needs an activation before its firmware works,
// and every buyer gets one code (tools/make-codes.js). The first GLYPH a
// code activates is written next to it in the database (D1, "glyph-licenses"),
// and from then on the code works for that GLYPH only. The activation is a
// signature over the GLYPH's chip ID, made with a key only this Worker holds;
// the firmware checks it with the public half built into it
// (Arduino/glyph_license.ino), so a copied firmware or a borrowed code does
// not unlock another GLYPH.
//
//   POST /api/check     {code}        -> {ok, used}       a code is genuine
//   POST /api/activate  {code, chip}  -> {ok, chip, license}
//   GET  /api/pubkey                  -> {key}            the public key, hex

const CORS = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET, POST, OPTIONS',
  'Access-Control-Allow-Headers': 'Content-Type',
};

// What the signature covers. The firmware builds the same text.
const LICENSE_PREFIX = 'GLYPH-LIC-1:';

// Codes are 16 characters from this alphabet (no 0/O, 1/I), shown in groups
// of four after "GLYPH-". Typing them in lower case or without dashes works.
const CODE_RE = /^[A-HJ-NP-Z2-9]{16}$/;
const CHIP_RE = /^[0-9A-F]{12}$/;

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (!url.pathname.startsWith('/api/')) return env.ASSETS.fetch(request);
    if (request.method === 'OPTIONS') return new Response(null, { status: 204, headers: CORS });
    try {
      if (url.pathname === '/api/pubkey' && request.method === 'GET') {
        const key = await signingKey(env);
        return json({ ok: true, key: key.publicHex });
      }
      if (url.pathname === '/api/check' && request.method === 'POST') return await check(request, env);
      if (url.pathname === '/api/activate' && request.method === 'POST') return await activate(request, env);
      return json({ ok: false, error: 'not-found' }, 404);
    } catch (e) {
      console.error(e && e.stack || e);
      return json({ ok: false, error: 'server' }, 500);
    }
  },
};

function json(body, status = 200) {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'Content-Type': 'application/json', 'Cache-Control': 'no-store', ...CORS },
  });
}

async function readBody(request) {
  try { return await request.json(); } catch (e) { return {}; }
}

// "glyph-abcd-efgh-..." -> "ABCDEFGH...", the prefix and dashes dropped.
function normaliseCode(raw) {
  let s = String(raw || '').toUpperCase().replace(/[^A-Z0-9]/g, '');
  if (s.startsWith('GLYPH') && s.length === 21) s = s.slice(5);
  return CODE_RE.test(s) ? s : null;
}

async function sha256Hex(text) {
  const buf = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text));
  return [...new Uint8Array(buf)].map(b => b.toString(16).padStart(2, '0')).join('');
}

async function findCode(env, code) {
  const hash = await sha256Hex(code);
  const row = await env.LICENSES.prepare('SELECT hash, chip, revoked FROM codes WHERE hash = ?')
    .bind(hash).first();
  return row;
}

async function check(request, env) {
  const { code } = await readBody(request);
  const c = normaliseCode(code);
  if (!c) return json({ ok: false, error: 'format' }, 400);
  const row = await findCode(env, c);
  if (!row) return json({ ok: false, error: 'unknown' }, 404);
  if (row.revoked) return json({ ok: false, error: 'revoked' }, 403);
  return json({ ok: true, used: !!row.chip });
}

async function activate(request, env) {
  const body = await readBody(request);
  const c = normaliseCode(body.code);
  const chip = String(body.chip || '').toUpperCase();
  if (!c) return json({ ok: false, error: 'format' }, 400);
  if (!CHIP_RE.test(chip)) return json({ ok: false, error: 'chip' }, 400);

  let row = await findCode(env, c);
  if (!row) return json({ ok: false, error: 'unknown' }, 404);
  if (row.revoked) return json({ ok: false, error: 'revoked' }, 403);
  if (!row.chip) {
    // Only if still unused: two GLYPHs activating at the same moment cannot
    // both take it.
    await env.LICENSES.prepare(
      'UPDATE codes SET chip = ?, activated_at = ? WHERE hash = ? AND chip IS NULL')
      .bind(chip, new Date().toISOString(), row.hash).run();
    row = await findCode(env, c);
  }
  if (row.chip !== chip) return json({ ok: false, error: 'used' }, 409);

  const key = await signingKey(env);
  const sig = await crypto.subtle.sign({ name: 'ECDSA', hash: 'SHA-256' }, key.privateKey,
    new TextEncoder().encode(LICENSE_PREFIX + chip));
  // WebCrypto gives r || s, 64 bytes: what the firmware reads.
  return json({ ok: true, chip, license: btoa(String.fromCharCode(...new Uint8Array(sig))) });
}

// The signing key, made once and kept in the database. INSERT OR IGNORE and
// a second read: two first requests at the same time end up with one key.
let cachedKey = null;
async function signingKey(env) {
  if (cachedKey) return cachedKey;
  let row = await env.LICENSES.prepare('SELECT private_jwk, public_raw FROM signing_key WHERE id = 1').first();
  if (!row) {
    const pair = await crypto.subtle.generateKey({ name: 'ECDSA', namedCurve: 'P-256' }, true, ['sign', 'verify']);
    const jwk = await crypto.subtle.exportKey('jwk', pair.privateKey);
    const raw = new Uint8Array(await crypto.subtle.exportKey('raw', pair.publicKey));
    const hex = [...raw].map(b => b.toString(16).padStart(2, '0')).join('');
    await env.LICENSES.prepare(
      'INSERT OR IGNORE INTO signing_key (id, private_jwk, public_raw, created_at) VALUES (1, ?, ?, ?)')
      .bind(JSON.stringify(jwk), hex, new Date().toISOString()).run();
    row = await env.LICENSES.prepare('SELECT private_jwk, public_raw FROM signing_key WHERE id = 1').first();
  }
  const privateKey = await crypto.subtle.importKey('jwk', JSON.parse(row.private_jwk),
    { name: 'ECDSA', namedCurve: 'P-256' }, false, ['sign']);
  cachedKey = { privateKey, publicHex: row.public_raw };
  return cachedKey;
}
