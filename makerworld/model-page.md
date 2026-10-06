# The free GLYPH model on MakerWorld: new title, cover and description

Page: https://makerworld.com/en/models/2668799-glyph. Edit it from your
profile. Everything below says only what the published firmware (04.10.26)
does. Replace the one part in [brackets].

## Title

GLYPH – Off-grid LoRa messenger with GPS and e-ink (no soldering)

## Cover text

Keep the photo. Change the lines on it to:

- Off-grid messenger: no SIM, no signal needed
- LoRa radio · GPS · e-ink
- AES-256 team encryption
- No soldering

(Drop "Military-Grade Encryption" and "Code-free".)

## Gallery

Add the 60-second video (`GLYPH-promo-web.mp4`) and real photos of built
GLYPHs, including your makers' photos once they post them.

## Description

---

**GLYPH: an off-grid messenger you print and build**

GLYPH is a pocket messenger for places where phones lose signal: mountains,
forests, long trails, group trips. Inside the printed case are a LoRa radio,
GPS and an e-ink screen. GLYPHs send text messages, positions and SOS alerts
straight to each other, with no SIM, no towers and no servers, and every
GLYPH passes messages on for the others.

**What it does**
- Messages between GLYPHs over LoRa, encrypted with your team's key (AES-256-GCM)
- Team radar: where your teammates are, on the e-ink screen
- SOS: sends your position to every GLYPH in range, again and again, until you stop it
- Tracks your route to the microSD card; export it as KML
- Shows routes from the phone on its e-ink map
- Works on its own with three buttons; the free Android app adds maps, routes and settings

**What you need** (about $150–190)
- LilyGO T3-S3 E-Paper, 868 MHz (Europe) or 915 MHz (Americas, Australia)
- SparkFun GNSS SAM-M8Q (Qwiic)
- Adafruit LSM6DSOX + LIS3MDL 9-DoF IMU (Qwiic)
- Adafruit SHT40 temperature and humidity (Qwiic)
- Arduino Modulino Buttons
- 5 Qwiic cables (50 mm), one 18650 cell with a holder, a microSD card

**Printing**
- 7 plates, about 17.6 h on a Bambu Lab A1
- Case in PETG-CF (293 g), button cover in TPU for AMS (4 g)
- 0.2 mm layers, 4 walls, 15% infill

**Building**
- The modules plug together with Qwiic cables. You need a small screwdriver,
  flush cutters and insulating tape.
- The illustrated build guide (PDF) and the free GLYPH Diagnostic, which
  checks every module, are on GitHub: https://github.com/Mqr1oo/GLYPH

**Firmware**
- GLYPH Diagnostic (free): checks every module in your browser, with the
  web flasher: https://mqr1oo.github.io/GLYPH
- GLYPH firmware: installed from the free Android app over USB-C, no
  computer needed. Each GLYPH needs an activation code, available to my
  supporters on Patreon: https://www.patreon.com/cw/Mqr1o_

**Range and battery** depend on the terrain and the mode. Measured figures
will be added here.

Questions and photos of your build are welcome in the comments.

---

## Tags

Keep: LORA, GPS, ESP32, offgrid, hiking, outdoor, electronics, gadget,
PETG, BAMBULAB, comms, hardware.

Remove: military, operator, Cyberpunk 2077, organizer, salvation.

Add: messenger, e-ink, group, safety.
