# Google Play listing

Paste these into Play Console → Grow → Store presence → Main store listing.

**App name (30 max):** GLYPH: Off-grid LoRa Messenger

**Short description (80 max):**
Message your team, share routes and send SOS where phones have no signal.

**Full description (4000 max):**

GLYPH is the companion app for the GLYPH handheld: a LoRa radio, GPS and
e-ink screen in a 3D-printed case that keeps your team talking where phones
have no signal. No SIM, no towers, no servers.

MESSAGES WITHOUT SIGNAL
• Text your team over LoRa, kilometres away, with no network at all.
• Team messages are encrypted with your team key (AES-256-GCM).
• See when a message went out on air, and when a teammate's GLYPH heard it.
• Messages hop through other GLYPHs. Leave one on a ridge in repeater mode
  and it carries everyone's messages further.

TEAM RADAR AND SOS
• Where every teammate is, on GLYPH's screen and on the phone map.
• SOS sends your position to every GLYPH in range, again and again, until
  you stop it, and shows as an alert on your team's phones.

ROUTES AND MAPS
• Draw a route or calculate one on foot, by bike or by car.
• Send it to GLYPH: it appears whole on the e-ink map, with the contour
  lines of the terrain, the distance left and an off-route warning.
• A detailed dark map for night use. Save an area, or a band along your
  route, to use it offline.
• Every track GLYPH records, kept on the phone and exportable as KML.

MORE
• Books on the e-ink screen: classic adventure novels included, or your own
  EPUB or TXT.
• Battery, satellites, temperature and humidity at a glance.
• Install GLYPH's firmware from the phone over USB-C, and update it over
  Wi-Fi. No computer needed.

PRIVACY
No account. Your messages and tracks never leave your phone and your GLYPH.
The app talks to your GLYPH over Bluetooth. Activating a GLYPH sends its code
and chip ID to us, once; maps, place search, automatic routes and app updates
use public services. All of it is in the privacy policy.

Requires a GLYPH device. Build your own: the case prints on any 3D printer
and the electronics plug together with no soldering.

**Category:** Communication
**Tags (pick in Console):** Messaging, Navigation, Outdoors
**Contact email:** a support address you read (shown publicly on the listing)
**Website:** https://github.com/Mqr1oo/GLYPH
**Privacy policy:** https://glyph.cinevacuceva256.workers.dev/privacy.html

## Graphics

| Asset | File | Play's rule |
| --- | --- | --- |
| App icon | `play-icon-512.png` | 512 × 512 PNG, 32-bit |
| Feature graphic | `feature-graphic-1024x500.png` | 1024 × 500 PNG or JPG, no alpha |
| Phone screenshots | `screenshots/01-…07-*.png` | 2–8, 1080 × 1920 here (9:16) |

Screenshots are made by `tools/store-shots.mjs` (the real app, a simulated
GLYPH, a fictional team in the Dolomites) and `tools/frames.py` (captions).
No tablet screenshots: the app is phone-only, portrait.

## Release notes (en-US, 500 max)

First release. Messages, team radar and SOS over LoRa; routes and offline
maps sent to GLYPH's e-ink map; books; firmware install over USB-C and
updates over Wi-Fi.
