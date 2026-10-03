# GLYPH for Android (Expo)

The store app. It shows the same GLYPH web app the site serves
(`dashboard/glyph.html`) full screen and does natively what a page cannot:

| Native part | Why |
| --- | --- |
| Bluetooth (`react-native-ble-plx`) | No Android or iOS WebView has Web Bluetooth. `src/bridge.ts` gives the page a `navigator.bluetooth` that forwards every call here, so the web app runs unchanged. |
| Notifications (`expo-notifications`) | Messages and SOS arrive with the app in the background; channels for messages, alerts and transfers. |
| Saving files (`expo-sharing`) | Save KML / export log go to the share sheet. |
| Keep awake (`expo-keep-awake`) | The screen stays on while connected to GLYPH. |

The page caches itself for offline use the first time it opens, and updates
with the site: a fix published to GitHub Pages reaches the app without a new
store release. Only changes to this folder need a new build.

## Build

The project is linked to Expo (`extra.eas.projectId` in `app.json`) and to the
GitHub repository, so builds run in the cloud; nothing needs Android Studio.

```bash
npm install
npx tsc --noEmit                         # typecheck
npx eas-cli build -p android --profile preview      # an APK to install on a phone
npx eas-cli build -p android --profile production   # an AAB for Google Play
```

From the Expo website: **Build from GitHub**, base directory `mobile`.

## Google Play

1. A Google Play developer account (one-time 25 USD) at play.google.com/console.
2. Create the app: name **GLYPH**, package `com.mqr1oo.glyph` (set in `app.json`, cannot change later).
3. Upload the first **production** build (`.aab`) by hand under *Testing → Internal testing*.
   Google requires the first upload to be manual.
4. Store listing: texts in `store/listing.md`, icon `store/play-icon-512.png`,
   feature graphic `store/feature-graphic-1024x500.png`, phone screenshots.
   Privacy policy URL: https://glyph.cinevacuceva256.workers.dev/privacy.html
5. Data safety: no data collected or shared. Permissions: Bluetooth (nearby devices),
   notifications.
6. After that, later builds can be sent with `npx eas-cli submit -p android`
   once a Google service account key is added to the Expo project.

## iPhone

The same code builds for iOS (`eas build -p ios`) and would let GLYPH work on
an iPhone without Bluefy. It needs an Apple Developer account (99 USD a year).
