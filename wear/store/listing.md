# Google Play listing: GLYPH Watch

GLYPH Watch (`com.mqr1oo.glyph.watch`) is its own app on Play, separate from
the phone app (`com.mqr1oo.glyph`). Create it in Play Console as a new app,
then Test and release → Advanced settings → Form factors → Add form factor →
Wear OS, and upload `app-release.aab` to the Wear OS track. The listing text
below goes into Grow → Store presence → Main store listing.

**App name (30 max):** GLYPH Watch

**Short description (80 max):**
Your GLYPH team on your wrist: radar, messages and SOS, even with no signal.

**Full description (4000 max):**

GLYPH Watch links your Wear OS watch straight to your GLYPH handheld over
Bluetooth. It keeps working with your phone off or in the pack: everything
travels between GLYPHs over LoRa, with no SIM, no towers and no servers.

TEAM ON YOUR WRIST
• A radar with every teammate GLYPH has heard, by distance and direction.
  The top of the watch is the way you face.
• Pick a teammate and follow one big arrow; the watch taps your wrist when
  you face them.
• "Who hears me?": a range ping. Every answer says how well it was heard.

MESSAGES AND SOS
• Read the team's messages and see who heard yours.
• Reply with a quick answer, by voice or with the keyboard.
• Hold to start GLYPH's SOS. A teammate's SOS vibrates hard and shows who,
  how far, and the way there.

GLYPH'S CONTROLS
• Power mode (Normal, Eco, Stealth, Repeater), team encryption and track
  recording.
• GLYPH's three buttons, and shortcuts to its map, messenger, clock, team
  and books.
• Read the book open on GLYPH, page by page, on the watch.

STATUS AT A GLANCE
• GLYPH's battery, satellites, position, temperature and humidity, the route
  left and how far off it you are.

Requires a GLYPH device with the watch link in its firmware, and a watch
with Wear OS 4 or later. Build your own GLYPH: the case prints on any 3D
printer and the electronics plug together with no soldering.

**Category:** Communication
**Contact email:** the same support address as the phone app
**Website:** https://github.com/Mqr1oo/GLYPH
**Privacy policy:** https://glyph.cinevacuceva256.workers.dev/privacy.html
(add a line for GLYPH Watch first: it talks only to GLYPH over Bluetooth
and sends nothing anywhere else.)

## Graphics

| Asset | File | Play's rule |
| --- | --- | --- |
| App icon | `../../mobile/store/play-icon-512.png` | 512 × 512 PNG, 32-bit |
| Feature graphic | `../../mobile/store/feature-graphic-1024x500.png` | 1024 × 500 |
| Wear OS screenshots | `screenshots/01-…06-*.png` | at least 1, square, 384 × 384 or more (454 × 454 here), no watch frame, no added text |

The screenshots are the debug build's demo mode on the Wear OS emulator
(`DemoActivity`, a fictional team), so they show only the app's own UI.

## Play Console answers that differ from the phone app

- **Ads:** none. **Data safety:** no data collected or shared; the app
  talks only to the user's GLYPH over Bluetooth and keeps nothing off the
  watch.
- **App access:** all functionality is available without special access. For
  the reviewer: "The app links to the GLYPH handheld over Bluetooth. Without
  one, tap 'Try without GLYPH' on the first screen: a demo with a sample team
  opens every screen. Leave it from Status."
- **Foreground service (connectedDevice):** keeps the Bluetooth link to the
  user's GLYPH in the background, so messages and SOS alerts arrive
  at once. The user starts it by linking a GLYPH and stops it with Forget.
- **Permissions:** Bluetooth scan (declared `neverForLocation`) and connect,
  notifications, vibration. No location permission.
- **Testing before production:** the same closed-test rule as the phone app
  applies to a personal account (12 testers, 14 days); testers need a
  Wear OS watch.

## Release notes (en-US, 500 max)

First release. Team radar and finding a teammate, messages and replies, SOS,
range ping, GLYPH's controls and books, and its status, straight from GLYPH
over Bluetooth.
