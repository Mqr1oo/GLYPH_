# Play Console answers

What to fill in for GLYPH (`com.mqr1oo.glyph`), checked against the app as it
is in 1.3.0. The listing text is in `listing.md`.

## Before the first upload

1. **Firmware first.** Merge firmware 05.10.26 to main after green CI and
   publish it, so the app's built-in firmware matches what GLYPH runs.
2. **Fresh production build from main** (EAS profile `production`, an AAB;
   `autoIncrement` raises the version code). The AAB from 3 October predates
   the USB access code, the header fix and repeater mode.
3. **First upload by hand.** Google does not accept a brand-new app through
   the API, so download the AAB from the EAS build page and upload it to
   Testing → Internal testing in Play Console. After that, `eas submit`
   can upload later builds (track `internal`, as a draft, see `eas.json`).

Checked and fine as is: target SDK (Expo SDK 57), 16 KB memory pages (no
native libraries of ours, Expo's are ready), no advertising ID in the
manifest, no unneeded permissions (RECORD_AUDIO, storage and overlay are
blocked), Bluetooth scanning declared `neverForLocation`, plain HTTP only to
the app's own server on 127.0.0.1, `tsc`, `expo-doctor` (21/21) and `expo lint`.

## Testing required before production

Personal developer accounts created after 13 November 2023 must run a
**closed test with at least 12 testers, opted in for 14 days in a row**,
before they can apply for production. (Organisation accounts skip this.)

- Testing → Closed testing → create a track, add testers by email list or a
  Google Group, share the opt-in link.
- Testers need a Google account and an Android phone; they do not need a
  GLYPH. Ask them to open the app on a few different days (maps, route
  planner, books). Google asks about this when you apply.
- Keep at least 12 opted in the whole 14 days: invite 15–20.
- Then Dashboard → Apply for production. Answers: who tested (friends,
  makers who follow the project), how you found them, what you changed
  from their feedback.

## App content

### Privacy policy
`https://glyph.cinevacuceva256.workers.dev/privacy.html`

### Ads
No, the app has no ads.

### App access
**All or some functionality is restricted.** Instructions for the reviewer:

> GLYPH is the companion app for the GLYPH handheld LoRa radio (a device
> the user builds). There is no login or account.
> Without a GLYPH you can open every tab: the map (zoom, satellite view,
> Save area), the route planner (type two places, pick On foot, Calculate),
> Files (built-in books), and Control (settings). Connecting asks for
> Bluetooth permission and searches for a GLYPH; with none nearby it keeps
> searching, which is expected.
> Installing firmware over USB-C needs a GLYPH plugged in and an access code
> that comes with the GLYPH build files.

If you want the reviewer to reach the USB install screen, put an access code
in this field yourself. A short unlisted video of the app working with a real
GLYPH (link in the instructions) helps the review.

### Content rating (IARC questionnaire)
- Category: **Utility, Productivity, Communication, or Other**.
- Violence, sex, language, drugs, gambling: No.
- Users can interact or exchange content: **Yes** (messages between GLYPH
  devices, inside a team).
- Shares the user's physical location with other users: **Yes** (team
  radar and SOS send GLYPH's position to the team).
- Digital purchases: No.

Expected result: everyone / PEGI 3, with "Users Interact" and "Shares Location".

### Target audience
**18 and over.** Picking ages under 13 brings in the Families policy and its
review; 13+ is possible but adds questions for a messaging app.

### News app
No.

### Health apps
The app has no health features.

### Financial features
None.

### Government app
No.

### Advertising ID
No, the app does not use the advertising ID.

### Foreground service permissions
Type: **Connected device** (`FOREGROUND_SERVICE_CONNECTED_DEVICE`).

Task description:

> While the phone is linked to the user's GLYPH device over Bluetooth Low
> Energy, the app keeps that link open so that messages and SOS alerts from
> the user's team, sent over LoRa where there is no mobile signal, reach the
> phone with the screen off. The ongoing notification shows the link and the
> track GLYPH is recording. The service starts only when a GLYPH connects and
> stops when it disconnects or the user unlinks it.

Impact if deferred or interrupted:

> Messages and SOS alerts from teammates would not arrive or notify the user
> until the app is opened again. GLYPH is used where phones have no signal,
> so a missed SOS is a safety problem.

Video (required, unlisted YouTube link): about 30 seconds, filmed on a phone
with a real GLYPH:
1. Open the app, tap Connect, GLYPH links.
2. Show the "GLYPH linked" notification in the shade.
3. Lock the phone.
4. Send a message from a second GLYPH.
5. The phone lights up with the message notification.
6. Unlink: the notification goes away.

### Data safety

Google counts anything the app sends off the phone as "collected", including
requests to public services, even when nothing reaches you.

| Question | Answer |
| --- | --- |
| Does the app collect or share user data? | Yes |
| Is all data encrypted in transit? | Yes (every service is HTTPS) |
| Can users request deletion? | Yes: by writing to the contact address (you free the code: `UPDATE codes SET chip = NULL, activated_at = NULL WHERE label = '…'`) |

Data types:

| Type | Collected | Shared | Processed ephemerally | Required | Purpose |
| --- | --- | --- | --- | --- | --- |
| Location → Precise location | Yes | No | Yes | Optional | App functionality |
| Device or other IDs | Yes | No | No | Required | App functionality, Fraud prevention, security, and compliance |

Why:
- **Location**: map tiles for the area on screen (OpenFreeMap, Google
  satellite), and, when the user asks for them, a route's points, a place
  search or the terrain contours (OSRM, Nominatim, Terrain Tiles). These
  services answer and keep nothing for the app. The user starts each of
  them, so it is not "sharing" in Google's sense.
- **Device or other IDs**, two of them:
  - Activation: the app sends the activation code and GLYPH's chip ID (12 hex
    digits, from the ESP32) to your Worker, which stores the chip ID and the
    date next to the code's hash in D1. You can link a code to the person you
    gave it to, so treat it as linked to the user. Stored, not ephemeral.
  - The update check (Expo) sends a random ID made at install, with the app
    version and Android. Expo works for you as a service provider, so it is
    not "sharing".
- Not collected: messages, tracks, names and settings stay on the phone and
  on GLYPH (Bluetooth to the user's own device is not collection); the
  phone's own location is never read; no analytics, crash reporting or ads.

### Permissions declarations
None needed beyond the foreground service: no SMS, call log, all-files
access, exact alarms, background location or accessibility service.

## Store settings
- Category **Communication**; tags Messaging, Navigation, Outdoors.
- Countries: all, or start with the ones where you will ship GLYPH. LoRa at
  868 MHz is for Europe; at 915 MHz for the Americas and Australia (GLYPH
  sets this in Control).
- Price: free.
- Contact email: an address you are happy to show publicly on the listing.

## Before you press "Send for review"
- Production AAB from main with firmware 05.10.26 built in.
- Screenshots, icon and feature graphic from `mobile/store/`.
- The 14-day closed test done, production access granted (personal accounts).
- Foreground service video uploaded (unlisted) and linked.
- Privacy policy URL opens.

## After launch
- APK from GitHub releases: Google re-signs Play installs with its own key,
  so a GitHub APK and the Play app cannot update over each other; people
  pick one. Google's developer verification for apps installed outside Play
  is rolling out by country: when Play Console asks, register
  `com.mqr1oo.glyph` with the key that signs the GitHub APK too.
- Web changes reach phones over the air (EAS Update, channel `production`).
  Anything native needs a new `version` in `app.json` and a new build.
