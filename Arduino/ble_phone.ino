//file name:ble_phone.ino
#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// The MTU the phone actually agreed to. We ASK for BLE_REQUESTED_MTU, but the
// phone decides: Android usually grants it, iOS settles at 185, and a phone
// that never negotiates stays at the 23-byte default. 0 means "not told yet".
static volatile uint16_t negotiatedMTU = 0;

class MyServerCallbacks: public BLEServerCallbacks {
    void onConnect(BLEServer* srv) {
        deviceConnected = true;
        negotiatedMTU = 0;
        // Advertising used to be restarted here, which left the device
        // connectable while already connected: a second phone could attach and
        // both would then fight over the same single receive buffer.
        // Advertising is restarted on disconnect instead, in checkBLEInput().
    }

    void onDisconnect(BLEServer* srv) {
        deviceConnected = false;
        negotiatedMTU = 0;
        bleDisconnects = bleDisconnects + 1;
    }

#if defined(CONFIG_BLUEDROID_ENABLED)
    void onMtuChanged(BLEServer* srv, esp_ble_gatts_cb_param_t* param) {
        negotiatedMTU = param->mtu.mtu;
    }
#endif

#if defined(CONFIG_BLUEDROID_ENABLED)
    // The stack calls this in addition to the one above, and only this one
    // carries the peer address, which updateConnParams needs. Guarded because
    // the parameter type does not exist in a NimBLE build.
    void onConnect(BLEServer* srv, esp_ble_gatts_cb_param_t *param) {
        // THE SUPERVISION TIMEOUT IS THE REASON THE LINK KEPT DROPPING.
        //
        // The phone proposes the timing and the device just lives with it, and
        // phones propose a short timeout - often around two seconds. Two
        // seconds of a hand over the antenna, a body between phone and device,
        // or a busy 2.4 GHz band is enough for the link to be declared dead.
        // In the middle of a firmware update that means starting from zero.
        //
        // Units are the Bluetooth ones: interval in 1.25 ms steps, timeout in
        // 10 ms steps. 12-24 keeps packets 15-30 ms apart, fast enough to push
        // 1.4 MB through in a few minutes; 600 gives the link six seconds of
        // silence before either side gives up.
        srv->updateConnParams(param->connect.remote_bda, 12, 24, 0, 600);
    }
#endif
};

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
    BLEDevice::init("GLYPH");
    // Without this only 20 bytes per notification are usable and a 40 KB track
    // takes minutes to download. A phone that refuses negotiates down by itself.
    BLEDevice::setMTU(BLE_REQUESTED_MTU);
    pServer = BLEDevice::createServer();
    pServer->setCallbacks(new MyServerCallbacks());
    BLEService *pService = pServer->createService(SERVICE_UUID);
    pTxCharacteristic = pService->createCharacteristic(
                            CHARACTERISTIC_UUID_TX,
                            BLECharacteristic::PROPERTY_NOTIFY
                        );
    pTxCharacteristic->addDescriptor(new BLE2902());
    BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
                                                CHARACTERISTIC_UUID_RX,
                                                BLECharacteristic::PROPERTY_WRITE
                                            );
    pRxCharacteristic->setCallbacks(new MyCallbacks());
    pService->start();
    pServer->getAdvertising()->start();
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
        snprintf(buf, sizeof(buf), "SYS_BATT:%d", batteryChargePercent());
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
    }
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

void checkBLEInput() {
    if (deviceConnected && !oldDeviceConnected) {
        oldDeviceConnected = true;
        phoneConnectedTime = millis();
        introMode = true;
        promptNeedsResend = true;

        notifyPhone(isRecording ? "SYS_REC:1" : "SYS_REC:0");
    }
    
    if (!deviceConnected && oldDeviceConnected) {
        delay(500);
        if (pServer) pServer->startAdvertising();
        oldDeviceConnected = false;
        introMode = false;
        promptNeedsResend = false;
    }

    if (introMode && (millis() - phoneConnectedTime > 10000)) {
        introMode = false;
    }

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
