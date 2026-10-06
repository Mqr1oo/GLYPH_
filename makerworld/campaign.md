# GLYPH on MakerWorld: campaign page

Copy each section into the campaign editor. Prices are in US dollars, as
MakerWorld shows them. Replace the parts in [brackets].

---

## Title

GLYPH: off-grid LoRa messenger with GPS and e-ink, print and build it

## Short description

Message your team, share routes and send SOS where phones have no signal.
Print the case, plug in the modules, no soldering.

## Cover and gallery

1. `images/01-cover.jpg` (cover)
2. The promo video (`GLYPH-promo-web.mp4`, 60 s)
3. `images/02-features.jpg`
4. `images/03-inside.jpg`
5. `images/04-build.jpg`
6. `images/05-app.jpg`
7. `images/06-print.jpg`
8. Real photos: `device`, `map`, `radar` from the .3mf's model pictures

---

## Story

[Make this yours, in your own words. A first draft:]

I wanted to stay in touch with my friends in the mountains, where phones
lose signal after the first ridge. So I built GLYPH: a pocket radio with an
e-ink screen and GPS that sends text messages, positions and routes
directly from one device to the next, with no SIM, no towers and no
servers.

It started as a tangle of modules on my desk. Now it is a 3D-printed case
that anyone with a printer can make, modules that plug together with Qwiic
cables, firmware I wrote for it, and a free Android app to drive it.

This campaign funds the last stretch: more test units to prove the mesh
and the repeater in the field, and getting the app through Google Play.

## What GLYPH does

**Messages without signal.** Text your team over LoRa, kilometres apart,
with no network at all. Team messages are encrypted with your team key
(AES-256-GCM). You see when a message went out, and when a teammate's GLYPH
heard it.

**Messages that hop.** Every GLYPH relays messages for the others. Leave one
on a ridge in repeater mode and it carries everyone's messages further.

**Team radar and SOS.** See where every teammate is, on GLYPH's screen and on
the phone map. SOS sends your position to every GLYPH in range, again and
again, until you cancel it.

**Routes on e-ink.** Draw a route on the phone or let the app calculate one,
on foot, by bike or by car. GLYPH shows the whole route on its e-ink map,
with the contour lines of the terrain, the distance left and an off-route
warning. Every track you walk is saved and can be exported as KML.

**Offline maps.** A detailed dark map in the app. Save an area, or a band
along your route, before you lose signal.

**Books on e-ink.** Classic adventure novels included, or send your own EPUB
or TXT.

**Sensors.** Battery, satellites, temperature, humidity and a 9-axis motion
sensor with compass.

**Updates from the phone.** Install GLYPH's firmware from the app over USB-C,
and update it over Wi-Fi. No computer needed.

## What you get

- **GLYPH print files** (.3mf with tested Bambu Lab profiles): the case in
  three sizes (8.3, 8.48 and 8.66 mm), the tester print that tells you
  which size fits your board, the lid, and the TPU button cover.
- **The build guide**: 24 pages, 16 illustrated steps, from the tester print
  to the antenna.
- **A firmware activation code** for each GLYPH in your tier (see
  "Firmware and activation" below).
- **The GLYPH app** for Android, free.

The original GLYPH model stays free on MakerWorld. The campaign adds the
new case in three sizes with its fit tester, the build guide and the
activation codes.

The electronics are not included: you buy them yourself (list below). This
campaign is for the digital files only.

## What you need

| Part | Approx. price |
|---|---|
| LilyGO T3-S3 E-Paper, 868 or 915 MHz, with its LoRa antenna | $40–55 |
| 2.4 GHz flex antenna with a U.FL (IPEX) plug, if your LilyGO package has none | $2–4 |
| 2-pin battery cable for the LilyGO's battery socket, if your package has none | $1–2 |
| SparkFun GNSS SAM-M8Q (Qwiic) | $45–50 |
| Adafruit LSM6DSOX + LIS3MDL 9-DoF IMU (Qwiic) | $20 |
| Adafruit SHT40 temperature and humidity sensor (Qwiic) | $6 |
| Arduino Modulino Buttons | $10–12 |
| 5 Qwiic cables, 50 mm | $5 |
| 18650 Li-ion cell, 3400 mAh, and an 18650 holder | $10–15 |
| 2-pin screw terminal (ARK) | $1 |
| microSD card, 8 or 16 GB | $5–8 |
| PETG-CF and TPU for AMS filament | — |

About **$150–190** in parts, depending on where you buy. Tools: a small
screwdriver, flush cutters and insulating tape.

Pick the LilyGO for the radio band where you will use GLYPH: **868 MHz** in
Europe, the UK, India and most of Africa; **915 MHz** in the Americas,
Australia and New Zealand.

## Printing

- Print the **8.48 mm tester** first and check how the LilyGO's antenna port
  fits the hole on top. Snug: print the 8.48 mm plate. Loose: try the
  8.3 mm tester. Tight: try the 8.66 mm tester.
- Case and lid in **PETG-CF**, button cover in **TPU for AMS**.
- Profile: Bambu Lab A1, 0.4 mm nozzle, 0.20 mm Standard, 4 walls, 15%
  infill, supports on. On other printers keep these settings.

## Specs

| | |
|---|---|
| Processor | ESP32-S3 |
| Radio | LoRa SX1262, 868 or 915 MHz |
| Screen | 2.13" e-ink |
| GPS | u-blox SAM-M8Q |
| Sensors | 9-axis IMU with compass, temperature, humidity |
| Controls | 3 buttons |
| Storage | microSD |
| Power | one 18650 cell, 3400 mAh |
| Phone | Android app over Bluetooth Low Energy |
| Encryption | AES-256-GCM, with a team key |

## Firmware and activation

GLYPH's firmware is my own work and is not open source. You install it from
the app over USB-C. Each GLYPH needs **one activation code**: the first
GLYPH a code activates keeps it, and the same code works again for that
GLYPH after a reset or on a new phone.

I send each backer their codes after the campaign ends [by the method
MakerWorld confirms]. The **GLYPH Diagnostic** sketch, which tests every
module after you build it, is open source on GitHub.

## Funding goal

**$[1,500]** in [30] days.

| What it pays for | |
|---|---|
| More test units, to prove the mesh and the repeater over real distances | $[600] |
| Filament and test prints for the three case sizes | $[150] |
| Google Play release (developer account, test devices) | $[150] |
| Firmware and app work after the campaign | $[350] |
| MakerWorld (10%) and payment fees (3–8%) | $[250] |

If the campaign does not reach its goal, nobody is charged.

## Reward tiers

| Tier | Price | Limit | You get |
|---|---|---|---|
| Supporter | $[5] | — | Your name on the backers' page of the build guide, and campaign updates |
| Early builder | $[24] | [100] | Print files, build guide, **1** activation code |
| Builder | $[29] | — | Print files, build guide, **1** activation code |
| Team of 3 | $[75] | — | Print files, build guide, **3** activation codes |
| Team of 5 | $[115] | — | Print files, build guide, **5** activation codes |
| Maker | $[249] | [10] | Print files with a **commercial licence** for printed cases, build guide, **10** activation codes |

Late pledges: open after the campaign at the regular prices.

## Timeline

| When | What |
|---|---|
| Campaign | Updates as the test units go out into the field |
| End + 2 weeks | Print files and build guide delivered on MakerWorld; activation codes sent |
| End + 1–2 months | App on Google Play (it needs a 14-day closed test first); until then the APK is on GitHub |

## Risks and challenges

- **Electronics are bought separately.** Prices and stock change; the
  Modulino Buttons and the SAM-M8Q are the parts most likely to be hard to
  find. I will list alternatives in the updates if one disappears.
- **Radio rules.** Use the band allowed where you are (868 or 915 MHz).
  GLYPH sets the band in the app; using it legally is up to you.
- **Battery.** GLYPH runs on an 18650 Li-ion cell. Use a good, undamaged
  cell and follow the polarity marks; the build guide shows how.
- **Google Play.** Google reviews every app and asks for a 14-day closed
  test. If it takes longer, the APK stays available on GitHub.
- **Android only.** There is no iPhone app.
- **Closed firmware.** If the activation server is ever down, GLYPHs that are
  already activated keep working; new activations wait until it is back.

## FAQ

**Do I need to solder?** No. The modules plug together with Qwiic cables and
the battery holder joins with a screw terminal.

**How far does it reach?** It depends on terrain: kilometres in open country
and from high ground, much less between buildings. A GLYPH in repeater mode
on a hill extends the range for everyone.

**Does it need internet or a phone?** No, GLYPHs talk to each other directly.
The phone is for setup, maps, routes and reading messages comfortably; maps
and routes need internet once to download.

**Does it work with Meshtastic?** No. GLYPH has its own firmware and protocol.

**iPhone?** Not yet. The app is Android only.

**Can I use other modules?** The case and the firmware are made for the
parts listed above.

**Can I sell printed GLYPH cases?** Only with the Maker tier's commercial
licence.

**Which printer do I need?** Any printer that prints PETG-CF and TPU. The
profile is tuned for a Bambu Lab A1 with an AMS.
