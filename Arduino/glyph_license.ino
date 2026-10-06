//file name:glyph_license.ino
//
// Activation. The firmware works only on a GLYPH that has been activated.
// Every buyer gets one code. The phone app sends it, with this GLYPH's chip
// ID, to the activation server (worker/index.js), which keeps the code for
// the first chip it activates and answers with a signature over that chip
// ID. The app passes the signature on (CMD_LIC). It is kept in flash
// (Preferences "lic"), survives updates, and is checked at every start with
// the server's public key below: a copied firmware, or the activation of
// another GLYPH, unlocks nothing.
//
// Until then GLYPH shows its chip ID and "activate in the app" (PAGE_LOCKED),
// and answers only what the app needs to activate it, pair, and update it.

// The activation server's public key (GET /api/pubkey). It must match the
// key in the D1 database glyph-licenses for activations to verify.
static const uint8_t LICENSE_PUBKEY[65] = {
    0x04, 0x8E, 0x27, 0x1F, 0x32, 0x9F, 0x13, 0x21, 0xB2, 0x1C, 0xC4, 0x1F, 0x37,
    0xDB, 0x0E, 0xB2, 0x83, 0x1D, 0x56, 0xDD, 0xC7, 0x9D, 0x85, 0x0A, 0x4B, 0x31,
    0xA1, 0xB5, 0x85, 0x71, 0x25, 0xCA, 0x83, 0xDA, 0xA0, 0x87, 0xDB, 0x97, 0x41,
    0xD4, 0x0E, 0x4D, 0x94, 0x20, 0xB0, 0x0F, 0x37, 0x76, 0xD0, 0x7D, 0xAF, 0x64,
    0xA9, 0xD4, 0xA9, 0xB2, 0xA1, 0x5A, 0xBD, 0x28, 0xE0, 0xA9, 0xC0, 0x87, 0x95
};

// The page GLYPH was going to show when it found itself not activated.
static SystemState lockedFromState = PAGE_MENU_MAIN;

// The chip's factory MAC from eFuse: 12 capital hex digits, fixed for life.
String chipId() {
    static char id[13] = "";
    if (!id[0]) {
        uint64_t mac = ESP.getEfuseMac();
        for (int i = 0; i < 6; i++) {
            snprintf(id + i * 2, 3, "%02X", (unsigned)((mac >> (8 * i)) & 0xFF));
        }
    }
    return String(id);
}

static bool licenseFromBase64(const String &b64, uint8_t *sig) {
    size_t len = 0;
    if (b64.length() == 0 || b64.length() > 100) return false;
    if (mbedtls_base64_decode(sig, GLYPH_LICENSE_SIG_LEN, &len,
                              (const unsigned char *)b64.c_str(), b64.length()) != 0) return false;
    return len == GLYPH_LICENSE_SIG_LEN;
}

static bool licenseMatches(const String &b64) {
    uint8_t sig[GLYPH_LICENSE_SIG_LEN];
    return licenseFromBase64(b64, sig)
        && glyphLicenseVerify(chipId().c_str(), sig, sizeof(sig), LICENSE_PUBKEY);
}

// From setup(), once the page to show is known.
void licenseBegin() {
    licenseValid = licenseMatches(prefs.getString("lic", ""));
    Serial.printf("[GLYPH OS] Chip %s, %s\n", chipId().c_str(), licenseValid ? "activated" : "NOT ACTIVATED");
    if (licenseValid) {
        if (currentState == PAGE_LOCKED) currentState = PAGE_MENU_MAIN;
        return;
    }
    if (currentState != PAGE_LOCKED) lockedFromState = currentState;
    currentState = PAGE_LOCKED;
    // Nothing on the air until it is activated.
    loraListening = false;
    radio.standby();
}

void sendLicenseState() {
    notifyPhone(String("SYS_LIC:") + (licenseValid ? "ok" : "none") + "|" + chipId());
}

// Presses made while locked must not fire once it opens.
static void dropButtonPresses() {
    latched_pA = latched_pB = latched_pC = false;
    virt_pA = virt_pB = virt_pC = false;
    virt_longA = virt_longB = virt_longC = false;
    virt_comboAB = virt_comboAC = virt_comboBC = false;
}

static void unlock() {
    licenseValid = true;
    dropButtonPresses();
    currentState = (lockedFromState == PAGE_LOCKED || lockedFromState == STANDBY_MODE)
                 ? PAGE_MENU_MAIN : lockedFromState;
    if (!inSetupPage()) applyPowerMode(currentPowerMode);
    fullRefreshNeeded = true;
    showNotice("ACTIVATED", 3000);
}

// CMD_LIC:<base64 signature> and CMD_LICINFO. True when the line was one.
bool handleLicenseCommand(const String &cmd) {
    if (cmd == "CMD_LICINFO") { sendLicenseState(); return true; }
    if (!cmd.startsWith("CMD_LIC:")) return false;

    String b64 = cmd.substring(8);
    b64.trim();
    if (!licenseMatches(b64)) {
        notifyPhone("SYS_LIC:bad|" + chipId());
        return true;
    }
    prefs.putString("lic", b64);
    if (!licenseValid) unlock();
    sendLicenseState();
    return true;
}

// What a GLYPH that is not activated still answers: the state, the clock,
// pairing, staying awake for the app, diagnostics and the Wi-Fi update (a
// broken build must stay fixable).
bool allowedWhileLocked(const String &cmd) {
    return cmd == "CMD_STATE" || cmd == "CMD_DIAG" || cmd == "CMD_FORGET"
        || cmd.startsWith("CMD_TIME:") || cmd.startsWith("CMD_HOLD:") || cmd.startsWith("CMD_PAIR:")
        || cmd.startsWith("CMD_WOTA");
}

// loop() while not activated: the link to the phone, updates and the
// battery, nothing else. With no phone for a while it sleeps; a button
// wakes it, still showing the activation screen.
void serviceLocked() {
    static unsigned long lastSecond = 0, idleSince = 0;

    checkSerialInput();
    checkBLEInput();
    sendTelemetryBLE();
    serviceWifiOta();
    dropButtonPresses();

    if (millis() - lastSecond > 1000) {
        lastSecond = millis();
        sampleBattery();
        checkBatteryCutoff();
    }
    if (deviceConnected || wifiOtaBusy() || usbHostPresent() || idleSince == 0) idleSince = millis();
    if (millis() - idleSince > LOCKED_IDLE_SLEEP_MS) {
        idleSince = 0;
        enterDeepSleep8Min(false);   // the activation screen stays on the glass
    }

    if (requestUIUpdate && currentState != STANDBY_MODE) {
        requestUIUpdate = false;
        updateUI();
    }
    vTaskDelay(10 / portTICK_PERIOD_MS);
}
