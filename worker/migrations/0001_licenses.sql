-- GLYPH activation codes (D1 database "glyph-licenses").
--
-- A code is never stored, only its SHA-256 (the code in capitals, without
-- dashes). The first GLYPH it activates is written next to it, and from then
-- on it activates that GLYPH only.
CREATE TABLE IF NOT EXISTS codes (
  hash         TEXT PRIMARY KEY,           -- SHA-256 hex of the normalised code
  label        TEXT NOT NULL DEFAULT '',   -- batch and number, e.g. "backers-1 #17"
  chip         TEXT,                       -- the GLYPH it activated: 12 hex digits
  created_at   TEXT NOT NULL,
  activated_at TEXT,
  revoked      INTEGER NOT NULL DEFAULT 0  -- 1: refused everywhere
);

-- The key that signs activations, made by the Worker the first time it is
-- needed (worker/index.js signingKey). Its public half is built into the
-- firmware, so it must never change: a new key would lock every GLYPH out.
CREATE TABLE IF NOT EXISTS signing_key (
  id          INTEGER PRIMARY KEY CHECK (id = 1),
  private_jwk TEXT NOT NULL,
  public_raw  TEXT NOT NULL,                -- 65 bytes, hex (04 || X || Y)
  created_at  TEXT NOT NULL
);
