# Activation codes

Every GLYPH needs an activation before its firmware works. Every buyer or
backer gets **one code**, like `GLYPH-K7QM-3XRA-WP9D-HT2E`. The first GLYPH it
activates keeps it: the same code then works again for that GLYPH (after a
reset, a new phone, a reinstall), and for no other.

| Part | Where |
|---|---|
| Server | `worker/index.js`, on the Cloudflare Worker `glyph` (`/api/check`, `/api/activate`, `/api/pubkey`) |
| Database | Cloudflare D1 `glyph-licenses`: table `codes` (SHA-256 of each code, label, chip, dates, revoked) and `signing_key` |
| Firmware | `Arduino/glyph_license.ino` (public key, locked screen, `CMD_LIC`) and `glyph_license_core.h` (the check) |
| App | `dashboard/glyph-license.js` (USB install code, activation sheet, Control › Device › GLYPH ID) |

## Make codes

```bash
node tools/make-codes.js 50 backers-1
```

This writes two files to `../licenses/`, outside the repository:

- `backers-1.csv`: number, code, label. **The codes to send. Keep this file private.**
- `backers-1.sql`: the same codes as SHA-256 hashes. The codes themselves never reach the server.

Load the `.sql` into the database. Either paste it into **Cloudflare dashboard › Storage & Databases › D1 › glyph-licenses › Console**, or run:

```bash
npx wrangler d1 execute glyph-licenses --remote --file ../licenses/backers-1.sql
```

The codes work from that moment. Send each person one line of the `.csv`,
by email or on a card in the box. Note who got which number, so you can
help them later.

## Everyday jobs (D1 console)

See who used what:

```sql
SELECT label, chip, activated_at, revoked FROM codes ORDER BY label;
```

Someone changed their GLYPH (a broken board): free the code, and it activates the next GLYPH it is used on:

```sql
UPDATE codes SET chip = NULL, activated_at = NULL WHERE label = 'backers-1 #17';
```

Cancel a code (refunded, leaked):

```sql
UPDATE codes SET revoked = 1 WHERE label = 'backers-1 #17';
```

A GLYPH that is already activated keeps working after its code is
cancelled: its activation is stored on it. Cancelling stops new activations.

## Never

- **Never change or delete the row in `signing_key`.** Its public half is built
  into every firmware. A new key means no GLYPH accepts new activations until
  a firmware with the new key is published, and every GLYPH that is reset
  needs that firmware first.
- Never commit the `.csv` files or put codes in the public repository.

## Limits

The firmware checks the activation itself, so copying the firmware to
another GLYPH does not work, and a code works for one GLYPH. Someone who
takes the firmware apart and patches the check out could still run it:
that needs ESP32 Secure Boot and flash encryption, which also lock the
board to signed firmware.
