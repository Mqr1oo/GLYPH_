//file name:glyph_satellite.ino
//
// Satellites that talk LoRa in GLYPH's own band, the kind the TinyGS network
// listens to: where each one is, when it passes, and, during a pass, listening
// to it. Receive only: GLYPH never transmits to a satellite.
//
// The app downloads the orbits when it has internet and sends them over; from
// then on GLYPH works everything out alone. Orbits stay good for about a week.
//
// From the phone:
//   CMD_SATCLR                  forget the list
//   CMD_SAT:slot|name|MHz|kHz|SF|CR|sync hex|epoch|incl|raan|ecc|argp|ma|n|ndot
//   CMD_SATEND                  keep the list and work out the passes
//   CMD_SATPOS:lat|lon          where we are, for when the GPS has no fix
//   CMD_SATAUTO:0|1             listen by itself during good passes
//   CMD_SATS                    answers:
//     SYS_SATAUTO:0|1
//     SYS_SAT:slot|name|MHz|epoch|packets heard
//     SYS_SATNOW:slot|az|el|km|lat|lon
//     SYS_SATPASS:slot|start|top|end|max el|az in|az out   (up to three each)
//     SYS_SATS_END
// On its own: SYS_SATON:slot|MHz / SYS_SATOFF, and for a packet
//   SYS_SATRX:name|rssi|snr|bytes|hex

static const int   SAT_SLOTS = 6, SAT_PASSES = 3;
static const float SAT_PASS_EL = 10.0f;         // a pass is the time above this
static const float SAT_LISTEN_EL = 25.0f;       // and worth listening to from this top
static const double SAT_WINDOW_H = 1.5;         // searched in one go: keeps loop() responsive
static const double SAT_AHEAD_H = 72;

struct SatSlot {
    char          name[18];
    float         mhz, bw;
    uint8_t       sf, cr, sync;
    OrbitElements el;
};

static SatSlot   sats[SAT_SLOTS];
static int       satCount = 0;
static OrbitPass satPasses[SAT_SLOTS][SAT_PASSES];
static uint8_t   satPassCount[SAT_SLOTS];
static double    satSearched[SAT_SLOTS];        // passes are known up to here
static uint16_t  satHeard[SAT_SLOTS];
static bool      satAuto = false;
static float     satLat = 0, satLon = 0;
static bool      satHasPos = false;
static int       satShown = 0, satView = 0;     // what the page shows
static int       satOn = -1;                    // the one being listened to
static float     satTuned = 0;
static uint32_t  satPauseUntil = 0;             // the mesh has the radio until then
static String    satLastRx = "";

bool satListening() { return satOn >= 0; }
bool satAutoOn() { return satAuto; }

static double satNow() {
    const time_t t = time(nullptr);
    return t > 1700000000 ? (double)t : 0;      // 0: the clock is not set yet
}

static void satForgetPasses() {
    memset(satPassCount, 0, sizeof(satPassCount));
    memset(satSearched, 0, sizeof(satSearched));
}

void satBegin() {
    const size_t n = prefs.getBytesLength("sats");
    if (n && n % sizeof(SatSlot) == 0 && n <= sizeof(sats)) {
        prefs.getBytes("sats", sats, n);
        satCount = n / sizeof(SatSlot);
    }
    satAuto = prefs.getBool("satauto", false);
    satLat = prefs.getFloat("satlat", 0);
    satLon = prefs.getFloat("satlon", 0);
    satHasPos = satLat != 0 || satLon != 0;
    satForgetPasses();
}

// The GPS when it has a fix, else the last place known. Moving 20 km starts
// the pass list again.
static bool satPlace(double &lat, double &lon) {
    if (hasGpsFix && !simActive) {
        getGpsPosition(lat, lon);
        if ((lat != 0 || lon != 0) && (!satHasPos || calculateDistance(satLat, satLon, lat, lon) > 20.0)) {
            satLat = lat; satLon = lon; satHasPos = true;
            prefs.putFloat("satlat", satLat);
            prefs.putFloat("satlon", satLon);
            satForgetPasses();
        }
    }
    lat = satLat; lon = satLon;
    return satHasPos;
}

// ---------------------------------------------------------------- listening
void satStop() {
    if (satOn < 0) return;
    satOn = -1;
    radio.standby();
    radio.setFrequency(bandChannelMHz(currentFreq));
    applyRadioProfile();
    radioListen();
    notifyPhone("SYS_SATOFF");
    requestUIUpdate = true;
}

static float satFrequency(const SatSlot &s, double now) {
    return s.mhz + (float)(orbDoppler(s.el, now, satLat, satLon, s.mhz * 1e6) / 1e6);
}

static void satStart(int i, double now) {
    const SatSlot &s = sats[i];
    radio.standby();
    satTuned = satFrequency(s, now);
    int st = radio.setFrequency(satTuned);
    if (st == RADIOLIB_ERR_NONE) st = radio.setBandwidth(s.bw);
    if (st == RADIOLIB_ERR_NONE) st = radio.setSpreadingFactor(s.sf);
    if (st == RADIOLIB_ERR_NONE) st = radio.setCodingRate(s.cr);
    if (st == RADIOLIB_ERR_NONE) st = radio.setSyncWord(s.sync);
    if (st == RADIOLIB_ERR_NONE) st = radio.setPreambleLength(8);
    satOn = i;                                  // so satStop() puts the mesh back
    if (st != RADIOLIB_ERR_NONE || radio.startReceive() != RADIOLIB_ERR_NONE) {
        satStop();
        satPauseUntil = millis() + 60000;
        return;
    }
    notifyPhone("SYS_SATON:" + String(i) + "|" + String(s.mhz, 3));
    requestUIUpdate = true;
}

static void satRead() {
    if (digitalRead(RADIO_DIO1) == LOW) return;
    uint8_t pkt[255];
    const size_t len = radio.getPacketLength();
    const bool ok = len > 0 && len <= sizeof(pkt) && radio.readData(pkt, len) == RADIOLIB_ERR_NONE;
    const float rssi = radio.getRSSI(), snr = radio.getSNR();
    radio.startReceive();
    if (!ok) return;
    satHeard[satOn]++;
    String hex;
    hex.reserve(130);
    for (size_t i = 0; i < len && i < 60; i++) {
        char b[3];
        snprintf(b, sizeof(b), "%02x", pkt[i]);
        hex += b;
    }
    char head[72];
    snprintf(head, sizeof(head), "SYS_SATRX:%s|%.0f|%.1f|%u|", sats[satOn].name, rssi, snr, (unsigned)len);
    notifyPhone(head + hex);
    satLastRx = formatLocalTime() + " " + String(rssi, 0) + " dBm";
    pushLoraHistory("<< [" + formatLocalTime() + "] SAT " + String(sats[satOn].name) + " " + String((unsigned)len) + " B, " + String(rssi, 0) + " dBm");
    if (sdDetected) {
        acquireSD();
        File f = SD.open("/satellites.csv", FILE_APPEND);
        if (f) {
            f.printf("%lu,%s,%.4f,%.0f,%.1f,%s\n", (unsigned long)time(nullptr), sats[satOn].name, satTuned, rssi, snr, hex.c_str());
            f.close();
        }
    }
    requestUIUpdate = true;
}

static OrbitPass *satCurrentPass(int i, double now) {
    for (int k = 0; k < satPassCount[i]; k++)
        if (satPasses[i][k].start <= now && satPasses[i][k].end > now) return &satPasses[i][k];
    return nullptr;
}

// A pass to listen to right now, the highest one; -1 when there is none.
// Also asked from standby, where it only compares times.
int satDue() {
    if (!satAuto || !satCount || !health.radioOk || currentPowerMode != NORMAL_MODE || sosArmed()
        || (int32_t)(millis() - satPauseUntil) < 0) return -1;
    const double now = satNow();
    int best = -1;
    float top = SAT_LISTEN_EL;
    for (int i = 0; i < satCount && now > 0; i++) {
        if (sats[i].mhz < 800) continue;        // shown, but this antenna is deaf down there
        const OrbitPass *p = satCurrentPass(i, now);
        if (p && p->maxEl >= top) { top = p->maxEl; best = i; }
    }
    return best;
}

// The mesh needs the radio (a message of ours, an SOS): it comes first.
void satYield(uint32_t ms) {
    satPauseUntil = millis() + ms;
    satStop();
}

// One small piece of work a pass through loop().
void serviceSatellites() {
    if (!satCount) return;
    const double now = satNow();
    double lat, lon;
    if (now == 0 || !satPlace(lat, lon)) return;

    if (satOn >= 0) {
        satRead();
        const int due = satDue();
        if (due != satOn) { satStop(); return; }
        sessionActivityTime = millis();         // no standby in the middle of a pass
        static uint32_t tunedAt = 0;
        if (millis() - tunedAt > 4000) {
            tunedAt = millis();
            const float f = satFrequency(sats[satOn], now);
            if (fabsf(f - satTuned) > 0.0015f && digitalRead(RADIO_DIO1) == LOW) {
                radio.standby();
                radio.setFrequency(f, true);
                radio.startReceive();
                satTuned = f;
            }
        }
    } else {
        const int due = satDue();
        if (due >= 0) { satStart(due, now); return; }
    }

    static uint32_t drawnAt = 0;
    if (currentState == PAGE_SAT && millis() - drawnAt > 15000) {
        drawnAt = millis();
        requestUIUpdate = true;
        fullRefreshNeeded = false;
    }

    static uint32_t searchedAt = 0;
    if (millis() - searchedAt < 60) return;
    for (int i = 0; i < satCount; i++) {
        while (satPassCount[i] && satPasses[i][0].end < now) {
            for (int k = 1; k < satPassCount[i]; k++) satPasses[i][k - 1] = satPasses[i][k];
            satPassCount[i]--;
        }
        if (satSearched[i] < now) satSearched[i] = now;
        if (satPassCount[i] >= SAT_PASSES || satSearched[i] > now + SAT_AHEAD_H * 3600) continue;
        OrbitPass p;
        if (orbNextPass(sats[i].el, satSearched[i], SAT_WINDOW_H, lat, lon, SAT_PASS_EL, p)) {
            satPasses[i][satPassCount[i]++] = p;
            satSearched[i] = p.end + 60;
            if (currentState == PAGE_SAT && i == satShown) requestUIUpdate = true;
        } else {
            satSearched[i] += SAT_WINDOW_H * 3600;
        }
        searchedAt = millis();
        return;
    }
}

void satToggleAuto(bool on) {
    satAuto = on;
    prefs.putBool("satauto", on);
    if (!on) satStop();
    satPauseUntil = millis();
    notifyPhone(on ? "SYS_SATAUTO:1" : "SYS_SATAUTO:0");
    requestUIUpdate = true;
}

// ---------------------------------------------------------------- phone
static void satReport() {
    notifyPhone(satAuto ? "SYS_SATAUTO:1" : "SYS_SATAUTO:0");
    delay(BLE_NOTIFY_GAP_MS);
    const double now = satNow();
    char b[150];
    for (int i = 0; i < satCount; i++) {
        snprintf(b, sizeof(b), "SYS_SAT:%d|%s|%.3f|%.0f|%u", i, sats[i].name, sats[i].mhz, sats[i].el.epoch, satHeard[i]);
        notifyPhone(b);
        delay(BLE_NOTIFY_GAP_MS);
        if (now > 0 && satHasPos) {
            const OrbitLook o = orbLook(sats[i].el, now, satLat, satLon);
            snprintf(b, sizeof(b), "SYS_SATNOW:%d|%.0f|%.0f|%.0f|%.2f|%.2f", i, o.az, o.el, o.rangeKm, o.lat, o.lon);
            notifyPhone(b);
            delay(BLE_NOTIFY_GAP_MS);
        }
        for (int k = 0; k < satPassCount[i]; k++) {
            const OrbitPass &p = satPasses[i][k];
            snprintf(b, sizeof(b), "SYS_SATPASS:%d|%.0f|%.0f|%.0f|%.0f|%.0f|%.0f", i, p.start, p.top, p.end, p.maxEl, p.azStart, p.azEnd);
            notifyPhone(b);
            delay(BLE_NOTIFY_GAP_MS);
        }
    }
    notifyPhone("SYS_SATS_END");
}

static bool satParse(const String &line) {
    String f[15];
    int n = 0, from = 0;
    while (n < 15) {
        const int bar = line.indexOf('|', from);
        f[n++] = bar < 0 ? line.substring(from) : line.substring(from, bar);
        if (bar < 0) break;
        from = bar + 1;
    }
    if (n != 15) return false;
    const int i = f[0].toInt();
    if (i != satCount || i >= SAT_SLOTS) return false;
    SatSlot s;
    memset(&s, 0, sizeof(s));
    strlcpy(s.name, f[1].c_str(), sizeof(s.name));
    s.mhz = f[2].toFloat();
    s.bw = f[3].toFloat();
    s.sf = f[4].toInt();
    s.cr = f[5].toInt();
    s.sync = (uint8_t)strtoul(f[6].c_str(), nullptr, 16);
    auto num = [&](int k) { return strtod(f[k].c_str(), nullptr); };
    s.el = { num(7), num(8), num(9), num(10), num(11), num(12), num(13), num(14) };
    if (!s.name[0] || s.mhz < 150 || s.mhz > 960 || s.sf < 5 || s.sf > 12 || s.cr < 5 || s.cr > 8 || !orbValid(s.el)) return false;
    sats[satCount++] = s;
    return true;
}

// True when the line was one.
bool handleSatCommand(const String &cmd) {
    if (!cmd.startsWith("CMD_SAT")) return false;
    if (cmd == "CMD_SATCLR") { satStop(); satCount = 0; satShown = 0; satForgetPasses(); memset(satHeard, 0, sizeof(satHeard)); }
    else if (cmd.startsWith("CMD_SAT:")) { if (!satParse(cmd.substring(8))) notifyPhone("SYS_SAT_ERR:BAD LINE"); }
    else if (cmd == "CMD_SATEND") {
        prefs.putBytes("sats", sats, satCount * sizeof(SatSlot));
        satForgetPasses();
        notifyPhone("SYS_SATOK:" + String(satCount));
        requestUIUpdate = true;
    }
    else if (cmd.startsWith("CMD_SATPOS:")) {
        const int bar = cmd.indexOf('|');
        const float la = cmd.substring(11, bar).toFloat(), lo = cmd.substring(bar + 1).toFloat();
        if (bar > 11 && !hasGpsFix && fabsf(la) <= 90 && fabsf(lo) <= 180 && (la != 0 || lo != 0)
            && (!satHasPos || calculateDistance(satLat, satLon, la, lo) > 20.0)) {
            satLat = la; satLon = lo; satHasPos = true;
            prefs.putFloat("satlat", la);
            prefs.putFloat("satlon", lo);
            satForgetPasses();
        }
    }
    else if (cmd.startsWith("CMD_SATAUTO:")) satToggleAuto(cmd.substring(12) == "1");
    else if (cmd == "CMD_SATS") satReport();
    else return false;
    return true;
}

// ---------------------------------------------------------------- the page
static const char *satCompass(float az) {
    static const char *const D[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    return D[((int)lroundf(az / 45.0f)) & 7];
}

static String satSpan(double s) {
    char b[16];
    const long m = (long)(s / 60);
    if (m >= 60) snprintf(b, sizeof(b), "%ldh %02ldm", m / 60, m % 60);
    else if (m >= 1) snprintf(b, sizeof(b), "%ld min", m);
    else snprintf(b, sizeof(b), "%ld s", (long)s);
    return String(b);
}

String satMenuState() {
    if (!satCount) return "NO DATA";
    if (satOn >= 0) return "LISTENING";
    const double now = satNow();
    double first = 0;
    for (int i = 0; i < satCount; i++)
        if (satPassCount[i] && (first == 0 || satPasses[i][0].start < first)) first = satPasses[i][0].start;
    if (now == 0 || first == 0) return "...";
    return first <= now ? "OVERHEAD" : satSpan(first - now);
}

static void satText(int x, int y, const String &s) { u8g2Fonts.setCursor(x, y); u8g2Fonts.print(s); }

static void satDrawDot(int x, int y) {
    display.fillCircle(x, y, 5, GxEPD_WHITE);
    display.fillCircle(x, y, 3, GxEPD_BLACK);
    display.drawCircle(x, y, 5, GxEPD_BLACK);
}

// The sky over us: the rim is the horizon, the middle is straight up.
static void satDrawSky(const SatSlot &s, const OrbitPass *p, double now, const OrbitLook &o) {
    const int cx = 52, cy = 71, r = 47;
    display.drawCircle(cx, cy, r, GxEPD_BLACK);
    for (int a = 0; a < 360; a += 12)
        display.drawPixel(cx + (int)lroundf(r * 0.5f * cosf(a * DEG_TO_RAD)), cy + (int)lroundf(r * 0.5f * sinf(a * DEG_TO_RAD)), GxEPD_BLACK);
    display.drawPixel(cx, cy, GxEPD_BLACK);
    auto at = [&](const OrbitLook &l, int &x, int &y) {
        const float d = r * (90.0f - (l.el > 0 ? l.el : 0)) / 90.0f;
        x = cx + (int)lroundf(d * sinf(l.az * DEG_TO_RAD));
        y = cy - (int)lroundf(d * cosf(l.az * DEG_TO_RAD));
    };
    if (p) {
        int px = 0, py = 0;
        for (int k = 0; k <= 12; k++) {
            int x, y;
            at(orbLook(s.el, p->start + (p->end - p->start) * k / 12, satLat, satLon), x, y);
            if (k) display.drawLine(px, py, x, y, GxEPD_BLACK);
            else display.fillCircle(x, y, 2, GxEPD_BLACK);      // it comes up here
            px = x; py = y;
        }
    }
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    satText(cx - 2, cy - r + 9, "N"); satText(cx - 2, cy + r - 3, "S");
    satText(cx + r - 8, cy + 3, "E"); satText(cx - r + 4, cy + 3, "W");
    if (o.el > 0) { int x, y; at(o, x, y); satDrawDot(x, y); }
}

static void satDrawWorld(const SatSlot &s, double now, const OrbitLook &o) {
    const int x0 = 12, y0 = 23;
    display.drawBitmap(x0, y0, WORLD_MAP, WORLD_W, WORLD_H, GxEPD_BLACK);
    auto X = [&](float lon) { return x0 + (int)((lon + 180.0f) * (WORLD_W - 1) / 360.0f); };
    auto Y = [&](float lat) { return y0 + (int)((WORLD_TOP - lat) * (WORLD_H - 1) / (WORLD_TOP - WORLD_BOTTOM)); };
    for (int m = -45; m <= 45; m += 3) {                        // the orbit, before and after
        const OrbitLook l = orbLook(s.el, now + m * 60, satLat, satLon);
        display.fillRect(X(l.lon), Y(l.lat), m > 0 ? 2 : 1, m > 0 ? 2 : 1, GxEPD_BLACK);
    }
    const int hx = X(satLon), hy = Y(satLat);                    // us
    display.drawLine(hx - 4, hy, hx + 4, hy, GxEPD_BLACK);
    display.drawLine(hx, hy - 4, hx, hy + 4, GxEPD_BLACK);
    satDrawDot(X(o.lon), Y(o.lat));
}

void renderSatellites() {
    drawHeader(satCount ? String(sats[satShown % satCount].name) : String(tr_sat[currentLang]), false);
    const int contentW = display.width() - 30, cx = contentW + 15;
    display.drawLine(contentW, 20, contentW, GLASS_H, GxEPD_BLACK);
    drawSidebarBtn(cx, 34, "A", "EXT");
    drawSidebarBtn(cx, 58, "B", "VIEW");
    drawSidebarBtn(cx, 82, "C", "NEXT");
    drawSidebarBtn(cx, 106, "hB", satAuto ? "AUTO" : "OFF");
    if (satAuto) display.drawRoundRect(contentW + 2, 97, 26, 20, 3, GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);

    const double now = satNow();
    if (!satCount || now == 0 || !satHasPos) {
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        satText(10, 52, !satCount ? "No satellites yet" : now == 0 ? "The clock is not set" : "Where are we?");
        u8g2Fonts.setFont(u8g2_font_6x10_tf);
        satText(10, 72, !satCount ? "Connect the GLYPH app with" : "Go outside for a GPS fix, or");
        satText(10, 85, !satCount ? "internet: it loads the orbits." : "connect the GLYPH app.");
        return;
    }
    satShown %= satCount;
    const SatSlot &s = sats[satShown];
    const OrbitLook o = orbLook(s.el, now, satLat, satLon);
    if (satView == 1) { satDrawWorld(s, now, o); return; }

    const OrbitPass *p = satPassCount[satShown] ? &satPasses[satShown][0] : nullptr;
    satDrawSky(s, p, now, o);
    const int x = 108;
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_helvB12_tf);
    const bool up = p && p->start <= now;
    satText(x, 38, up ? String((int)lroundf(o.el)) + "\xC2\xB0 " + satCompass(o.az) : p ? satSpan(p->start - now) : String("..."));
    u8g2Fonts.setFont(u8g2_font_6x10_tf);
    satText(x, 50, satOn == satShown ? "LISTENING NOW" : up ? "overhead now" : p ? "until it rises" : "working it out");
    if (p) {
        time_t local = (time_t)p->start + timeOffset * 3600L + (timeOffset < 0 ? -timeOffsetMin : timeOffsetMin) * 60L;
        struct tm g;
        gmtime_r(&local, &g);
        char b[24];
        snprintf(b, sizeof(b), "%02d:%02d, %ld min", g.tm_hour, g.tm_min, lround((p->end - p->start) / 60));
        satText(x, 64, b);
        snprintf(b, sizeof(b), "top %.0f\xC2\xB0", p->maxEl);
        satText(x, 76, b);
        satText(x, 88, String(satCompass(p->azStart)) + " to " + satCompass(p->azEnd));
    }
    const long days = (long)((now - s.el.epoch) / 86400);
    satText(x, 102, satHeard[satShown] ? String(satHeard[satShown]) + " heard" : String(s.mhz, 2) + " MHz");
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    satText(x, 114, days > 10 ? "orbit " + String(days) + " days old" : satHeard[satShown] ? satLastRx : String(lround(o.rangeKm)) + " km away");
}

void handleSatButtons(bool pA, bool pB, bool pC) {
    if (pA) { currentState = PAGE_MENU_MAIN; }
    else if (pB) satView = (satView + 1) % 2;
    else if (pC && satCount) satShown = (satShown + 1) % satCount;
    fullRefreshNeeded = false;
    requestUIUpdate = true;
}
