#!/usr/bin/env node
// Makes GLYPH activation codes, one per buyer.
//
//   node tools/make-codes.js <how many> <batch name>
//   node tools/make-codes.js 50 backers-1
//
// Writes two files OUTSIDE the repository, in ../licenses/ next to it:
//
//   <batch>.csv   number, code, label: the codes to send, one per person.
//                 Keep it private. Anyone with a code can activate a GLYPH.
//   <batch>.sql   the same codes as SHA-256 hashes, for the database. The
//                 codes themselves never reach the server.
//
// Then load the .sql into the D1 database "glyph-licenses" (Cloudflare
// dashboard > D1 > glyph-licenses > Console, or `npx wrangler d1 execute
// glyph-licenses --remote --file <batch>.sql`). A code works from then on.
//
// A code is GLYPH- and 16 characters (80 random bits) from an alphabet with
// no 0/O or 1/I, in groups of four: GLYPH-K7QM-3XRA-WP9D-HT2E. The first
// GLYPH it activates keeps it (worker/index.js).

const crypto = require('crypto');
const fs = require('fs');
const path = require('path');

const ALPHABET = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';   // 32 characters

const count = parseInt(process.argv[2], 10);
const batch = String(process.argv[3] || '').trim();
if (!(count > 0 && count <= 5000) || !/^[a-z0-9][a-z0-9._-]{0,40}$/i.test(batch)) {
  console.error('usage: node tools/make-codes.js <1-5000> <batch-name>');
  process.exit(1);
}

const outDir = path.resolve(__dirname, '..', '..', 'licenses');
fs.mkdirSync(outDir, { recursive: true });
const csvPath = path.join(outDir, batch + '.csv');
const sqlPath = path.join(outDir, batch + '.sql');
if (fs.existsSync(csvPath) || fs.existsSync(sqlPath)) {
  console.error('A batch called "' + batch + '" exists already in ' + outDir + '. Pick another name.');
  process.exit(1);
}

const now = new Date().toISOString();
const seen = new Set();
const csv = ['number,code,label'];
const sql = ['-- ' + count + ' GLYPH activation codes, batch "' + batch + '", made ' + now + '.',
             '-- Hashes only: the codes are in ' + batch + '.csv.'];
for (let i = 1; i <= count; i++) {
  let raw;
  do {
    raw = '';
    for (let k = 0; k < 16; k++) raw += ALPHABET[crypto.randomInt(ALPHABET.length)];
  } while (seen.has(raw));
  seen.add(raw);
  const code = 'GLYPH-' + raw.match(/.{4}/g).join('-');
  const label = batch + ' #' + i;
  const hash = crypto.createHash('sha256').update(raw).digest('hex');
  csv.push(i + ',' + code + ',' + label);
  sql.push("INSERT OR IGNORE INTO codes (hash, label, created_at) VALUES ('" + hash + "', '"
           + label.replace(/'/g, "''") + "', '" + now + "');");
}
fs.writeFileSync(csvPath, csv.join('\n') + '\n');
fs.writeFileSync(sqlPath, sql.join('\n') + '\n');
console.log(count + ' codes:\n  ' + csvPath + '  (send these, keep private)\n  ' + sqlPath + '  (load into D1)');
