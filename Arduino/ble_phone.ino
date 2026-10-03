//file name:ble_phone.ino
#include <host/ble_store.h>

#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// The MTU the phone actually agreed to. We ASK for BLE_REQUESTED_MTU, but the
// phone decides: Android usually grants it, iOS settles at 185, and a phone
// that never negotiates stays at the 23-byte default. 0 means "not told yet".
static volatile uint16_t negotiatedMTU = 0;

// The one phone GLYPH talks to. The core's BLE library runs on NimBLE here,
// and its server keeps only the newest connection's handle, so ours is kept
// apart: a second phone that connects is turned away, and its disconnect
// must not look like ours.
static const uint16_t NO_CONN = 0xFFFF;
static volatile uint16_t phoneConn = NO_CONN;

class MyServerCallbacks: public BLEServerCallbacks {
#if defined(CONFIG_NIMBLE_ENABLED)
    // The NimBLE forms, with the connection's descriptor. The plain
    // onConnect(BLEServer*) and the Bluedroid ones the sketch used before are
    // never called in this build, so the MTU and the link timing were never
    // set, and SYS_BUF stayed at its fallback.
    void onConnect(BLEServer* srv, ble_gap_conn_desc *desc) {
        // getConnectedCount() does not include this one yet.
        if (phoneConn != NO_CONN || srv->getConnectedCount() > 0) {
            srv->disconnect(desc->conn_handle);
            return;
        }
        phoneConn = desc->conn_handle;
        negotiatedMTU = 0;
        deviceConnected = true;
        // THE SUPERVISION TIMEOUT IS THE REASON THE LINK KEPT DROPPING.
        // Phones propose a short one, often around two seconds: a hand over
        // the antenna or a body in between and the link is declared dead, in
        // the middle of a firmware update too. Units: interval in 1.25 ms
        // steps, timeout in 10 ms steps. 12-24 keeps packets 15-30 ms apart,
        // enough to push 1.4 MB in a few minutes; 600 allows six seconds of
        // silence before either side gives up.
        srv->requestConnParams(desc->conn_handle, 12, 24, 0, 600);
        // Advertising stays off while connected (NimBLE stops it); it starts
        // again on disconnect, in checkBLEInput().
    }

    void onDisconnect(BLEServer* srv, ble_gap_conn_desc *desc) {
        if (desc->conn_handle != phoneConn) return;   // the phone that was turned away
        phoneConn = NO_CONN;
        deviceConnected = false;
        negotiatedMTU = 0;
        bleDisconnects = bleDisconnects + 1;
    }

    void onMtuChanged(BLEServer* srv, ble_gap_conn_desc *desc, uint16_t mtu) {
        if (desc->conn_handle == phoneConn) negotiatedMTU = mtu;
    }
#else
    void onConnect(BLEServer* srv) {
        deviceConnected = true;
        negotiatedMTU = 0;
    }

    void onDisconnect(BLEServer* srv) {
        deviceConnected = false;
        negotiatedMTU = 0;
        bleDisconnects = bleDisconnects + 1;
    }
#endif
};

// ---------------------------------------------------------------- pairing
// With pairing on (the default), the link is encrypted: LE Secure
// Connections with a 6-digit code GLYPH shows on its screen and the phone
// asks for (GLYPH can display, not type: DisplayOnly), and the phone is
// remembered (bonded) so the code is asked once. Only one phone stays
// paired. Both characteristics need the encrypted, authenticated link, so a
// phone that is not paired cannot read or write anything.
//
// The security callbacks run in the NimBLE host task: they only note what
// happened, and checkBLEInput() acts on it in loop().
bool blePairRequired = true;               // pref "pair"
volatile bool bleLinkTrusted = false;      // this link is encrypted and authenticated
volatile uint32_t blePasskey = 0;
volatile bool blePasskeyShown = false;     // the code is on screen, waiting for the phone
static volatile bool bleAuthEvent = false; // onAuthenticationComplete fired
static volatile bool bleAuthOk = false;
static volatile bool bleAuthBonded = false;
static ble_addr_t bleAuthPeer;
static unsigned long blePasskeyAt = 0;
// A short notice after pairing: 1 paired, -1 failed, 0 none.
int blePairNotice = 0;
unsigned long blePairNoticeAt = 0;
static bool bleRestartPending = false;
static bool bleForgetPending = false;
static unsigned long bleActionAt = 0;
static const unsigned long PASSKEY_TIMEOUT_MS = 90000;
static const unsigned long PAIR_NOTICE_MS = 2500;

class GlyphSecurityCallbacks : public BLESecurityCallbacks {
    uint32_t onPassKeyRequest() { return 0; }   // never asked: GLYPH has no keypad
    void onPassKeyNotify(uint32_t passkey) {
        blePasskey = passkey;
        blePasskeyShown = true;
    }
    bool onSecurityRequest() { return true; }
    bool onConfirmPIN(uint32_t pin) { return false; }   // no Yes/No buttons offered
    bool onAuthorizationRequest(uint16_t, uint16_t, bool) { return true; }
#if defined(CONFIG_NIMBLE_ENABLED)
    // Fires on success AND on failure: the descriptor says which.
    void onAuthenticationComplete(ble_gap_conn_desc *desc) {
        if (desc->conn_handle != phoneConn) return;
        bleAuthOk = desc->sec_state.encrypted && desc->sec_state.authenticated;
        bleAuthBonded = desc->sec_state.bonded;
        bleAuthPeer = desc->peer_id_addr;
        bleAuthEvent = true;
    }
#endif
};

int bleBondCount() {
    int n = 0;
    if (ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &n) != 0) return 0;
    return n;
}

void sendPairState() {
    char buf[40];
    snprintf(buf, sizeof(buf), "SYS_PAIR:%d|%d|%d", blePairRequired ? 1 : 0,
             bleLinkTrusted ? 1 : 0, bleBondCount());
    notifyPhone(buf);
}

// Every phone but this one forgets: one paired phone at a time.
static void keepOnlyBond(const ble_addr_t &peer) {
    ble_addr_t peers[8];
    int num = 0;
    if (ble_store_util_bonded_peers(peers, &num, 8) != 0) return;
    for (int i = 0; i < num; i++) {
        if (ble_addr_cmp(&peers[i], &peer) != 0) ble_store_util_delete_peer(&peers[i]);
    }
}

// What a phone sees before it connects (manufacturer data, Espressif's
// company id E5 02, then "GL" and flags): bit 0 pairing is on, bit 1 a
// phone is already paired. The app uses it to pair before the first write,
// so Android asks for the code in a dialog instead of a notification.
void updateAdvertising() {
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    if (!adv) return;
    uint8_t flags = (blePairRequired ? 1 : 0) | (bleBondCount() > 0 ? 2 : 0);
    BLEAdvertisementData data;
    data.setFlags(0x06);                     // LE general discoverable, no classic Bluetooth
    data.setName("GLYPH");
    char mfr[5] = { (char)0xE5, (char)0x02, 'G', 'L', (char)flags };
    data.setManufacturerData(String(mfr, 5));
    adv->setAdvertisementData(data);
    BLEAdvertisementData scan;
    scan.setCompleteServices(BLEUUID(SERVICE_UUID));
    adv->setScanResponseData(scan);
}

// Security per the setting. BLEDevice::init() resets the stack's security
// configuration, so this runs after every init.
static void applyBleSecurity() {
    static GlyphSecurityCallbacks securityCallbacks;
    static BLESecurity *security = nullptr;
    if (!security) security = new BLESecurity();   // its constructor sets defaults: once
    BLEDevice::setSecurityCallbacks(&securityCallbacks);
    BLESecurity::setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    BLESecurity::setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    if (blePairRequired) {
        BLESecurity::setCapability(ESP_IO_CAP_OUT);              // display only
        BLESecurity::setAuthenticationMode(true, true, true);    // bonding, MITM, Secure Connections
        BLESecurity::setPassKey(false);                          // random, not 123456
        BLESecurity::regenPassKeyOnConnect(true);                // a new code each pairing
    } else {
        BLESecurity::setCapability(ESP_IO_CAP_NONE);
        BLESecurity::setAuthenticationMode(false, false, false);
    }
}

// Pairing on/off and Forget, from the phone (CMD_PAIR, CMD_FORGET) or the
// PHONE menu. Both end the link; the phone reconnects.
void setPairRequired(bool on) {
    blePairRequired = on;
    prefs.putBool("pair", on);
    bleRestartPending = true;          // characteristic permissions are fixed until a restart
    bleActionAt = millis();
}

void forgetPhones() {
    bleForgetPending = true;
    bleActionAt = millis();
}

bool handlePairCommand(const String &cmd) {
    if (cmd.startsWith("CMD_PAIR:")) {
        String v = cmd.substring(9);
        v.trim();
        if (v != "ON" && v != "OFF") { notifyPhone("SYS_PAIR_ERR:BAD ARGS"); return true; }
        bool on = (v == "ON");
        if (on == blePairRequired) { sendPairState(); return true; }
        blePairRequired = on;          // so the answer already says the new state
        sendPairState();
        setPairRequired(on);
        return true;
    }
    if (cmd == "CMD_FORGET") {
        char buf[40];
        snprintf(buf, sizeof(buf), "SYS_PAIR:%d|0|0", blePairRequired ? 1 : 0);
        notifyPhone(buf);
        forgetPhones();
        return true;
    }
    return false;
}

// Advertising: fast for the first 30 s (a phone that is looking finds GLYPH
// at once), then every 0.5-1 s, about a milliamp less for as long as no
// phone is linked. Units of 0.625 ms.
static unsigned long bleAdvStartedAt = 0;
static bool bleAdvSlow = false;

static void startFastAdvertising() {
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    if (!adv) return;
    adv->setMinInterval(0x30);       // 30 ms
    adv->setMaxInterval(0x60);       // 60 ms
    adv->start();
    bleAdvStartedAt = millis();
    bleAdvSlow = false;
}

static void serviceAdvertising() {
    if (deviceConnected || bleAdvSlow || !pServer) return;
    if (millis() - bleAdvStartedAt < 30000UL) return;
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    if (!adv) return;
    adv->stop();
    adv->setMinInterval(0x320);      // 500 ms
    adv->setMaxInterval(0x640);      // 1 s
    adv->start();
    bleAdvSlow = true;
}

// Ends the link to the phone, if there is one (standby, a BLE restart).
void dropPhoneLink() {
    uint16_t h = phoneConn;
    if (pServer && h != NO_CONN) {
        pServer->disconnect(h);
        delay(50);
    }
}

class MyCallbacks: public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pCharacteristic) {
        // auto: getValue() returns std::string on core 2.x, String on core 3.x.
        auto rxValue = pCharacteristic->getValue();
        const char* src = rxValue.c_str();
        size_t n = rxValue.length();
        if (n == 0) return;
        if (n >= BLE_RX_BUF_SIZE) n = BLE_RX_BUF_SIZE - 1;

        // memcpy only inside the critical section: no allocation here.
        portENTER_CRITICAL(&bleMux);
        if (bleRxCount < BLE_RX_SLOTS) {
            memcpy((void*)bleRxQueue[bleRxHead], src, n);
            bleRxQueue[bleRxHead][n] = '\0';
            bleRxHead = (bleRxHead + 1) % BLE_RX_SLOTS;
            bleRxCount = bleRxCount + 1;
        } else {
            bleRxDropped = bleRxDropped + 1;          // loop() is stuck; counted in diagnostics
        }
        portEXIT_CRITICAL(&bleMux);
    }
};

void initBLE() {
    // The library keeps a pointer to these, and never frees them: one of
    // each for the life of the program, not a new pair per BLE restart.
    static MyServerCallbacks serverCallbacks;
    static MyCallbacks rxCallbacks;

    phoneConn = NO_CONN;
    bleLinkTrusted = false;
    blePasskeyShown = false;
    blePairRequired = prefs.getBool("pair", true);
    BLEDevice::init("GLYPH");
    applyBleSecurity();
    // Without this only 20 bytes per notification are usable and a 40 KB track
    // takes minutes to download. A phone that refuses negotiates down by itself.
    BLEDevice::setMTU(BLE_REQUESTED_MTU);
    pServer = BLEDevice::createServer();
    if (!pServer) return;   // the stack did not come up: GLYPH runs without the phone
    pServer->setCallbacks(&serverCallbacks);
    BLEService *pService = pServer->createService(SERVICE_UUID);
    // The client configuration descriptor is created by NimBLE itself. With
    // pairing on, reading/subscribing and writing need the encrypted,
    // authenticated link: the stack refuses anything else, and the refusal
    // is what makes the phone pair.
    uint32_t secureRead = blePairRequired
        ? (BLECharacteristic::PROPERTY_READ_ENC | BLECharacteristic::PROPERTY_READ_AUTHEN) : 0;
    uint32_t secureWrite = blePairRequired
        ? (BLECharacteristic::PROPERTY_WRITE_ENC | BLECharacteristic::PROPERTY_WRITE_AUTHEN) : 0;
    pTxCharacteristic = pService->createCharacteristic(
                            CHARACTERISTIC_UUID_TX,
                            BLECharacteristic::PROPERTY_NOTIFY | secureRead
                        );
    BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
                                                CHARACTERISTIC_UUID_RX,
                                                BLECharacteristic::PROPERTY_WRITE | secureWrite
                                            );
    pRxCharacteristic->setCallbacks(&rxCallbacks);
    pService->start();
    updateAdvertising();
    startFastAdvertising();
}

// How many RAW bytes of a file the phone may pack into one CMD_PUTD line.
//
// Not a constant: "CMD_PUTD:" + base64(n) + newline has to fit ONE ATT write,
// which is MTU - 3 bytes. A chunk sized for 247 sent over iOS's 185-byte link
// is split by the stack into a long write that this receive path does not
// reassemble, so it arrives cut and base64 decoding fails with DECODE.
// If the stack never reported the MTU we keep the old fixed value.
int bleUploadChunkBytes() {
    uint16_t mtu = negotiatedMTU;
    if (mtu == 0) return SD_UPLOAD_CHUNK_BYTES;

    int budget = (int)mtu - 3 - 10;          // ATT header, "CMD_PUTD:", newline
    int raw = (budget / 4) * 3;              // base64 turns 3 bytes into 4
    if (raw > SD_UPLOAD_CHUNK_BYTES) raw = SD_UPLOAD_CHUNK_BYTES;
    if (raw < 12) raw = 12;
    return raw;
}

void notifyPhone(String msg) { 
    if (deviceConnected && pTxCharacteristic) {
        pTxCharacteristic->setValue(msg.c_str());
        pTxCharacteristic->notify();
    }
}

void sendTelemetryBLE() {
    static unsigned long lastBleTelemetry = 0;
    
    if (deviceConnected && millis() - lastBleTelemetry > BLE_TELEMETRY_INTERVAL_MS) {
        lastBleTelemetry = millis();

        // Fixed buffers, not String concatenation: this runs every few seconds
        // while the phone is connected and was a main source of heap
        // fragmentation, which showed up as a random reset after hours.
        char buf[64];

        // The gaps are required: the BLE queue is small and back-to-back
        // notifications were lost.
        // While charging this is the charge estimate, which starts at the last
        // resting reading and climbs; otherwise the real level.
        snprintf(buf, sizeof(buf), "SYS_BATT:%d", batteryShownPercent());
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        snprintf(buf, sizeof(buf), "SYS_CHG:%d", batteryCharging() ? 1 : 0);
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        snprintf(buf, sizeof(buf), "SYS_SATS:%u", (unsigned)lastSIV);
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        if (hasGpsFix || simActive) {
            double bLat, bLon;
            getGpsPosition(bLat, bLon);
            snprintf(buf, sizeof(buf), "SYS_GPS:%.6f,%.6f", bLat, bLon);
        } else {
            snprintf(buf, sizeof(buf), "SYS_GPS:NO FIX");
        }
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        snprintf(buf, sizeof(buf), "SYS_ENV:%.1f,%.1f", currentTemp, currentHum);
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        if (gpsTimeValid) {
            snprintf(buf, sizeof(buf), "SYS_TIME:%s", formatLocalTime().c_str());
            notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);
        }

        String bad = healthBadge();
        snprintf(buf, sizeof(buf), "SYS_HEALTH:%s", bad.length() ? bad.c_str() : "OK");
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        notifyPhone(isRecording ? "SYS_REC:1" : "SYS_REC:0"); delay(BLE_NOTIFY_GAP_MS);

        snprintf(buf, sizeof(buf), "SYS_SD:%d", sdDetected ? 1 : 0);
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        // Seconds since the device booted. If this number ever goes DOWN, the
        // device restarted - which looks exactly like a dropped link from the
        // phone, but has a completely different cause. Sending it costs one
        // short notification and removes the guesswork.
        snprintf(buf, sizeof(buf), "SYS_UP:%lu", (unsigned long)(millis() / 1000UL));
        notifyPhone(buf);

        // Age in seconds matters: the app dims a stale position.
        for (int i = 0; i < teammateCount && i < MAX_TEAMMATES; i++) {
            if (teammates[i].name.length() == 0) continue;
            unsigned long ageSec = (millis() - teammates[i].lastSeen) / 1000UL;
            delay(BLE_NOTIFY_GAP_MS);
            notifyPhone("SYS_MATE:" + teammates[i].name + "|"
                        + String(teammates[i].lat, 6) + "|"
                        + String(teammates[i].lon, 6) + "|"
                        + String((unsigned long)ageSec));
        }

        sendTripTelemetry();
    }
}

// The trip, for the phone's ongoing notification: the recording (distance
// and time) and the route on the map (how much is left, how far off it).
// Sent at the end of each telemetry tick, and once more when either ends.
static void sendTripTelemetry() {
    static bool tripSent = false, routeSent = false;
    char buf[96];

    if (isRecording) {
        unsigned long el = recStartedMs ? (millis() - recStartedMs) / 1000UL : millis() / 1000UL;
        snprintf(buf, sizeof(buf), "SYS_TRIP:1|%lu|%lu",
                 (unsigned long)lround(sessionTotalDistance * 1000.0), el);
        delay(BLE_NOTIFY_GAP_MS); notifyPhone(buf);
        tripSent = true;
    } else if (tripSent) {
        delay(BLE_NOTIFY_GAP_MS); notifyPhone("SYS_TRIP:0|0|0");
        tripSent = false;
    }

    if (currentKmlOverlay.length() == 0) {
        if (routeSent) { delay(BLE_NOTIFY_GAP_MS); notifyPhone("SYS_ROUTE:"); routeSent = false; }
        return;
    }
    if (!(hasGpsFix || simActive)) return;
    if (kmlCacheFor != currentKmlOverlay) loadKMLCache();   // the map was not opened since boot
    double lat, lon, offKm, leftKm;
    getGpsPosition(lat, lon);
    if (!routeProgress(lat, lon, offKm, leftKm)) return;
    String name = currentKmlOverlay;
    if (name.startsWith("/")) name = name.substring(1);
    if (name.endsWith(".kml") || name.endsWith(".KML")) name = name.substring(0, name.length() - 4);
    name.replace("|", "_");
    if (name.length() > 40) name = name.substring(0, 40);
    snprintf(buf, sizeof(buf), "SYS_ROUTE:%s|%ld|%ld|%ld", name.c_str(),
             lround(routeTotalKm() * 1000.0), lround(leftKm * 1000.0), lround(offKm * 1000.0));
    delay(BLE_NOTIFY_GAP_MS); notifyPhone(buf);
    routeSent = true;
}

void sendInputPrompt(String msg) { 
    notifyPhone(">> " + msg); 
}

// One line from the phone: a command, or text for the current screen.
static void handleBleLine(char *localBuf) {
    localBuf[BLE_RX_BUF_SIZE - 1] = '\0';
    String btMsg = String(localBuf);
    btMsg.trim();
    if (btMsg.length() == 0) return;

    if (introMode) introMode = false;
    if (btMsg == "INPUT") return;
    
    pingActivity();
    
    if (!processVirtualCommand(btMsg)) {
        // A protocol line this firmware does not know is NOT text from the
        // user. Without this guard it fell through to executeSendMsg() and
        // went out over LoRa: an app newer than the firmware could put a
        // Wi-Fi password on the air (CMD_WOTA:<ssid>|<password>|...).
        if (btMsg.startsWith("CMD_") || btMsg.startsWith("SYS_")) {
            int colon = btMsg.indexOf(':');
            notifyPhone("SYS_UNKNOWN:" + (colon > 0 ? btMsg.substring(0, colon) : btMsg));
            return;
        }

        bool inSetup = inSetupPage();
        
        if (inSetup) {
            processInitInput(btMsg);
        }
        else if (currentState == PAGE_KEYBOARD) { 
            msgDraft = btMsg; 
            if(msgDraft.length() > MAX_MESSAGE_LEN) msgDraft = msgDraft.substring(0, MAX_MESSAGE_LEN); 
            requestUIUpdate = true; 
            fullRefreshNeeded = false; 
        }
        else if (currentState == PAGE_TEAM_NAME_EDIT) {
            teamDraft = btMsg;
            if(teamDraft.length() > MAX_TEAM_LEN) teamDraft = teamDraft.substring(0, MAX_TEAM_LEN);
            setTeamName(teamDraft);
            currentState = PAGE_MENU_TEAM;
            fullRefreshNeeded = true; 
            requestUIUpdate = true; 
        }
        else if (currentPowerMode != STEALTH_MODE) {
            String tmp = msgDraft;
            msgDraft = btMsg;
            if(msgDraft.length() > MAX_MESSAGE_LEN) msgDraft = msgDraft.substring(0, MAX_MESSAGE_LEN);
            executeSendMsg();
            msgDraft = tmp;
        }
    }
}

// Restarts Bluetooth (a pairing setting changed): the link drops and the
// phone reconnects with the new rules.
static void restartBLE() {
    dropPhoneLink();
    BLEDevice::deinit(false);
    deviceConnected = false;
    oldDeviceConnected = false;
    introMode = false;
    promptNeedsResend = false;
    pServer = NULL;
    pTxCharacteristic = NULL;
    initBLE();
}

// Security events from the host task, acted on here in loop().
static void servicePairing() {
    if (bleAuthEvent) {
        bleAuthEvent = false;
        bool wasShown = blePasskeyShown;
        blePasskeyShown = false;
        if (bleAuthOk) {
            bleLinkTrusted = true;
            if (bleAuthBonded) keepOnlyBond(bleAuthPeer);
            if (wasShown) { blePairNotice = 1; blePairNoticeAt = millis(); }
        } else if (blePairRequired) {
            // A wrong code, a cancel on the phone, or a phone whose old
            // pairing GLYPH no longer has.
            blePairNotice = -1;
            blePairNoticeAt = millis();
        }
        if (wasShown || !bleAuthOk) { requestUIUpdate = true; fullRefreshNeeded = false; }
    }
    if (blePasskeyShown) {
        if (blePasskeyAt == 0) {
            blePasskeyAt = millis();
            requestUIUpdate = true;
            fullRefreshNeeded = false;
        }
        pingActivity();                       // no standby while someone types the code
        if (millis() - blePasskeyAt > PASSKEY_TIMEOUT_MS || !deviceConnected) {
            blePasskeyShown = false;
            requestUIUpdate = true;
            fullRefreshNeeded = false;
        }
    } else {
        blePasskeyAt = 0;
    }
    if (blePairNotice != 0 && millis() - blePairNoticeAt > PAIR_NOTICE_MS) {
        blePairNotice = 0;
        requestUIUpdate = true;
        fullRefreshNeeded = false;
    }
    // Let the answer reach the phone before the link goes.
    if ((bleRestartPending || bleForgetPending) && millis() - bleActionAt > 200) {
        if (bleForgetPending) {
            bleForgetPending = false;
            dropPhoneLink();
            ble_store_clear();
            updateAdvertising();
        }
        if (bleRestartPending) {
            bleRestartPending = false;
            restartBLE();
        }
        if (currentState == PAGE_MENU_PHONE) { requestUIUpdate = true; fullRefreshNeeded = false; }
    }
}

void checkBLEInput() {
    servicePairing();
    serviceAdvertising();
    // The link counts as up once it can be used: with pairing on, after
    // encryption. Lines sent before that are dropped by the stack.
    bool linkReady = deviceConnected && (!blePairRequired || bleLinkTrusted);
    if (!deviceConnected) bleLinkTrusted = false;

    if (linkReady && !oldDeviceConnected) {
        oldDeviceConnected = true;
        phoneConnectedTime = millis();
        introMode = true;
        promptNeedsResend = true;

        notifyPhone(isRecording ? "SYS_REC:1" : "SYS_REC:0");
        delay(BLE_NOTIFY_GAP_MS);
        sendPairState();
        if (currentState == PAGE_MENU_PHONE) { requestUIUpdate = true; fullRefreshNeeded = false; }
    }
    
    // Any link that ends, even one that never got as far as encryption (a
    // pairing that failed), stopped advertising: start it again.
    static bool hadLink = false;
    if (deviceConnected) hadLink = true;
    if (!deviceConnected && hadLink) {
        hadLink = false;
        delay(500);
        // The "already paired" flag may have changed with this link.
        updateAdvertising();
        if (pServer) startFastAdvertising();
        oldDeviceConnected = false;
        introMode = false;
        promptNeedsResend = false;
        phoneHold = false;               // the next link asks again if it wants it
    }

    if (introMode && (millis() - phoneConnectedTime > 10000)) {
        introMode = false;
    }

    serviceSetup(oldDeviceConnected && deviceConnected);

    // Drain everything that arrived since the last pass, oldest first.
    for (int k = 0; k < BLE_RX_SLOTS; k++) {
        char localBuf[BLE_RX_BUF_SIZE];
        bool have = false;
        portENTER_CRITICAL(&bleMux);
        if (bleRxCount > 0) {
            memcpy(localBuf, (const void*)bleRxQueue[bleRxTail], BLE_RX_BUF_SIZE);
            bleRxTail = (bleRxTail + 1) % BLE_RX_SLOTS;
            bleRxCount = bleRxCount - 1;
            have = true;
        }
        portEXIT_CRITICAL(&bleMux);
        if (!have) break;
        handleBleLine(localBuf);
    }
}
