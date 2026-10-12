// Suita de teste native pentru GLYPH.
//
// Ce testeaza: exact codul care ruleaza pe aparat. Fisierele .ino cu logica
// pura sunt incluse direct - nu sunt copii, nu sunt reimplementari.
//
// Ruleaza cu:  cd test && ./run.sh
//
// Nu ai nevoie de aparat, de card SD sau de radio. Dureaza cateva secunde.

#include "arduino_shim.h"

#include <cassert>
#include <iostream>
#include <vector>
#include <string>

// ---------------------------------------------------------------------------
// Globalele de care are nevoie codul testat.
// Pe aparat sunt definite in GLYPH_.ino; aici le declaram noi, ca sa nu tragem
// dupa noi tot firmware-ul cu tot cu drivere.
// ---------------------------------------------------------------------------
unsigned long g_fakeMillis = 100000;

String myTeam = "ALPHA";
bool   simActive = false;
bool   gps_ok = true;
bool   gpsTimeValid = true;
bool   useAmPmFormat = false;
int    timeOffset = 2;
int    timeOffsetMin = 0;

uint16_t gpsYear = 2026;
uint8_t  gpsMonth = 8, gpsDay = 28, gpsHour = 12, gpsMinute = 30, gpsSecond = 15;

struct Teammate {
    String name;
    double lat = 0, lon = 0;
    unsigned long lastSeen = 0;
    uint32_t lastCounter = 0;
};
static const int MAX_TEAMMATES = 5;
Teammate teammates[MAX_TEAMMATES];
int teammateCount = 0;

// Tipurile si constantele de protocol, identice cu cele din glyph_types.h.
// glyph_types.h nu poate fi inclus direct: trage dupa el glyph_config.h, care
// foloseste tipuri FreeRTOS. Daca schimbi protocolul acolo, schimba-l si aici -
// testele de mai jos verifica valorile, deci o diferenta iese imediat la iveala.
static const uint8_t PKT_V3_SECURE = 0xFB;
static const uint8_t PKT_V3_PUBLIC = 0xFA;
static const uint8_t PKT_V2_SECURE = 0xFD;
static const uint8_t PKT_V2_PUBLIC = 0xFC;
static const uint8_t PKT_V1_SECURE = 0xFE;
static const uint8_t PKT_V0_SECURE = 0xFF;
enum MsgType : uint8_t { MSG_TEXT = 1, MSG_SOS = 2, MSG_ACK = 3, MSG_PING = 4, MSG_PONG = 5 };

struct GlyphMessage {
    bool     valid       = false;
    bool     authentic   = false;
    bool     replay      = false;
    uint8_t  type        = MSG_TEXT;
    uint32_t counter     = 0;
    String   sender;
    String   body;
    bool     hasCoords   = false;
    double   lat = 0.0, lon = 0.0;
    uint8_t  hopsLeft    = 0;
    bool     meshCapable = false;
};

#define GLYPH_ACCEPT_LEGACY_CBC 1

// ---------------------------------------------------------------------------
// Codul real, inclus ca sursa.
// ---------------------------------------------------------------------------
#include "../Arduino/glyph_pure.ino"
#include "../Arduino/glyph_crypto.ino"
#include "../Arduino/glyph_protocol.ino"
#include "../Arduino/glyph_kml_parser.h"
#include "../Arduino/glyph_license_core.h"
#include "../Arduino/glyph_map_core.h"
#include "../Arduino/glyph_sat_core.h"
#include "mbedtls/base64.h"

// ---------------------------------------------------------------------------
// Micro-framework: fara dependinte, doar numaratoare.
// ---------------------------------------------------------------------------
static int g_checks = 0, g_failures = 0;
static const char* g_group = "";

#define GROUP(name) do { g_group = name; std::cout << "\n== " << name << "\n"; } while (0)

#define CHECK(cond, what) do {                                                  \
    g_checks++;                                                                 \
    if (!(cond)) {                                                              \
        g_failures++;                                                           \
        std::cout << "  FAIL  " << what << "   [" << __FILE__ << ":"            \
                  << __LINE__ << "]\n";                                         \
    }                                                                           \
} while (0)

#define CHECK_EQ_STR(a, b, what) do {                                           \
    g_checks++;                                                                 \
    std::string A = std::string((a).c_str()), B = std::string(b);               \
    if (A != B) {                                                               \
        g_failures++;                                                           \
        std::cout << "  FAIL  " << what << "\n         got: \"" << A            \
                  << "\"\n         want: \"" << B << "\"\n";                    \
    }                                                                           \
} while (0)

// ---------------------------------------------------------------------------
// 1. Conversia UTC -> ora locala
//
// Verificata contra bibliotecii standard pe toate combinatiile de ora si offset,
// pe date de granita: sfarsit de an, sfarsit de luna, 28 si 29 februarie in an
// bisect si nebisect.
// ---------------------------------------------------------------------------
static void expectLocal(int Y, int Mo, int D, int H, int Mi, int off,
                        int& gy, int& gmo, int& gd, int& gh) {
    struct tm t = {};
    t.tm_year = Y - 1900; t.tm_mon = Mo - 1; t.tm_mday = D;
    t.tm_hour = H; t.tm_min = Mi; t.tm_sec = 0;
    time_t base = timegm(&t) + (time_t)off * 3600;
    struct tm out;
    gmtime_r(&base, &out);
    gy = out.tm_year + 1900; gmo = out.tm_mon + 1; gd = out.tm_mday; gh = out.tm_hour;
}

static void testLocalTime() {
    GROUP("Conversia UTC -> ora locala");

    struct { int y, mo, d; } dates[] = {
        {2026, 8, 28}, {2026, 12, 31}, {2026, 1, 1},
        {2024, 2, 28}, {2024, 2, 29}, {2024, 3, 1},
        {2025, 2, 28}, {2025, 3, 1},  {2100, 2, 28},
        {2026, 4, 30}, {2026, 5, 1},
    };

    int mismatches = 0, total = 0;
    for (auto& dt : dates) {
        for (int h = 0; h < 24; h++) {
            for (int off = -12; off <= 14; off++) {
                gpsYear = (uint16_t)dt.y; gpsMonth = (uint8_t)dt.mo; gpsDay = (uint8_t)dt.d;
                gpsHour = (uint8_t)h; gpsMinute = 30; gpsSecond = 0;
                timeOffset = off;

                int y, mo, d, hh, mi, ss;
                getLocalDateTime(y, mo, d, hh, mi, ss);

                int ey, emo, ed, eh;
                expectLocal(dt.y, dt.mo, dt.d, h, 30, off, ey, emo, ed, eh);

                total++;
                if (y != ey || mo != emo || d != ed || hh != eh) {
                    if (mismatches < 3) {
                        std::cout << "  FAIL  " << dt.y << "-" << dt.mo << "-" << dt.d
                                  << " " << h << ":30 UTC" << (off >= 0 ? "+" : "") << off
                                  << "  got " << y << "-" << mo << "-" << d << " " << hh
                                  << "  want " << ey << "-" << emo << "-" << ed << " " << eh << "\n";
                    }
                    mismatches++;
                }
            }
        }
    }
    g_checks++;
    if (mismatches) { g_failures++; std::cout << "  " << mismatches << "/" << total << " nepotriviri\n"; }
    else std::cout << "  " << total << " combinatii de data/ora/offset, toate corecte\n";

    // Cazul concret care era gresit inainte: UTC+2, dupa ora 22:00 fisierul
    // primea data de ieri.
    gpsYear = 2026; gpsMonth = 8; gpsDay = 28; gpsHour = 23; gpsMinute = 30; gpsSecond = 0;
    timeOffset = 2;
    CHECK_EQ_STR(formatLocalDateFile(), "29_08_2026", "trecerea peste miezul noptii schimba data");
    CHECK_EQ_STR(formatLocalTime(), "01:30", "ora locala dupa miezul noptii");

    // Offset negativ, inapoi peste inceputul de an.
    gpsYear = 2026; gpsMonth = 1; gpsDay = 1; gpsHour = 2; gpsMinute = 0;
    timeOffset = -5;
    CHECK_EQ_STR(formatLocalDateFile(), "31_12_2025", "offset negativ trece inapoi in anul precedent");

    // Format AM/PM.
    gpsYear = 2026; gpsMonth = 8; gpsDay = 28; gpsHour = 13; gpsMinute = 5;
    timeOffset = 0; useAmPmFormat = true;
    CHECK_EQ_STR(formatLocalTime(), "01:05PM", "format AM/PM dupa-amiaza");
    gpsHour = 0; gpsMinute = 5;
    CHECK_EQ_STR(formatLocalTime(), "12:05AM", "miezul noptii e 12 AM, nu 00 AM");
    useAmPmFormat = false;

    // Zones with minutes: India +5:30, Newfoundland -3:30, Nepal +5:45.
    useAmPmFormat = false;
    gpsYear = 2026; gpsMonth = 8; gpsDay = 28; gpsHour = 20; gpsMinute = 40;
    timeOffset = 5; timeOffsetMin = 30;
    CHECK_EQ_STR(formatLocalTime(), "02:10", "UTC+5:30 carries the minutes into the hour");
    CHECK_EQ_STR(formatLocalDateFile(), "29_08_2026", "UTC+5:30 past midnight is the next day");
    gpsHour = 1; gpsMinute = 10;
    timeOffset = -3; timeOffsetMin = -30;
    CHECK_EQ_STR(formatLocalTime(), "21:40", "UTC-3:30 borrows an hour");
    CHECK_EQ_STR(formatLocalDateFile(), "27_08_2026", "UTC-3:30 before midnight is the day before");
    gpsHour = 12; gpsMinute = 0;
    timeOffset = 5; timeOffsetMin = 45;
    CHECK_EQ_STR(formatLocalTime(), "17:45", "UTC+5:45");
    timeOffsetMin = 0;

    CHECK(epochFromUtc(1970, 1, 1, 0, 0, 0) == 0, "epoch of 1970-01-01");
    CHECK(epochFromUtc(2000, 3, 1, 0, 0, 0) == 951868800LL, "epoch across a leap day");
    CHECK(epochFromUtc(2026, 10, 2, 19, 23, 43) == 1790969023LL, "epoch of a 2026 date");

    // Fara ora valida de la GPS nu inventam nimic.
    gpsTimeValid = false; simActive = false;
    CHECK_EQ_STR(formatLocalTime(), "--:--", "fara fix, ceasul arata --:--");
    gpsTimeValid = true;

    timeOffset = 2;
}

// ---------------------------------------------------------------------------
// 2. Distanta geografica
// ---------------------------------------------------------------------------
static void testDistance() {
    GROUP("Calculul distantei");

    CHECK(calculateDistance(44.4268, 26.1025, 44.4268, 26.1025) == 0.0,
          "distanta de la un punct la el insusi e zero");

    // Bucuresti - Cluj, aproximativ 325 km in linie dreapta.
    double d = calculateDistance(44.4268, 26.1025, 46.7712, 23.6236);
    CHECK(d > 315.0 && d < 335.0, "Bucuresti-Cluj este in intervalul asteptat");

    // Simetrie.
    double a = calculateDistance(44.0, 26.0, 45.0, 27.0);
    double b = calculateDistance(45.0, 27.0, 44.0, 26.0);
    CHECK(std::fabs(a - b) < 1e-9, "distanta e simetrica");

    // Un grad de latitudine este ~111 km oriunde pe glob.
    double oneDeg = calculateDistance(0.0, 0.0, 1.0, 0.0);
    CHECK(oneDeg > 110.0 && oneDeg < 112.0, "un grad de latitudine ~111 km");

    // Peste antimeridian nu trebuie sa dea jumatate de planeta.
    double meridian = calculateDistance(0.0, 179.9, 0.0, -179.9);
    CHECK(meridian < 30.0, "traversarea antimeridianului nu explodeaza");

    // Directia spre un coechipier, pentru sageata de pe ceas.
    CHECK(std::fabs(calculateBearing(45.0, 25.0, 46.0, 25.0) - 0.0) < 0.01, "spre nord: 0 grade");
    CHECK(std::fabs(calculateBearing(45.0, 25.0, 44.0, 25.0) - 180.0) < 0.01, "spre sud: 180 de grade");
    CHECK(std::fabs(calculateBearing(0.0, 25.0, 0.0, 26.0) - 90.0) < 0.01, "spre est, pe ecuator: 90 de grade");
    CHECK(std::fabs(calculateBearing(0.0, 26.0, 0.0, 25.0) - 270.0) < 0.01, "spre vest, pe ecuator: 270 de grade");
    double ne = calculateBearing(45.0, 25.0, 45.01, 25.01);
    CHECK(ne > 30.0 && ne < 60.0, "spre nord-est, aproape: intre 30 si 60 de grade");
    double over = calculateBearing(0.0, 179.9, 0.0, -179.9);
    CHECK(std::fabs(over - 90.0) < 0.01, "peste antimeridian, spre est ramane est");
    double same = calculateBearing(45.0, 25.0, 45.0, 25.0);
    CHECK(same >= 0.0 && same < 360.0, "acelasi punct: un unghi valid, nu NaN");
}

// ---------------------------------------------------------------------------
// Mesajele pentru ceas: liniile din istoric, ca "tip|ora|text"
// ---------------------------------------------------------------------------
static void testWatchHistory() {
    GROUP("Istoricul trimis ceasului");

    CHECK_EQ_STR(watchHistoryLine("[12:05] LEO: ok"), "in|12:05|LEO: ok", "un mesaj primit");
    CHECK_EQ_STR(watchHistoryLine(">> [12:06] ANA: on my way"), "out|12:06|ANA: on my way", "un mesaj trimis");
    CHECK_EQ_STR(watchHistoryLine("!! [12:07] NOT SENT: hello"), "err|12:07|NOT SENT: hello", "un mesaj netrimis");
    CHECK_EQ_STR(watchHistoryLine("[12:08] SOS LEO SOS! LAT:1.00000 LON:2.00000"),
                 "sos|12:08|LEO SOS! LAT:1.00000 LON:2.00000", "un SOS primit");
    CHECK_EQ_STR(watchHistoryLine(">> [12:09] ANA SOS! LAT:1 LON:2 (x40)"),
                 "out|12:09|ANA SOS! LAT:1 LON:2 (x40)", "un SOS trimis ramane trimis");
    CHECK_EQ_STR(watchHistoryLine("[--:--] LEO: a|b"), "in|--:--|LEO: a|b", "fara ora, cu bara in text");
    CHECK_EQ_STR(watchHistoryLine("plain text"), "in||plain text", "o linie fara ora nu se pierde");
}

// ---------------------------------------------------------------------------
// 3. Criptografie: round-trip, autenticitate, chei diferite
// ---------------------------------------------------------------------------
static void testCrypto() {
    GROUP("Criptografie AES-256-GCM");

    myTeam = "ALPHA";
    invalidateTeamKey();

    String plain = "mario: ne vedem la creasta|45.12345,25.54321";
    String ct = cryptMsg(plain);
    CHECK(ct.length() > 0, "criptarea produce ceva");
    CHECK_EQ_STR(decryptMsg(ct), std::string(plain.c_str()), "round-trip complet");

    // Acelasi text, criptat de doua ori, da rezultate diferite: nonce aleator.
    String ct2 = cryptMsg(plain);
    CHECK(!(ct == ct2), "acelasi mesaj criptat de doua ori difera (nonce aleator)");
    CHECK_EQ_STR(decryptMsg(ct2), std::string(plain.c_str()), "si a doua varianta se decripteaza");

    // Un bit modificat trebuie sa fie respins. Asta e diferenta fata de CBC,
    // unde mesajul modificat era livrat ca text alterat.
    String tampered = ct;
    unsigned mid = tampered.length() / 2;
    char c = tampered.s[mid];
    tampered.s[mid] = (c == '0') ? '1' : '0';
    CHECK_EQ_STR(decryptMsg(tampered), "", "un singur caracter modificat -> mesaj respins");

    // Tag-ul taiat.
    CHECK_EQ_STR(decryptMsg(ct.substring(0, ct.length() - 4)), "", "tag trunchiat -> respins");

    // Alta echipa, alta cheie.
    myTeam = "BRAVO"; invalidateTeamKey();
    CHECK_EQ_STR(decryptMsg(ct), "", "alta echipa nu poate citi mesajul");
    myTeam = "ALPHA"; invalidateTeamKey();
    CHECK_EQ_STR(decryptMsg(ct), std::string(plain.c_str()), "revenind la echipa corecta, merge din nou");

    // Intrari malformate nu trebuie sa dea crash.
    CHECK_EQ_STR(decryptMsg(""), "", "sir gol");
    CHECK_EQ_STR(decryptMsg("zzzz"), "", "caractere non-hex");
    CHECK_EQ_STR(decryptMsg("abc"), "", "lungime impara");
    CHECK_EQ_STR(decryptMsg(String(std::string(200, 'f'))), "", "hex valid dar continut aleator");

    // Mesaj lung, la limita a ce incape intr-un pachet LoRa.
    String longMsg = "user1234567890ab: " + String(std::string(30, 'X')) + "|45.12345,25.54321";
    String lct = cryptMsg(longMsg);
    CHECK_EQ_STR(decryptMsg(lct), std::string(longMsg.c_str()), "mesaj de lungime maxima");
    CHECK(lct.length() + 2 < 250, "pachetul incape in limita LoRa de 255 octeti");
}

// ---------------------------------------------------------------------------
// 4. Derivarea cheii
// ---------------------------------------------------------------------------
static void testKeyDerivation() {
    GROUP("Derivarea cheii (PBKDF2)");

    byte k1[32], k2[32], k3[32];

    myTeam = "ALPHA"; invalidateTeamKey(); getAESKey(k1);
    myTeam = "ALPHA"; invalidateTeamKey(); getAESKey(k2);
    CHECK(memcmp(k1, k2, 32) == 0, "aceeasi echipa da aceeasi cheie");

    myTeam = "ALPHB"; invalidateTeamKey(); getAESKey(k3);
    CHECK(memcmp(k1, k3, 32) != 0, "un singur caracter diferit schimba cheia complet");

    // Cheia nu trebuie sa fie nici pe departe simplul SHA-256 al numelui,
    // ceea ce era problema originala.
    bool allZero = true;
    for (int i = 0; i < 32; i++) if (k1[i] != 0) allZero = false;
    CHECK(!allZero, "cheia nu e zero");

    // Numele gol cade pe valoarea implicita, nu pe o cheie nula.
    myTeam = ""; invalidateTeamKey();
    byte k4[32]; getAESKey(k4);
    myTeam = "ALPHA"; invalidateTeamKey();
    byte k5[32]; getAESKey(k5);
    CHECK(memcmp(k4, k5, 32) == 0, "echipa goala inseamna ALPHA");
}

// ---------------------------------------------------------------------------
// 5. Formatul pachetului
// ---------------------------------------------------------------------------
static void testPacketFormat() {
    GROUP("Formatul pachetului");

    myTeam = "ALPHA"; invalidateTeamKey();
    txCounter = 0;
    teammateCount = 0;

    String payload = "mario: test|45.12345,25.54321";

    // --- pachet public ---
    String pub = buildPacket(MSG_TEXT, payload, false, 3);
    CHECK((uint8_t)pub[0] == PKT_V3_PUBLIC, "pachetul public are marcajul corect");
    CHECK((uint8_t)pub[1] == MSG_TEXT, "tipul de mesaj e in antet");
    CHECK((uint8_t)pub[2] == 3, "numarul de salturi e in antet");

    GlyphMessage m = parsePacket(pub);
    CHECK(m.meshCapable, "pachetul v3 poate fi retransmis");
    CHECK(m.hopsLeft == 3, "salturile ramase sunt citite");
    CHECK(m.valid, "pachetul public se decodeaza");
    CHECK(!m.authentic, "pachetul public NU e autentic");
    CHECK_EQ_STR(m.sender, "mario", "expeditorul e extras");
    CHECK_EQ_STR(m.body, "mario: test", "corpul e curatat de coordonate");
    CHECK(m.hasCoords, "coordonatele sunt gasite");
    CHECK(std::fabs(m.lat - 45.12345) < 1e-5, "latitudinea e corecta");
    CHECK(std::fabs(m.lon - 25.54321) < 1e-5, "longitudinea e corecta");

    // --- pachet securizat ---
    String sec = buildPacket(MSG_TEXT, payload, true, 3);
    CHECK((uint8_t)sec[0] == PKT_V3_SECURE, "pachetul securizat are marcajul corect");

    GlyphMessage sm = parsePacket(sec);
    CHECK(sm.valid, "pachetul securizat se decodeaza");
    CHECK(sm.authentic, "pachetul securizat e autentic");
    CHECK(sm.counter == 1, "contorul incepe de la 1");
    CHECK_EQ_STR(sm.sender, "mario", "expeditorul supravietuieste criptarii");
    CHECK_EQ_STR(sm.body, "mario: test", "corpul supravietuieste criptarii");
    CHECK(std::fabs(sm.lat - 45.12345) < 1e-5, "coordonatele supravietuiesc criptarii");

    // Contorul creste la fiecare mesaj.
    GlyphMessage sm2 = parsePacket(buildPacket(MSG_TEXT, payload, true, 3));
    CHECK(sm2.counter == 2, "contorul creste");

    // --- SOS ---
    GlyphMessage sos = parsePacket(buildPacket(MSG_SOS, payload, true, 4));
    CHECK(sos.type == MSG_SOS, "tipul SOS e pastrat");
    CHECK(sos.hopsLeft == 4, "SOS pleaca cu un salt in plus");

    // --- retransmiterea (mesh) ---
    // Salturile stau IN AFARA partii criptate: un releu le scade fara sa
    // strice semnatura, iar mesajul ramane al expeditorului original.
    String relayed = sec;
    CHECK(decrementHops(relayed), "un pachet cu salturi ramase se retransmite");
    CHECK((uint8_t)relayed[2] == 2, "releul scade un salt");
    GlyphMessage rm = parsePacket(relayed);
    CHECK(rm.authentic, "pachetul retransmis ramane autentic");
    CHECK(rm.counter == sm.counter, "contorul original e pastrat");
    CHECK_EQ_STR(rm.sender, "mario", "expeditorul original e pastrat");

    // --- REPEATER: un pachet e recunoscut dupa amprenta, fara sa fie citit ---
    // Amprenta ignora octetul de salturi: acelasi mesaj auzit direct si apoi
    // retransmis e acelasi pachet; doua mesaje diferite nu sunt.
    CHECK(packetRelayHash(sec) == packetRelayHash(relayed), "retransmis, acelasi pachet pentru repetor");
    String other = buildPacket(MSG_TEXT, payload, true, 3);
    CHECK(packetRelayHash(other) != packetRelayHash(sec), "acelasi text trimis de doua ori are amprente diferite");
    String flipped = sec;
    flipped.setCharAt(flipped.length() - 1, (char)(flipped[flipped.length() - 1] ^ 0x01));
    CHECK(packetRelayHash(flipped) != packetRelayHash(sec), "un octet schimbat schimba amprenta");

    String last = buildPacket(MSG_TEXT, payload, false, 0);
    CHECK(!decrementHops(last), "fara salturi ramase nu se mai retransmite");
    String v2 = String((char)PKT_V2_PUBLIC) + String((char)MSG_TEXT) + payload;
    CHECK(!decrementHops(v2), "formatul v2 nu are camp de salturi");
    GlyphMessage v2m = parsePacket(v2);
    CHECK(v2m.valid && !v2m.meshCapable, "pachetele v2 de la aparate vechi raman lizibile");
    CHECK(buildPacket(MSG_TEXT, "", false, 3).length() == 0, "mesaj gol, pachet gol");

    // --- un pachet stricat nu produce mesaj valid ---
    String broken = sec;
    broken.s[10] = (broken.s[10] == 'a') ? 'b' : 'a';
    GlyphMessage bm = parsePacket(broken);
    CHECK(!bm.valid || !bm.authentic, "pachetul modificat nu trece ca autentic");

    // --- pachete degenerate ---
    CHECK(!parsePacket("").valid, "pachet gol");
    CHECK(!parsePacket("x").valid, "pachet de un octet");

    // --- text simplu de la un aparat vechi, fara marcaj ---
    GlyphMessage legacy = parsePacket("ana: salut|44.0,26.0");
    CHECK(legacy.valid, "textul simplu vechi e inteles");
    CHECK(!legacy.authentic, "textul simplu nu e autentic");
    CHECK_EQ_STR(legacy.sender, "ana", "expeditorul din formatul vechi");
}

// ---------------------------------------------------------------------------
// 6. Extragerea coordonatelor
// ---------------------------------------------------------------------------
static void testCoordParsing() {
    GROUP("Extragerea coordonatelor");

    double lat = 0, lon = 0;

    String a = "mario: text|45.5,25.5";
    CHECK(extractCoords(a, lat, lon), "format normal");
    CHECK_EQ_STR(a, "mario: text", "coordonatele sunt scoase din corp");

    String b = "fara coordonate";
    CHECK(!extractCoords(b, lat, lon), "mesaj fara coordonate");
    CHECK_EQ_STR(b, "fara coordonate", "corpul ramane neatins");

    // Valorile in afara intervalului valid inseamna pachet corupt.
    String c = "x: y|999.0,25.0";
    CHECK(!extractCoords(c, lat, lon), "latitudine imposibila e respinsa");
    String d = "x: y|45.0,999.0";
    CHECK(!extractCoords(d, lat, lon), "longitudine imposibila e respinsa");

    // Coordonate negative, cazul emisferei sudice si vestice.
    String e = "x: y|-33.86,-151.20";
    CHECK(extractCoords(e, lat, lon), "coordonate negative");
    CHECK(lat < 0 && lon < 0, "semnele sunt pastrate");

    // Un mesaj care contine el insusi caracterul '|' - se ia ultimul.
    String f = "x: a|b|45.0,25.0";
    CHECK(extractCoords(f, lat, lon), "se foloseste ultimul separator");
    CHECK_EQ_STR(f, "x: a|b", "textul cu | ramane intreg");

    String g = "x: y|abc";
    CHECK(!extractCoords(g, lat, lon), "coordonate malformate");

    // Expeditor
    CHECK_EQ_STR(extractSender("mario: salut"), "mario", "expeditor simplu");
    CHECK_EQ_STR(extractSender("fara doua puncte"), "", "fara expeditor");
    CHECK_EQ_STR(extractSender(": gol"), "", "expeditor gol");
}

// ---------------------------------------------------------------------------
// 7. Contorul si anti-reluarea
// ---------------------------------------------------------------------------
static void testReplayProtection() {
    GROUP("Protectia la reluare");

    uint32_t c; String rest;

    CHECK(splitCounterPrefix("0000000A~mesaj", c, rest), "prefixul de contor e recunoscut");
    CHECK(c == 10, "contorul e citit corect");
    CHECK_EQ_STR(rest, "mesaj", "restul mesajului e separat");

    CHECK(!splitCounterPrefix("mesaj fara contor", c, rest), "mesaj fara prefix");
    CHECK_EQ_STR(rest, "mesaj fara contor", "mesajul ramane intreg daca nu are prefix");

    CHECK(!splitCounterPrefix("ZZZZZZZZ~x", c, rest), "prefix non-hex respins");

    // Tabelul de coechipieri
    teammateCount = 1;
    teammates[0].name = "ana";
    teammates[0].lastCounter = 100;

    CHECK(!isReplay("ana", 101, true), "contor mai mare este acceptat");
    CHECK(isReplay("ana", 100, true),  "acelasi contor este reluare");
    CHECK(isReplay("ana", 50, true),   "contor mai mic este reluare");
    CHECK(!isReplay("ana", 101, false),"mesajele neautentificate nu sunt verificate");
    CHECK(!isReplay("necunoscut", 5, true), "expeditor nou nu poate fi verificat");
    CHECK(!isReplay("ana", 0, true),   "contor zero inseamna firmware vechi");

    // Aparatul expeditorului a fost reprogramat: contorul o ia de la capat.
    teammates[0].lastCounter = 4000000000u;
    CHECK(!isReplay("ana", 5, true), "repornirea expeditorului nu e tratata ca atac");

    teammateCount = 0;
}

// ---------------------------------------------------------------------------
// 8. Parserul KML
// ---------------------------------------------------------------------------
struct FakeStream {
    std::string data;
    size_t pos = 0;
    explicit FakeStream(const std::string& d) : data(d) {}
    bool available() const { return pos < data.size(); }
    int  read() { return pos < data.size() ? (unsigned char)data[pos++] : -1; }
};

static void testKmlParser() {
    GROUP("Parserul KML");

    struct P { float lat, lon; bool seg; };

    {
        FakeStream f(
            "<?xml version=\"1.0\"?><kml><Document><Placemark><LineString>"
            "<coordinates>\n"
            "25.1,45.1,300\n25.2,45.2,310\n25.3,45.3,320\n"
            "</coordinates></LineString></Placemark></Document></kml>");
        std::vector<P> pts;
        parseKmlStream(f, [&](float lat, float lon, bool seg) { pts.push_back({lat, lon, seg}); });

        CHECK(pts.size() == 3, "trei puncte citite");
        if (pts.size() == 3) {
            CHECK(std::fabs(pts[0].lat - 45.1f) < 1e-4, "latitudinea primului punct");
            CHECK(std::fabs(pts[0].lon - 25.1f) < 1e-4, "longitudinea primului punct (KML e lon,lat)");
            CHECK(pts[0].seg, "primul punct incepe un segment");
            CHECK(!pts[1].seg, "al doilea punct continua segmentul");
        }
    }

    {
        // Doua trasee separate: al doilea trebuie sa inceapa un segment nou,
        // altfel apar unite printr-o linie dreapta peste toata harta.
        FakeStream f(
            "<coordinates>25.1,45.1 25.2,45.2</coordinates>"
            "<coordinates>26.1,46.1 26.2,46.2</coordinates>");
        std::vector<P> pts;
        parseKmlStream(f, [&](float lat, float lon, bool seg) { pts.push_back({lat, lon, seg}); });

        CHECK(pts.size() == 4, "patru puncte din doua segmente");
        if (pts.size() == 4) {
            CHECK(pts[0].seg && !pts[1].seg, "primul segment");
            CHECK(pts[2].seg && !pts[3].seg, "al doilea segment porneste separat");
        }
    }

    {
        // Text in afara blocului <coordinates> nu trebuie interpretat.
        FakeStream f("<name>99.9,99.9</name><coordinates>25.1,45.1</coordinates>");
        std::vector<P> pts;
        parseKmlStream(f, [&](float lat, float lon, bool seg) { pts.push_back({lat, lon, seg}); });
        CHECK(pts.size() == 1, "doar coordonatele din blocul corect sunt luate");
    }

    {
        FakeStream f("");
        int n = 0;
        parseKmlStream(f, [&](float, float, bool) { n++; });
        CHECK(n == 0, "fisier gol");
    }

    {
        // Fisier trunchiat la mijloc - nu trebuie sa duca la bucla infinita.
        FakeStream f("<coordinates>25.1,45.1 25.2,4");
        int n = 0;
        parseKmlStream(f, [&](float, float, bool) { n++; });
        CHECK(n >= 1, "fisier trunchiat: se citeste ce se poate");
    }

    {
        // Coordonate cu zero: sarite intentionat (0,0 e in ocean, langa Africa,
        // si aproape intotdeauna inseamna date lipsa).
        FakeStream f("<coordinates>0,0 25.1,45.1</coordinates>");
        int n = 0;
        parseKmlStream(f, [&](float, float, bool) { n++; });
        CHECK(n == 1, "punctul 0,0 e ignorat");
    }
}

// ---------------------------------------------------------------------------
// Activarea: semnatura serverului (worker/index.js, WebCrypto ECDSA P-256,
// r||s) trebuie sa treaca de verificarea mbedtls de pe aparat. Cheia de aici e
// una de unica folosinta, facuta la fel ca a serverului; nu e cea reala.
static void testLicense() {
    std::cout << "\n[Activare]\n";
    const char *pubHex = "04259232bf912a2770830f161f6e1fcf167765a0de01fe7e995bb1ce0940768386"
                         "aefaf94a387503d983eba05fc1cf945a71463e2a0233f5969a131d21c38b2d98";
    const char *sigB64 = "9WfEZA17kLGSn8U2uCY6QtJbFX0D+7dS12bqFLxhPdWgEMzoAq3XwSzdi06+YoaQ8FP+4tMjMeujU8L9WyS2zw==";

    uint8_t pub[65];
    for (int i = 0; i < 65; i++) {
        unsigned v = 0;
        sscanf(pubHex + i * 2, "%2x", &v);
        pub[i] = (uint8_t)v;
    }
    uint8_t sig[64];
    size_t len = 0;
    int rc = mbedtls_base64_decode(sig, sizeof(sig), &len,
                                   (const unsigned char *)sigB64, strlen(sigB64));
    CHECK(rc == 0 && len == 64, "semnatura are 64 de octeti (r||s)");

    CHECK(glyphLicenseVerify("A1B2C3D4E5F6", sig, 64, pub), "activarea pentru cipul ei e acceptata");
    CHECK(!glyphLicenseVerify("FFEEDDCCBBAA", sig, 64, pub), "aceeasi activare pe alt cip e respinsa");
    CHECK(!glyphLicenseVerify("a1b2c3d4e5f6", sig, 64, pub), "ID-ul cipului se scrie cu majuscule");
    CHECK(!glyphLicenseVerify("A1B2C3D4E5", sig, 64, pub), "ID-ul cipului are 12 cifre hex");
    CHECK(!glyphLicenseVerify("A1B2C3D4E5F6", sig, 63, pub), "semnatura scurta e respinsa");

    uint8_t bad[64];
    memcpy(bad, sig, 64);
    bad[10] ^= 0x01;
    CHECK(!glyphLicenseVerify("A1B2C3D4E5F6", bad, 64, pub), "un bit schimbat in semnatura o strica");

    uint8_t otherPub[65];
    memcpy(otherPub, pub, 65);
    otherPub[64] ^= 0x01;
    CHECK(!glyphLicenseVerify("A1B2C3D4E5F6", sig, 64, otherPub), "alta cheie publica nu o accepta");

    CHECK(glyphChipIdValid("0123456789AB"), "un ID valid");
    CHECK(!glyphChipIdValid("0123456789AG"), "litere in afara hex sunt respinse");
}

// ---------------------------------------------------------------------------
// Harta: fisierul cu relief (curbe de nivel) si liniile punctate/intrerupte.
//
// Fisierul il face aplicatia; aici construim unul la fel, octet cu octet, si
// verificam ca aparatul il citeste si ca refuza unul stricat in loc sa
// citeasca dincolo de buffer.
// ---------------------------------------------------------------------------
static void putU16(std::vector<uint8_t> &b, uint16_t v) { b.push_back(v & 0xFF); b.push_back(v >> 8); }
static void putF32(std::vector<uint8_t> &b, float f) {
    uint32_t u; memcpy(&u, &f, 4);
    for (int i = 0; i < 4; i++) b.push_back((u >> (8 * i)) & 0xFF);
}

static std::vector<uint8_t> makeGlc() {
    std::vector<uint8_t> b = { 'G', 'L', 'C', '1' };
    putF32(b, 46.50f); putF32(b, 12.20f); putF32(b, 46.70f); putF32(b, 12.40f);
    putU16(b, 2);
    // linia 1: curba index la 2100 m, 3 puncte
    b.push_back(GLC_INDEX); putU16(b, (uint16_t)2100); putU16(b, 3);
    putU16(b, 0);     putU16(b, 0);
    putU16(b, 32768); putU16(b, 65535);
    putU16(b, 65535); putU16(b, 32768);
    // linia 2: curba simpla la 2050 m, 2 puncte
    b.push_back(0); putU16(b, (uint16_t)2050); putU16(b, 2);
    putU16(b, 100); putU16(b, 200);
    putU16(b, 300); putU16(b, 400);
    return b;
}

static void testMapCore() {
    GROUP("Harta: relief si linii");

    std::vector<uint8_t> b = makeGlc();
    GlcBox box; int lines = 0, points = 0;
    CHECK(glcValidate(b.data(), b.size(), box, lines, points), "un fisier corect e acceptat");
    CHECK(lines == 2 && points == 5, "doua linii, cinci puncte");
    CHECK(std::fabs(box.south - 46.50f) < 1e-6 && std::fabs(box.east - 12.40f) < 1e-6, "cutia citita corect");

    int seen = 0, idx = 0, firstElev = 0;
    double lat = 0, lon = 0, lat2 = 0, lon2 = 0;
    glcForEachLine(b.data(), b.size(), [&](uint8_t flags, int16_t elev, const uint8_t *pts, int n) {
        if (seen == 0) {
            firstElev = elev;
            if (flags & GLC_INDEX) idx++;
            glcPointLatLon(box, pts, 0, lat, lon);
            glcPointLatLon(box, pts, 1, lat2, lon2);
        }
        seen++;
    });
    CHECK(seen == 2, "ambele linii parcurse");
    CHECK(idx == 1 && firstElev == 2100, "prima linie e curba index la 2100 m");
    CHECK(std::fabs(lat - 46.50) < 1e-6 && std::fabs(lon - 12.20) < 1e-6, "punctul (0,0) e coltul sud-vest");
    CHECK(std::fabs(lat2 - 46.70) < 1e-5 && std::fabs(lon2 - 12.30) < 1e-4, "punctul de sus din mijloc");

    // Fisiere stricate: refuzate, nimic citit dincolo de capat.
    std::vector<uint8_t> bad = b; bad[3] = '2';
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "alta versiune e refuzata");
    bad = b; bad.pop_back();
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "un fisier taiat e refuzat");
    bad = b; bad.push_back(0);
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "octeti in plus sunt refuzati");
    bad = b; bad[GLC_HEADER_BYTES + 3] = 0xFF;   // prima linie pretinde 255+ puncte
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "o linie mai lunga decat fisierul e refuzata");
    bad = b; { std::vector<uint8_t> nb = { 'G','L','C','1' }; putF32(nb, 46.7f); putF32(nb, 12.2f); putF32(nb, 46.5f); putF32(nb, 12.4f); putU16(nb, 0); bad = nb; }
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "o cutie intoarsa e refuzata");
    CHECK(!glcValidate(b.data(), 10, box, lines, points), "un antet incomplet e refuzat");

    // Linii punctate: 1 aprins, 2 stinse => un pixel din trei.
    int lit = 0;
    int phase = glyphPatternLine(0, 0, 30, 0, 1, 2, 0, [&](int, int) { lit++; });
    CHECK(lit == 10, "punctat 1/2 pe 30 de pixeli aprinde 10");
    // Faza continua pe segmentul urmator: ritmul nu se rupe la colt.
    int lit2 = 0;
    glyphPatternLine(30, 0, 30, 3, 1, 2, phase, [&](int, int) { lit2++; });
    CHECK(lit2 == 1, "faza trece de la un segment la altul");
    // Linie plina, diagonala: fiecare pas un pixel, fara ultimul.
    std::vector<std::pair<int,int>> px;
    glyphPatternLine(0, 0, 4, 4, 1, 0, 0, [&](int x, int y) { px.push_back({x, y}); });
    CHECK(px.size() == 4 && px[3].first == 3 && px[3].second == 3, "diagonala: 4 pixeli, ultimul lasat urmatorului segment");

    // Taierea la marginea ecranului.
    float x0 = -100, y0 = 50, x1 = 300, y1 = 50;
    CHECK(glyphClipSegment(x0, y0, x1, y1, 0, 0, 219, 121), "o linie peste ecran ramane");
    CHECK(std::fabs(x0) < 1e-3 && std::fabs(x1 - 219) < 1e-3 && std::fabs(y0 - 50) < 1e-3, "taiata exact la margini");
    x0 = -100; y0 = -10; x1 = 300; y1 = -5;
    CHECK(!glyphClipSegment(x0, y0, x1, y1, 0, 0, 219, 121), "o linie deasupra ecranului dispare");
    x0 = 10; y0 = 10; x1 = 20; y1 = 20;
    CHECK(glyphClipSegment(x0, y0, x1, y1, 0, 0, 219, 121) && std::fabs(x0 - 10) < 1e-4 && std::fabs(y1 - 20) < 1e-4, "o linie inauntru ramane neatinsa");
}

// ---------------------------------------------------------------------------
// Raportul prin satelit (glyph_sat_core.h)
//
// Valorile asteptate sunt calculate separat, cu crypto din Node (aceleasi ca in
// sos-worker/test/sat.test.mjs): daca aparatul si serverul ar intelege altfel
// cei 16 octeti, unul dintre teste pica.
// ---------------------------------------------------------------------------
static std::string toHex(const uint8_t* b, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) { s += d[b[i] >> 4]; s += d[b[i] & 15]; }
    return s;
}

static void testSatReport() {
    GROUP("Raportul prin satelit");

    byte team[32];
    myTeam = "ALPHA"; invalidateTeamKey(); getAESKey(team);
    uint8_t key[16];
    CHECK(satDeriveKey(team, key), "cheia de satelit se poate face");
    CHECK(toHex(key, 16) == "b9fd66a3c3f8e7e9cee6890cd0dec318", "cheia de satelit e cea pe care o calculeaza si serverul");

    SatReport r = satMakeReport(SAT_SOS, 45.123456, -73.654321, true, 87, 7);
    uint8_t plain[12];
    memcpy(plain, &r, 12);
    CHECK(toHex(plain, 12) == "8087b002cf1f9cfb070001d7", "12 octeti, little-endian, in ordinea stiuta de server");

    uint8_t sealed[16];
    CHECK(satSeal(r, key, sealed), "raportul se cripteaza");
    CHECK(toHex(sealed, 16) == "a53958aa36da41d1b248470d064e4439", "blocul criptat e exact cel asteptat de server");

    SatReport back;
    CHECK(satOpen(sealed, key, back), "se deschide cu aceeasi cheie");
    CHECK(back.lat_e6 == 45123456 && back.lon_e6 == -73654321, "pozitia ramane exacta la a sasea zecimala");
    CHECK(back.counter == 7 && back.type == SAT_SOS && back.battery == (SAT_FIX_BIT | 87), "contorul, tipul si bateria raman");

    uint8_t bent[16];
    for (int bit = 0; bit < 128; bit += 13) {
        memcpy(bent, sealed, 16);
        bent[bit / 8] ^= (uint8_t)(1 << (bit % 8));
        CHECK(!satOpen(bent, key, back), "un singur bit schimbat strica raportul");
    }

    uint8_t other[16];
    memcpy(other, key, 16);
    other[0] ^= 1;
    CHECK(!satOpen(sealed, other, back), "alta cheie nu-l deschide");

    SatReport low = satMakeReport(SAT_OK, -90.0, 180.0, false, 140, 65535);
    CHECK(low.lat_e6 == -90000000 && low.lon_e6 == 180000000, "capetele lumii incap");
    CHECK(low.battery == 100, "bateria se opreste la 100 si fara GPS bitul 7 e 0");
}

// ---------------------------------------------------------------------------
int main() {
    std::cout << "GLYPH - teste native\n";

    testLocalTime();
    testDistance();
    testWatchHistory();
    testKeyDerivation();
    testCrypto();
    testPacketFormat();
    testCoordParsing();
    testReplayProtection();
    testKmlParser();
    testLicense();
    testMapCore();
    testSatReport();

    std::cout << "\n----------------------------------------\n";
    if (g_failures == 0) {
        std::cout << "TOATE TESTELE AU TRECUT  (" << g_checks << " verificari)\n";
        return 0;
    }
    std::cout << g_failures << " ESECURI din " << g_checks << " verificari\n";
    return 1;
}
