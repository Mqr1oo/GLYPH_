//file name:glyph_wifi_ota.ino
//
// Firmware updates over Wi-Fi, downloaded by the device itself.
//
// The phone used to carry the image: 1.4 MB in 168-byte pieces, every piece
// acknowledged, which is roughly ten minutes of holding a phone still next to
// the device and losing everything if the link blinked. The device has Wi-Fi.
// Over Wi-Fi the same image lands in well under a minute, and the phone only
// has to say where to get it.
//
// The whole thing is a state machine driven from loop(). Connecting to an
// access point takes seconds and downloading takes tens of them; doing either
// in one blocking call would freeze the buttons and the screen, and trip the
// watchdog.

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <esp_ota_ops.h>

enum WotaState : uint8_t { WOTA_IDLE, WOTA_CONNECTING, WOTA_DOWNLOADING };

static WotaState wotaState = WOTA_IDLE;
static String    wotaUrl;
static uint32_t  wotaStarted   = 0;
static uint32_t  wotaTotal     = 0;
static uint32_t  wotaGot       = 0;
static int       wotaLastPct   = -1;

static WiFiClientSecure *wotaTls    = NULL;
static WiFiClient       *wotaPlain  = NULL;
static HTTPClient       *wotaHttp   = NULL;

static void wotaCleanup() {
    if (wotaHttp)  { wotaHttp->end(); delete wotaHttp;  wotaHttp  = NULL; }
    if (wotaTls)   { delete wotaTls;   wotaTls   = NULL; }
    if (wotaPlain) { delete wotaPlain; wotaPlain = NULL; }
    // Wi-Fi left on is the most expensive thing this device can do to its
    // battery, so it goes off the moment it is no longer needed.
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    wotaUrl = "";
    wotaState = WOTA_IDLE;
}

void abortWifiOta(const char *reason) {
    if (wotaState == WOTA_DOWNLOADING) Update.abort();
    wotaCleanup();
    if (reason) notifyPhone(String("SYS_WOTA_ERR:") + reason);
}

// Is there anywhere to write an update at all? With a single application
// partition the answer is no, and it is worth saying so precisely: the device
// would otherwise fail with a vague error every time, forever.
bool otaPartitionAvailable() {
    return esp_ota_get_next_update_partition(NULL) != NULL;
}

uint32_t otaPartitionBytes() {
    const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
    return p ? (uint32_t)p->size : 0;
}

// CMD_WOTA:<ssid>|<password>|<url>
void startWifiOta(const String &arg) {
    if (wotaState != WOTA_IDLE) { notifyPhone("SYS_WOTA_ERR:ALREADY RUNNING"); return; }

    if (!otaPartitionAvailable()) {
        notifyPhone("SYS_WOTA_ERR:NO SECOND SLOT");
        return;
    }

    int a = arg.indexOf('|');
    int b = arg.indexOf('|', a + 1);
    if (a <= 0 || b <= a) { notifyPhone("SYS_WOTA_ERR:BAD ARGS"); return; }

    String ssid = arg.substring(0, a);
    String pass = arg.substring(a + 1, b);
    wotaUrl     = arg.substring(b + 1);
    wotaUrl.trim();

    if (ssid.length() == 0 || wotaUrl.length() < 8) {
        notifyPhone("SYS_WOTA_ERR:BAD ARGS"); wotaUrl = ""; return;
    }

    WiFi.persistent(false);          // no writing the password into flash
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : NULL);

    wotaState   = WOTA_CONNECTING;
    wotaStarted = millis();
    wotaGot     = 0;
    wotaTotal   = 0;
    wotaLastPct = -1;
    pingActivity();
    notifyPhone("SYS_WOTA_STATE:joining " + ssid);
}

static void wotaBeginDownload() {
    wotaHttp = new HTTPClient();
    bool https = wotaUrl.startsWith("https:");

    if (https) {
        wotaTls = new WiFiClientSecure();
        // The certificate is not checked. What protects the device is the image
        // itself: the ESP32 header carries a checksum and a SHA-256, and
        // Update.end() refuses anything that does not add up, so a corrupted or
        // truncated download is rejected rather than booted. It does NOT prove
        // where the file came from - on a network you do not trust, use the
        // cable.
        wotaTls->setInsecure();
        wotaTls->setTimeout(15);
        if (!wotaHttp->begin(*wotaTls, wotaUrl)) { abortWifiOta("BAD URL"); return; }
    } else {
        wotaPlain = new WiFiClient();
        if (!wotaHttp->begin(*wotaPlain, wotaUrl)) { abortWifiOta("BAD URL"); return; }
    }

    wotaHttp->setTimeout(15000);
    wotaHttp->setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    wotaHttp->addHeader("Cache-Control", "no-cache");

    int code = wotaHttp->GET();
    if (code != HTTP_CODE_OK) {
        abortWifiOta((String("HTTP ") + String(code)).c_str());
        return;
    }

    int len = wotaHttp->getSize();
    if (len <= 65536) { abortWifiOta("FILE TOO SMALL"); return; }
    if ((uint32_t)len > otaPartitionBytes()) {
        abortWifiOta("IMAGE LARGER THAN THE SLOT");
        return;
    }

    // This erases the spare partition and takes a few seconds.
    notifyPhone("SYS_WOTA_STATE:clearing space");
    if (!Update.begin((size_t)len, U_FLASH)) {
        abortWifiOta(Update.errorString());
        return;
    }

    wotaTotal = (uint32_t)len;
    wotaGot   = 0;
    wotaState = WOTA_DOWNLOADING;
    notifyPhone("SYS_WOTA_SIZE:" + String(wotaTotal));
}

void serviceWifiOta() {
    if (wotaState == WOTA_IDLE) return;

    pingActivity();      // no standby and no screen sleep mid-update

    if (wotaState == WOTA_CONNECTING) {
        if (WiFi.status() == WL_CONNECTED) {
            notifyPhone("SYS_WOTA_STATE:downloading");
            wotaBeginDownload();
            return;
        }
        if (millis() - wotaStarted > WOTA_JOIN_TIMEOUT_MS) {
            abortWifiOta("COULD NOT JOIN THE NETWORK");
        }
        return;
    }

    // DOWNLOADING: a bounded slice per pass, so the rest of the device keeps
    // running. The stream stays open between passes.
    WiFiClient *stream = wotaHttp->getStreamPtr();
    if (!stream) { abortWifiOta("STREAM LOST"); return; }

    uint8_t buf[WOTA_READ_CHUNK];
    uint32_t budget = WOTA_BYTES_PER_LOOP;

    while (budget > 0 && wotaGot < wotaTotal) {
        size_t avail = stream->available();
        if (avail == 0) break;
        size_t want = avail;
        if (want > sizeof(buf))  want = sizeof(buf);
        if (want > budget)       want = budget;

        int n = stream->readBytes(buf, want);
        if (n <= 0) break;
        if (Update.write(buf, n) != (size_t)n) { abortWifiOta(Update.errorString()); return; }
        wotaGot += n;
        budget  -= n;
    }

    const int pct = wotaTotal ? (int)((uint64_t)wotaGot * 100 / wotaTotal) : 0;
    if (pct != wotaLastPct && pct % 5 == 0) {
        wotaLastPct = pct;
        notifyPhone("SYS_WOTA:" + String(pct));
    }

    if (wotaGot >= wotaTotal) {
        if (!Update.end(true)) {
            String why = Update.errorString();
            wotaCleanup();
            notifyPhone("SYS_WOTA_ERR:" + why);
            return;
        }
        wotaCleanup();
        notifyPhone("SYS_WOTA_DONE");
        delay(400);           // let the notification leave before the reset
        ESP.restart();
        return;
    }

    // The connection died mid-file: stop rather than wait forever.
    if (!wotaHttp->connected() && wotaGot < wotaTotal) {
        abortWifiOta("CONNECTION LOST");
        return;
    }
    if (millis() - wotaStarted > WOTA_TOTAL_TIMEOUT_MS) {
        abortWifiOta("TOOK TOO LONG");
    }
}

bool wifiOtaBusy() { return wotaState != WOTA_IDLE; }
