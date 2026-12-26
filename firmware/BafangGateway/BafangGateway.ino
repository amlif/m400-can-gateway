/*
 * Bafang M400 CAN-Gateway  –  ESP32-C6 (zwei TWAI-Controller)   Firmware 3.1
 * ---------------------------------------------------------------------------
 * Motor (CR X10B) <-> TWAI0 | ESP32-C6 | TWAI1 <-> Display (DP C221.CAN)
 *
 *  - Reicht alle CAN-Frames in beide Richtungen durch (250 kbit/s).
 *  - Das Display zeigt immer die ECHTE Geschwindigkeit: Tempo (0x32/0x01),
 *    Tagesstrecke und Reichweite (0x32/0x00) werden vom im Motor eingetragenen
 *    Umfang auf den echten Umfang des Rades umgerechnet.
 *  - Zwei Modi: "Original" schreibt die gespeicherten Originalwerte des Motors
 *    (Grenze, Zollgröße, Umfang) zurück. "Schnell" schreibt für die
 *    Wunschgeschwindigkeit einen kleineren Umfang mit dazu passender Zollgröße
 *    (Bafang-Tabelle), die Grenze bleibt original. Eine höhere Grenze direkt
 *    zu schreiben lässt die Motor-Firmware nicht zu (Test mit OpenBafangTool).
 *    Geschrieben wird nur im Stand, erst wenn die Wahl 3 s stabil ist, immer
 *    der ganze 6-Byte-Satz 0x32/0x03, danach Gegenprobe durch Lesen.
 *  - Vor der Einrichtung (Originalwerte übernommen) schreibt das Gateway NICHTS.
 *  - Weboberfläche: eigenes WLAN "Bafang-GW-xxxx" (http://192.168.4.1) und
 *    optional zusätzlich das Heim-WLAN (Adresse vom Router, Name "bafang-gateway").
 *    Gerätepasswort schützt WLAN und Weboberfläche.
 *  - Firmware-Update: von GitHub (neuestes Release, HTTPS + SHA-256) oder als
 *    Datei. Nur im Stand. Neue Firmware muss sich nach dem Start bewähren,
 *    sonst springt der Bootloader auf die alte zurück.
 *  - 3.1: Fahrtenbuch im eigenen Flash-Bereich (rides.h), MQTT mit automatischer
 *    Anmeldung in Home Assistant (ha_mqtt.h), WLAN-Zeit 0 = dauerhaft an,
 *    optional GPS-Empfänger, Nachlauf-Ausgang und Hitzeschutz.
 *
 * Protokollquelle: OpenBafangTool (andrey-pr), Zweig master:
 *   src/constants/BafangCanConstants.ts (WheelDiameterTable),
 *   src/parser/bafang/can/parser/Controller.ts (parameter3).
 *   0x32/0x03: Byte 0-1 Grenze*100 LE, Byte 2-3 Zollcode, Byte 4-5 Umfang mm LE.
 *
 * Arduino: Board "ESP32C6 Dev Module", Core >= 3.1 (gebaut mit 4.0.0),
 *   USB CDC On Boot: Enabled.
 *   4 MB Flash: partitions/4mb.csv (2 x 1,69 MB App, 512 KB Fahrtenbuch, 1 Messpunkt/s, ~12 h).
 *   16 MB Flash: partitions/16mb.csv (2 x 4 MB App, rund 8 MB Fahrtenbuch, 1 Messpunkt/s).
 *   Einmal per USB das Komplettabbild, danach Updates per WLAN. Ältere Geräte mit der Standard-
 *   Aufteilung "Minimal SPIFFS" nutzen weiter deren 128 KB "spiffs" (sparsame Messpunkte).
 *   Die Weboberfläche entsteht mit tools/make_webui.py aus webui/ (gepackt).
 * Seriell (115200): s Status, d Mitschnitt, r Motor lesen, w WLAN an, x Passwort loeschen
 */

#include <Arduino.h>
#include <atomic>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Update.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <SHA2Builder.h>
#include "esp_ota_ops.h"
#include "esp_idf_version.h"
#include "driver/twai.h"
#include "esp_task_wdt.h"
#include "esp_mac.h"
#include "webui.h"
#include "mqtt_client.h"
#include "esp_sntp.h"
#include "esp_core_dump.h"
#include "esp_system.h"

// Vorwärtsdeklarationen: die Arduino-IDE setzt Prototypen an den Dateianfang.
struct ParamReply;
struct Settings;
struct SpeedRec;

#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 2, 0)
#error "Benötigt Arduino-ESP32 Core 3.1 oder neuer (ESP-IDF >= 5.2, TWAI-V2-API)."
#endif
#if !CONFIG_IDF_TARGET_ESP32C6
#error "Dieser Sketch ist für den ESP32-C6 geschrieben (zwei TWAI-Controller)."
#endif

#define FW_VERSION "3.1.2"
static const char *HOSTNAME   = "bafang-gateway";
// Name der Update-Datei im GitHub-Release. Je Board-Größe eine eigene Datei, damit ein Gerät
// nie die Firmware für die andere Speicheraufteilung lädt. Beim Bau für 16 MB:
//   --build-property "compiler.cpp.extra_flags=-DOTA_ASSET_NAME=\"bafang-gateway-16mb-update.bin\""
#ifndef OTA_ASSET_NAME
#define OTA_ASSET_NAME "bafang-gateway-4mb-update.bin"
#endif
static const char *OTA_ASSET  = OTA_ASSET_NAME;

// ============================ Hardware ============================
constexpr gpio_num_t PIN_MOTOR_TX   = GPIO_NUM_4;   // TWAI0 TX -> Transceiver 0 (Motor)
constexpr gpio_num_t PIN_MOTOR_RX   = GPIO_NUM_5;   // TWAI0 RX <- Transceiver 0
constexpr gpio_num_t PIN_DISPLAY_TX = GPIO_NUM_6;   // TWAI1 TX -> Transceiver 1 (Display)
constexpr gpio_num_t PIN_DISPLAY_RX = GPIO_NUM_7;   // TWAI1 RX <- Transceiver 1
constexpr uint8_t    PIN_MODE       = 2;            // optional: Schalter oder Taster gegen GND

constexpr uint32_t DEBOUNCE_MS        = 60;
constexpr uint32_t LONG_PRESS_MS      = 3000;
constexpr uint32_t SETTLE_MS          = 3000;
constexpr uint32_t WDT_TIMEOUT_MS     = 3000;
constexpr uint32_t REPLY_TIMEOUT_MS   = 1000;
constexpr uint8_t  MAX_WRITE_ATTEMPTS = 3;
constexpr uint32_t STANDSTILL_MAX_AGE = 500;
constexpr uint32_t APP_VALID_AFTER_MS = 10000;      // neue Firmware gilt nach 10 s Laufzeit als gut
constexpr uint8_t  TARGET_MAX_KMH     = 60;

// ============================ Bafang-Radtabelle ============================
// Aus OpenBafangTool WheelDiameterTable: Name, Code (Byte 2/3), erlaubter Umfang.
// autoPick = darf für den Schnell-Modus automatisch gewählt werden (nur Zoll; 18"
// hat denselben Code wie 17" und wird deshalb nie gewählt).
struct Wheel { const char *name; uint8_t c0, c1; uint16_t mn, mx; bool autoPick; };
static const Wheel WHEELS[] = {
  {"6\"",     0x60, 0x00,  400,  880, true},  {"7\"",    0x70, 0x00,  520,  880, true},
  {"8\"",     0x80, 0x00,  520,  880, true},  {"10\"",   0xa0, 0x00,  520,  880, true},
  {"12\"",    0xc0, 0x00,  910, 1300, true},  {"14\"",   0xe0, 0x00,  910, 1300, true},
  {"16\"",    0x00, 0x01, 1208, 1600, true},  {"17\"",   0x10, 0x01, 1208, 1600, true},
  {"18\"",    0x10, 0x01, 1208, 1600, false}, {"20\"",   0x40, 0x01, 1290, 1880, true},
  {"22\"",    0x60, 0x01, 1290, 1880, true},  {"23\"",   0x70, 0x01, 1290, 1880, true},
  {"24\"",    0x80, 0x01, 1290, 2200, true},  {"25\"",   0x90, 0x01, 1880, 2200, true},
  {"26\"",    0xa0, 0x01, 1880, 2510, true},  {"27\"",   0xb0, 0x01, 1880, 2510, true},
  {"27.5\"",  0xb5, 0x01, 1880, 2510, true},  {"28\"",   0xc0, 0x01, 1880, 2510, true},
  {"29\"",    0xd0, 0x01, 1880, 2510, true},  {"32\"",   0x00, 0x02, 2200, 2652, true},
  {"400 mm",  0x00, 0x19, 1208, 1600, false}, {"450 mm", 0x10, 0x2c, 1208, 1600, false},
  {"600 mm",  0x80, 0x25, 1600, 2200, false}, {"650 mm", 0xa0, 0x28, 1600, 2200, false},
  {"700 mm",  0xc0, 0x2b, 1880, 2510, false},
};
constexpr int WHEEL_N = sizeof(WHEELS) / sizeof(WHEELS[0]);
constexpr uint16_t CIRC_MIN = 400, CIRC_MAX = 2652;

static int wheelIndex(uint8_t c0, uint8_t c1) {
  for (int i = 0; i < WHEEL_N; i++) if (WHEELS[i].c0 == c0 && WHEELS[i].c1 == c1) return i;
  return -1;
}

// ============================ Einstellungen (NVS) ============================
struct Settings {
  // Originalwerte des Motors = legaler Modus = echtes Rad
  bool     rimOk        = false;
  uint16_t oLimit       = 2500;   // 0,01 km/h
  uint8_t  oDia0 = 0, oDia1 = 0;
  uint16_t oCirc        = 0;      // mm
  // Schnell-Modus
  uint8_t  targetKmh    = 0;      // 0 = nicht eingestellt
  uint8_t  method       = 0;      // nur 0 = Umfang (Grenze direkt lässt der Motor nicht zu)
  // Bedienung
  uint8_t  inputMode    = 0;      // 0 = nur Web, 1 = Schalter an GPIO 2, 2 = Taster an GPIO 2 (+ Web)
  bool     webOpen      = false;
  bool     bootLegal    = false;
  bool     scaleTrip    = true;
  uint8_t  ledBright    = 40;
  // WLAN und Update
  uint8_t  apAtBoot     = 1;
  uint8_t  apTimeoutMin = 10;     // 0 = WLAN dauerhaft an
  char     apPass[64]   = "";     // Gerätepasswort (WLAN + Weboberfläche), leer = Ersteinrichtung
  char     staSsid[33]  = "";
  char     staPass[64]  = "";
  char     repo[80]     = "";     // GitHub "besitzer/projekt"
  // Fahrtenbuch und Extras
  bool     logOn        = true;
  int8_t   gpsRx        = -1;     // GPS-Empfänger (NMEA 9600) an diesem Pin, -1 = keiner
  int8_t   holdPin      = -1;     // Nachlauf-Ausgang, -1 = keiner
  uint16_t holdSec      = 120;    // Nachlauf höchstens so lange
  uint8_t  heatC        = 0;      // Hitzeschutz ab Motortemperatur, 0 = aus
  // MQTT / Home Assistant
  bool     mqttOn       = false;
  char     mqttHost[64] = "";
  uint16_t mqttPort     = 1883;
  char     mqttUser[33] = "";
  char     mqttPass[65] = "";
  char     mqttBase[33] = "bafang";
  bool     haDisc       = true;
  char     bikeName[33] = "E-Bike";
  uint8_t  lang         = 0;      // Namen in Home Assistant: 0 deutsch, 1 englisch, 2 russisch
};
static Settings cfg;
static SemaphoreHandle_t cfgMtx;
static Preferences prefs;
static std::atomic<bool>     nvsOk{true};           // false = Einstellungsspeicher defekt
static std::atomic<bool>     heatLock{false};       // Hitzeschutz: Schnell bis zum Neustart gesperrt
static std::atomic<uint32_t> motorWritesTotal{0};   // Schreibvorgänge in den Motor, dauerhaft gezählt

static std::atomic<uint16_t> realCircA{0};       // 0 = echtes Rad unbekannt -> keine Umrechnung
static std::atomic<bool>     scaleTripA{true};

static Settings getCfg() { Settings s; xSemaphoreTake(cfgMtx, portMAX_DELAY); s = cfg; xSemaphoreGive(cfgMtx); return s; }
static bool hasPass(const Settings &s) { return strlen(s.apPass) >= 8; }
static void applyHot(const Settings &s) { realCircA = s.rimOk ? s.oCirc : 0; scaleTripA = s.scaleTrip; }

static void loadSettings() {
  Settings s;
  if (!prefs.begin("gw", false)) {                   // lesen+schreiben: legt den Bereich beim ersten Start an
    nvsOk = false;
    xSemaphoreTake(cfgMtx, portMAX_DELAY); cfg = s; xSemaphoreGive(cfgMtx);
    applyHot(s);
    return;
  }
  s.rimOk        = prefs.getBool("rimok", s.rimOk);
  s.oLimit       = prefs.getUShort("olim", s.oLimit);
  s.oDia0        = prefs.getUChar("odia0", s.oDia0);
  s.oDia1        = prefs.getUChar("odia1", s.oDia1);
  s.oCirc        = prefs.getUShort("ocirc", s.oCirc);
  s.targetKmh    = prefs.getUChar("target", s.targetKmh);
  s.method       = 0;            // alte Einstellung "Grenze direkt" wird ignoriert
  s.inputMode    = prefs.getUChar("input", s.inputMode);
  s.bootLegal    = prefs.getBool("bootlegal", s.bootLegal);
  s.webOpen      = prefs.getBool("webopen", s.webOpen);
  s.scaleTrip    = prefs.getBool("trip", s.scaleTrip);
  s.ledBright    = prefs.getUChar("led", s.ledBright);
  s.apAtBoot     = prefs.getUChar("apboot", s.apAtBoot);
  s.apTimeoutMin = prefs.getUChar("aptime", s.apTimeoutMin);
  prefs.getString("appass", s.apPass, sizeof(s.apPass));
  prefs.getString("stassid", s.staSsid, sizeof(s.staSsid));
  prefs.getString("stapass", s.staPass, sizeof(s.staPass));
  prefs.getString("repo", s.repo, sizeof(s.repo));
  s.logOn        = prefs.getBool("logon", s.logOn);
  s.gpsRx        = prefs.getChar("gpsrx", s.gpsRx);
  s.holdPin      = prefs.getChar("holdpin", s.holdPin);
  s.holdSec      = prefs.getUShort("holdsec", s.holdSec);
  s.heatC        = prefs.getUChar("heatc", s.heatC);
  s.mqttOn       = prefs.getBool("mqon", s.mqttOn);
  prefs.getString("mqhost", s.mqttHost, sizeof(s.mqttHost));
  s.mqttPort     = prefs.getUShort("mqport", s.mqttPort);
  prefs.getString("mquser", s.mqttUser, sizeof(s.mqttUser));
  prefs.getString("mqpass", s.mqttPass, sizeof(s.mqttPass));
  if (prefs.isKey("mqbase")) prefs.getString("mqbase", s.mqttBase, sizeof(s.mqttBase));
  s.haDisc       = prefs.getBool("hadisc", s.haDisc);
  if (prefs.isKey("bike")) prefs.getString("bike", s.bikeName, sizeof(s.bikeName));
  s.lang         = prefs.getUChar("lang", s.lang);
  motorWritesTotal = prefs.getUInt("mwrites", 0);
  prefs.end();
  if (s.rimOk && wheelIndex(s.oDia0, s.oDia1) < 0) s.rimOk = false;   // Schutz gegen kaputte Werte
  xSemaphoreTake(cfgMtx, portMAX_DELAY); cfg = s; xSemaphoreGive(cfgMtx);
  applyHot(s);
}

static void saveSettings(const Settings &s) {
  if (!prefs.begin("gw", false)) {
    nvsOk = false; logf("Einstellungsspeicher defekt: nur bis zum Neustart gueltig");
    xSemaphoreTake(cfgMtx, portMAX_DELAY); cfg = s; xSemaphoreGive(cfgMtx);
    applyHot(s);
    return;
  }
  prefs.putBool("rimok", s.rimOk);
  prefs.putUShort("olim", s.oLimit);
  prefs.putUChar("odia0", s.oDia0);
  prefs.putUChar("odia1", s.oDia1);
  prefs.putUShort("ocirc", s.oCirc);
  prefs.putUChar("target", s.targetKmh);
  prefs.putUChar("method", s.method);
  prefs.putUChar("input", s.inputMode);
  prefs.putBool("bootlegal", s.bootLegal);
  prefs.putBool("webopen", s.webOpen);
  prefs.putBool("trip", s.scaleTrip);
  prefs.putUChar("led", s.ledBright);
  prefs.putUChar("apboot", s.apAtBoot);
  prefs.putUChar("aptime", s.apTimeoutMin);
  prefs.putString("appass", s.apPass);
  prefs.putString("stassid", s.staSsid);
  prefs.putString("stapass", s.staPass);
  prefs.putString("repo", s.repo);
  prefs.putBool("logon", s.logOn);
  prefs.putChar("gpsrx", s.gpsRx);
  prefs.putChar("holdpin", s.holdPin);
  prefs.putUShort("holdsec", s.holdSec);
  prefs.putUChar("heatc", s.heatC);
  prefs.putBool("mqon", s.mqttOn);
  prefs.putString("mqhost", s.mqttHost);
  prefs.putUShort("mqport", s.mqttPort);
  prefs.putString("mquser", s.mqttUser);
  prefs.putString("mqpass", s.mqttPass);
  prefs.putString("mqbase", s.mqttBase);
  prefs.putBool("hadisc", s.haDisc);
  prefs.putString("bike", s.bikeName);
  prefs.putUChar("lang", s.lang);
  prefs.end();
  xSemaphoreTake(cfgMtx, portMAX_DELAY); cfg = s; xSemaphoreGive(cfgMtx);
  applyHot(s);
}

// ============================ Datensatz 0x32/0x03 ============================
struct SpeedRec { uint16_t limit; uint8_t d0, d1; uint16_t circ; };
static bool recEq(const SpeedRec &a, const SpeedRec &b) {
  return a.limit == b.limit && a.d0 == b.d0 && a.d1 == b.d1 && a.circ == b.circ;
}
static SpeedRec legalRec(const Settings &s) { return {s.oLimit, s.oDia0, s.oDia1, s.oCirc}; }

// Datensatz für den Schnell-Modus. Liefert false + Grund, wenn nicht möglich.
static bool openRec(const Settings &s, SpeedRec &r, const char **why) {
  if (!s.rimOk) { if (why) *why = "Rad noch nicht eingerichtet"; return false; }
  uint32_t tgt = uint32_t(s.targetKmh) * 100;
  if (s.targetKmh == 0) { if (why) *why = "Wunschgeschwindigkeit fehlt"; return false; }
  if (tgt <= s.oLimit) { if (why) *why = "Wunschgeschwindigkeit muss über der Originalgrenze liegen"; return false; }
  if (s.targetKmh > TARGET_MAX_KMH) { if (why) *why = "Höchstens 60 km/h"; return false; }
  // Kleinerer Umfang: Motor glaubt langsamer zu fahren und regelt erst bei "tgt" echt ab
  uint32_t c = (uint32_t(s.oCirc) * s.oLimit + tgt / 2) / tgt;
  if (c < CIRC_MIN) { if (why) *why = "Wunschgeschwindigkeit zu hoch"; return false; }
  int idx = wheelIndex(s.oDia0, s.oDia1);
  if (idx < 0 || c < WHEELS[idx].mn || c > WHEELS[idx].mx) {
    idx = -1;
    for (int i = 0; i < WHEEL_N; i++)                    // größtes Rad, dessen Bereich passt
      if (WHEELS[i].autoPick && c >= WHEELS[i].mn && c <= WHEELS[i].mx) idx = i;
  }
  if (idx < 0) { if (why) *why = "Keine passende Zollgröße in der Bafang-Tabelle"; return false; }
  r = {s.oLimit, WHEELS[idx].c0, WHEELS[idx].c1, uint16_t(c)};
  return true;
}

// ============================ Bafang-CAN-ID ============================
// 29 Bit: [28..24] Quelle | [23..19] Ziel | [18..16] Operation | [15..8] Code | [7..0] Subcode
enum : uint8_t { DEV_CONTROLLER = 0x02, DEV_DISPLAY = 0x03, DEV_BESST = 0x05, DEV_BROADCAST = 0x1F };
enum : uint8_t { OP_WRITE = 0x00, OP_READ = 0x01, OP_ACK = 0x02, OP_ERROR = 0x03 };

constexpr uint32_t bafangId(uint8_t src, uint8_t dst, uint8_t op, uint8_t code, uint8_t sub) {
  return (uint32_t(src & 0x1F) << 24) | (uint32_t(dst & 0x1F) << 19) |
         (uint32_t(op & 0x07) << 16) | (uint32_t(code) << 8) | sub;
}
static inline uint8_t idSrc(uint32_t id)  { return (id >> 24) & 0x1F; }
static inline uint8_t idDst(uint32_t id)  { return (id >> 19) & 0x1F; }
static inline uint8_t idOp(uint32_t id)   { return (id >> 16) & 0x07; }
static inline uint8_t idCode(uint32_t id) { return (id >> 8) & 0xFF; }
static inline uint8_t idSub(uint32_t id)  { return id & 0xFF; }

static_assert(bafangId(DEV_CONTROLLER, DEV_BROADCAST, OP_WRITE, 0x32, 0x01) == 0x02F83201, "ID Speed");
static_assert(bafangId(DEV_BESST, DEV_CONTROLLER, OP_WRITE, 0x32, 0x03) == 0x05103203, "ID Write");
static_assert(bafangId(DEV_BESST, DEV_CONTROLLER, OP_READ, 0x32, 0x03) == 0x05113203, "ID Read");

static inline uint16_t getU16(const uint8_t *d, int i) { return uint16_t(d[i]) | (uint16_t(d[i + 1]) << 8); }
static inline void putU16(uint8_t *d, int i, uint16_t v) { d[i] = v & 0xFF; d[i + 1] = v >> 8; }

// ============================ Laufzeit-Zustand ============================
static twai_handle_t hMotor = nullptr, hDisplay = nullptr;

// Aktueller Datensatz im Motor (Umfang 0 = unbekannt)
static std::atomic<uint16_t> ctrlCircMm{0}, ctrlLimitRaw{0};
static std::atomic<uint8_t>  ctrlDia0{0}, ctrlDia1{0};
static std::atomic<uint32_t> readSeq{0};             // zählt erfolgreiche Lesevorgänge
static std::atomic<uint32_t> lastSpeedMs{0};
static std::atomic<uint32_t> lastCtrlFrameMs{0};
static std::atomic<uint32_t> ownRequestUntilMs{0};
static std::atomic<bool>     dumpFrames{false};
static std::atomic<bool>     readRequest{false};
static std::atomic<bool>     apRequest{false};
static volatile bool wifiRestartReq = false, wifiStopReq = false;
static std::atomic<bool>     modeOpen{false};
static std::atomic<bool>     modePending{false};
static std::atomic<bool>     writeFailed{false};
static std::atomic<bool>     switchClosed{false};

struct Live {
  std::atomic<uint16_t> speed{0xFFFF}, current{0}, voltage{0}, trip{0}, range{0xFFFF}, torque{0};
  std::atomic<uint8_t>  batt{0}, cadence{0}, temp{0}, mtemp{0xFF};
};
static Live live;

struct Stats { std::atomic<uint32_t> m2d{0}, d2m{0}, txDrop{0}, busOff{0}, errPass{0}, writes{0}; };
static Stats stats;

struct ParamReply { uint8_t op; uint8_t dlc; uint8_t data[8]; };
static QueueHandle_t replyQ = nullptr;

// ---------- CAN-Mitschnitt ----------
struct CapFrame { uint32_t t; uint32_t id; uint8_t dir; uint8_t dlc; uint8_t ext; uint8_t data[8]; };
constexpr int CAP_N = 400;
static CapFrame capBuf[CAP_N];
static int capHead = 0, capCount = 0;
static std::atomic<bool> capOn{false};
static portMUX_TYPE capMux = portMUX_INITIALIZER_UNLOCKED;

static void capture(uint8_t dir, const twai_message_t &m) {
  if (!capOn.load()) return;
  portENTER_CRITICAL(&capMux);
  CapFrame &f = capBuf[capHead];
  f.t = millis(); f.id = m.identifier; f.dir = dir; f.dlc = m.data_length_code; f.ext = m.extd;
  memcpy(f.data, m.data, 8);
  capHead = (capHead + 1) % CAP_N;
  if (capCount < CAP_N) capCount++;
  portEXIT_CRITICAL(&capMux);
}

// ---------- Protokoll ----------
struct LogLine { char s[100]; };
static QueueHandle_t logQ = nullptr;
constexpr int LOG_N = 30;
static LogLine logRing[LOG_N];
static int logHead = 0, logCount = 0;
static SemaphoreHandle_t logMtx;

static void logf(const char *fmt, ...) {
  if (!logQ) return;
  LogLine l;
  int n = snprintf(l.s, sizeof(l.s), "%7lu ", (unsigned long)(millis() / 1000));
  va_list ap; va_start(ap, fmt); vsnprintf(l.s + n, sizeof(l.s) - n, fmt, ap); va_end(ap);
  xQueueSend(logQ, &l, 0);
}

static void dumpFrame(const char *dir, const twai_message_t &m) {
  if (!dumpFrames.load()) return;
  char hex[3 * 8 + 1] = {0};
  for (int i = 0; i < m.data_length_code && i < 8; i++) snprintf(hex + 3 * i, 4, "%02X ", m.data[i]);
  logf("%s %08lX [%u] %s", dir, (unsigned long)m.identifier, m.data_length_code, hex);
}

// Umrechnungsfaktor: echter Umfang / im Motor eingetragener Umfang
static float scaleFactor() {
  uint16_t c = ctrlCircMm.load(), r = realCircA.load();
  if (r == 0 || c < CIRC_MIN || c > CIRC_MAX) return 1.0f;
  return float(r) / float(c);
}
static uint16_t scaleU16(uint16_t v, float f) {
  float r = v * f + 0.5f;
  return r > 65534.0f ? 65534 : uint16_t(r);
}
static bool motorAlive() { uint32_t t = lastCtrlFrameMs.load(); return t != 0 && int32_t(millis() - t) < 1000; }
static bool standsStill() {
  return live.speed.load() == 0 && int32_t(millis() - lastSpeedMs.load()) < int32_t(STANDSTILL_MAX_AGE);
}
static bool safeToService() { return !motorAlive() || standsStill(); }

static void storeCtrlRec(const uint8_t *d) {
  uint16_t c = getU16(d, 4);
  if (c < CIRC_MIN || c > CIRC_MAX) return;
  ctrlLimitRaw = getU16(d, 0); ctrlDia0 = d[2]; ctrlDia1 = d[3]; ctrlCircMm = c;
}
static SpeedRec ctrlRec() { return {ctrlLimitRaw.load(), ctrlDia0.load(), ctrlDia1.load(), ctrlCircMm.load()}; }

// ============================ Start-Grund und Absturzbericht ============================
static String bootReason, crashInfo;
static void logBootReason() {
  esp_reset_reason_t r = esp_reset_reason();
  const char *t = "unbekannt";
  switch (r) {
    case ESP_RST_POWERON:  t = "Strom eingeschaltet"; break;
    case ESP_RST_EXT:      t = "Reset-Taste"; break;
    case ESP_RST_SW:       t = "Neustart durch Software"; break;
    case ESP_RST_PANIC:    t = "Absturz"; break;
    case ESP_RST_INT_WDT:  t = "Wachhund (Interrupt)"; break;
    case ESP_RST_TASK_WDT: t = "Wachhund (Aufgabe haengt)"; break;
    case ESP_RST_WDT:      t = "Wachhund"; break;
    case ESP_RST_BROWNOUT: t = "Spannung eingebrochen"; break;
    case ESP_RST_DEEPSLEEP:t = "Tiefschlaf"; break;
    case ESP_RST_USB:      t = "Neustart ueber USB"; break;
    case ESP_RST_JTAG:     t = "Neustart ueber JTAG"; break;
    default: break;
  }
  bootReason = t;
  logf("Start-Grund: %s (%d)", t, int(r));
  if (esp_core_dump_image_check() != ESP_OK) return;
  esp_core_dump_summary_t *cs = (esp_core_dump_summary_t *)calloc(1, sizeof(esp_core_dump_summary_t));
  if (cs && esp_core_dump_get_summary(cs) == ESP_OK) {
    char b[120];
    snprintf(b, sizeof(b), "Task %.16s PC 0x%08lx RA 0x%08lx mcause %lu", cs->exc_task, (unsigned long)cs->exc_pc,
             (unsigned long)cs->ex_info.ra, (unsigned long)cs->ex_info.mcause);
    crashInfo = b;
    logf("Absturzbericht: %s", b);
  }
  free(cs);
  esp_core_dump_image_erase();          // nur einmal melden
}

// ============================ Bridge ============================
static void taskMotorToDisplay(void *) {
  esp_task_wdt_add(nullptr);
  twai_message_t m;
  for (;;) {
    esp_task_wdt_reset();
    if (twai_receive_v2(hMotor, &m, pdMS_TO_TICKS(100)) != ESP_OK) continue;
    dumpFrame("M>D", m);
    capture(0, m);
    bool forward = true;

    if (m.extd && !m.rtr && idSrc(m.identifier) == DEV_CONTROLLER) {
      uint32_t now = millis();
      lastCtrlFrameMs = now;
      uint8_t code = idCode(m.identifier), sub = idSub(m.identifier);

      if (code == 0x32 && sub == 0x03 && m.data_length_code >= 6) storeCtrlRec(m.data);
      if (code == 0x32 && sub == 0x03 && idDst(m.identifier) == DEV_BESST) {
        ParamReply r{idOp(m.identifier), m.data_length_code, {0}};
        memcpy(r.data, m.data, 8);
        xQueueSend(replyQ, &r, 0);
        if (now < ownRequestUntilMs.load()) forward = false;   // Antwort auf eigene Anfrage nicht ans Display
      }

      float f = scaleFactor();
      if (code == 0x32 && sub == 0x01 && m.data_length_code >= 2) {
        uint16_t raw = getU16(m.data, 0);
        live.speed = raw; lastSpeedMs = now;
        if (m.data_length_code >= 8) {
          live.current = getU16(m.data, 2); live.voltage = getU16(m.data, 4);
          live.temp = m.data[6]; live.mtemp = m.data[7];
        }
        if (f != 1.0f) putU16(m.data, 0, scaleU16(raw, f));
      } else if (code == 0x32 && sub == 0x00 && m.data_length_code >= 8) {
        live.batt = m.data[0]; live.trip = getU16(m.data, 1); live.cadence = m.data[3];
        live.torque = getU16(m.data, 4); live.range = getU16(m.data, 6);
        if (f != 1.0f && scaleTripA.load()) {
          putU16(m.data, 1, scaleU16(getU16(m.data, 1), f));
          uint16_t rem = getU16(m.data, 6);
          if (rem != 0xFFFF) putU16(m.data, 6, scaleU16(rem, f));
        }
      }
    }

    if (forward) {
      if (twai_transmit_v2(hDisplay, &m, pdMS_TO_TICKS(5)) == ESP_OK) stats.m2d++;
      else stats.txDrop++;
    }
  }
}

static void taskDisplayToMotor(void *) {
  esp_task_wdt_add(nullptr);
  twai_message_t m;
  for (;;) {
    esp_task_wdt_reset();
    if (twai_receive_v2(hDisplay, &m, pdMS_TO_TICKS(100)) != ESP_OK) continue;
    dumpFrame("D>M", m);
    capture(1, m);
    if (twai_transmit_v2(hMotor, &m, pdMS_TO_TICKS(5)) == ESP_OK) stats.d2m++;
    else stats.txDrop++;
  }
}

// ============================ Bus-Off-Recovery ============================
static void checkAlerts(twai_handle_t h, const char *name) {
  uint32_t a = 0;
  if (twai_read_alerts_v2(h, &a, 0) != ESP_OK || !a) return;
  if (a & TWAI_ALERT_BUS_OFF) { stats.busOff++; logf("%s: BUS-OFF, Recovery", name); twai_initiate_recovery_v2(h); }
  if (a & TWAI_ALERT_BUS_RECOVERED) { logf("%s: Bus wieder da", name); twai_start_v2(h); }
  if (a & TWAI_ALERT_ERR_PASS) { stats.errPass++; logf("%s: Error-Passive (Abschluss/Verkabelung)", name); }
  if (a & TWAI_ALERT_RX_QUEUE_FULL) logf("%s: RX-Puffer voll", name);
}

// ============================ Datensatz lesen/schreiben ============================
static bool sendToMotor(uint8_t op, const uint8_t *data, uint8_t len) {
  twai_message_t m = {};
  m.extd = 1;
  m.identifier = bafangId(DEV_BESST, DEV_CONTROLLER, op, 0x32, 0x03);
  m.data_length_code = len;
  memcpy(m.data, data, len);
  ownRequestUntilMs = millis() + REPLY_TIMEOUT_MS + 200;
  return twai_transmit_v2(hMotor, &m, pdMS_TO_TICKS(20)) == ESP_OK;
}

static bool waitReply(ParamReply &r, uint32_t timeoutMs) {
  uint32_t end = millis() + timeoutMs;
  while (millis() < end) {
    esp_task_wdt_reset();
    if (xQueueReceive(replyQ, &r, pdMS_TO_TICKS(50)) == pdTRUE) return true;
  }
  return false;
}

static bool readSpeedParams(SpeedRec &out) {
  for (int attempt = 0; attempt < 3; attempt++) {
    xQueueReset(replyQ);
    const uint8_t req[1] = {0x00};
    if (!sendToMotor(OP_READ, req, 1)) continue;
    ParamReply r;
    if (waitReply(r, REPLY_TIMEOUT_MS) && r.op != OP_ERROR && r.dlc >= 6) {
      storeCtrlRec(r.data);
      out = {getU16(r.data, 0), r.data[2], r.data[3], getU16(r.data, 4)};
      readSeq++;
      return true;
    }
  }
  return false;
}

static void logRec(const char *what, const SpeedRec &r) {
  int i = wheelIndex(r.d0, r.d1);
  logf("%s: Grenze %.2f km/h, %s, Umfang %u mm", what, r.limit / 100.0f, i >= 0 ? WHEELS[i].name : "Zoll ?", r.circ);
}

// Schreibt den ganzen Satz und prüft danach durch Lesen
static bool writeSpeedRec(const SpeedRec &want) {
  SpeedRec cur;
  if (!readSpeedParams(cur)) { logf("Schreiben: Motor antwortet nicht"); return false; }
  if (recEq(cur, want)) return true;
  uint8_t p[6];
  putU16(p, 0, want.limit); p[2] = want.d0; p[3] = want.d1; putU16(p, 4, want.circ);
  xQueueReset(replyQ);
  if (!sendToMotor(OP_WRITE, p, 6)) { logf("Schreiben: Senden fehlgeschlagen"); return false; }
  ParamReply r;
  if (!waitReply(r, REPLY_TIMEOUT_MS)) { logf("Schreiben: keine Antwort"); return false; }
  if (r.op == OP_ERROR) { logf("Schreiben: Motor lehnt den Datensatz ab"); return false; }
  SpeedRec v;
  if (readSpeedParams(v) && recEq(v, want)) {
    stats.writes++;
    motorWritesTotal++;
    if (prefs.begin("gw", false)) { prefs.putUInt("mwrites", motorWritesTotal.load()); prefs.end(); }
    logRec("Geschrieben und bestaetigt", v);
    return true;
  }
  logRec("Gegenprobe abweichend, Motor hat", v);
  return false;
}

// ============================ LED ============================
static void setLed(uint8_t r, uint8_t g, uint8_t b, uint8_t bright) {
#ifdef RGB_BUILTIN
  static uint32_t last = 0xFFFFFFFF;
  uint32_t key = (uint32_t(r) << 24) | (uint32_t(g) << 16) | (uint32_t(b) << 8) | bright;
  if (key == last) return;
  last = key;
  rgbLedWrite(RGB_BUILTIN, uint16_t(r) * bright / 255, uint16_t(g) * bright / 255, uint16_t(b) * bright / 255);
#endif
}
static std::atomic<bool> wifiActive{false};

// Ersetzt yield() des Arduino-Kerns (dort als "weak" vorgesehen). Der Webserver wartet bei einer halb
// angekommenen Anfrage bis zu 5 s in einer Schleife mit yield(). Das lässt die Leerlauf-Aufgabe nicht
// laufen, der Wachhund startete deshalb nach 3 s das ganze Gateway neu (bis 3.1.1). Alle 10 ms echte Pause.
extern "C" void yield(void) {
  static uint32_t lastPauseMs = 0;
  uint32_t ms = millis();
  if (ms - lastPauseMs >= 10) { vTaskDelay(1); lastPauseMs = millis(); }
  else vPortYield();
}

// ============================ Rollback-Schutz ============================
// Der Arduino-Kern fragt beim Start, ob die App selbst über "gut" entscheidet.
extern "C" bool verifyRollbackLater() { return true; }
static void markAppValidOnce() {
  static bool done = false;
  if (done || millis() < APP_VALID_AFTER_MS) return;
  done = true;
  const esp_partition_t *p = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(p, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    logf("Neue Firmware " FW_VERSION " bestaetigt");
  }
}

// ============================ Steuerung ============================
static void taskControl(void *) {
  esp_task_wdt_add(nullptr);
  bool stableSw = digitalRead(PIN_MODE), lastRaw = stableSw;
  uint32_t changedAt = millis();
  uint32_t edges[6] = {0}; int edgeIdx = 0;
  uint32_t pressStart = 0; bool longFired = false;
  bool lastWantOpen = false; uint32_t wantSince = millis();
  SpeedRec lastWant = {0, 0, 0, 0};
  uint8_t attempts = 0; uint32_t nextTry = 0, nextRead = 0;

  for (;;) {
    esp_task_wdt_reset();
    uint32_t now = millis();
    Settings s = getCfg();
    checkAlerts(hMotor, "Motor");
    checkAlerts(hDisplay, "Display");
    markAppValidOnce();

    // Schalter/Taster entprellen
    bool raw = digitalRead(PIN_MODE);
    if (raw != lastRaw) { lastRaw = raw; changedAt = now; }
    if (raw != stableSw && now - changedAt >= DEBOUNCE_MS) {
      stableSw = raw;
      if (s.inputMode == 1) {
        edges[edgeIdx] = now; edgeIdx = (edgeIdx + 1) % 6;
        uint32_t oldest = edges[edgeIdx];
        if (oldest && now - oldest < 6000) { apRequest = true; memset(edges, 0, sizeof(edges)); logf("Schaltermuster: WLAN an"); }
      } else if (s.inputMode == 2) {
        if (stableSw == LOW) { pressStart = now; longFired = false; }
        else if (!longFired && now - pressStart < LONG_PRESS_MS) {
          Settings t = getCfg(); t.webOpen = !t.webOpen; saveSettings(t); s = t;
          logf("Taster: %s", t.webOpen ? "SCHNELL" : "ORIGINAL");
        }
      }
    }
    if (s.inputMode == 2 && stableSw == LOW && !longFired && now - pressStart >= LONG_PRESS_MS) {
      longFired = true; apRequest = true; logf("Taster gehalten: WLAN an");
    }
    switchClosed = (stableSw == LOW);

    // Gewünschter Datensatz
    SpeedRec fast; bool fastOk = openRec(s, fast, nullptr);
    bool wantOpen = ((s.inputMode == 1) ? (stableSw == LOW) : s.webOpen) && fastOk && !heatLock.load();
    SpeedRec want = wantOpen ? fast : legalRec(s);
    if (wantOpen != lastWantOpen || !recEq(want, lastWant)) {
      lastWantOpen = wantOpen; lastWant = want; wantSince = now; attempts = 0; writeFailed = false;
    }
    modeOpen = wantOpen;

    if (readRequest.exchange(false)) {
      SpeedRec r;
      if (readSpeedParams(r)) logRec("Motor gelesen", r); else logf("Lesen fehlgeschlagen");
    }

    bool alive = motorAlive();
    if (alive && ctrlCircMm.load() == 0 && now >= nextRead) {        // Startwert holen
      SpeedRec r;
      if (readSpeedParams(r)) logRec("Motor", r);
      nextRead = millis() + 5000;
    }

    // Schreiben nur, wenn eingerichtet, Motor bekannt und Unterschied besteht
    bool pending = s.rimOk && alive && ctrlCircMm.load() != 0 && !recEq(ctrlRec(), want);
    if (pending && attempts < MAX_WRITE_ATTEMPTS && now >= nextTry && now - wantSince >= SETTLE_MS) {
      if (!standsStill()) nextTry = now + 500;
      else {
        attempts++;
        if (!writeSpeedRec(want)) {
          nextTry = millis() + 2000;
          if (attempts >= MAX_WRITE_ATTEMPTS) { writeFailed = true; logf("Schreiben aufgegeben, Modus erneut waehlen"); }
        }
      }
    }
    modePending = pending && !writeFailed.load();

    // LED: grün Original, blau schnell, weiß = Einrichtung fehlt, gelb blinkend = wartet,
    // rot blinkend = kein Motor, rot dauernd = Schreiben fehlgeschlagen, violett blitzt = WLAN an
    uint8_t b = s.ledBright;
    if (wifiActive.load() && (now % 2000) < 150) setLed(160, 0, 255, b);
    else if (!alive)               setLed(((now / 500) & 1) ? 255 : 0, 0, 0, b);
    else if (writeFailed.load())   setLed(255, 0, 0, b);
    else if (!s.rimOk)             setLed(200, 200, 200, b);
    else if (modePending.load())   setLed(((now / 250) & 1) ? 255 : 0, ((now / 250) & 1) ? 180 : 0, 0, b);
    else if (wantOpen)             setLed(0, 0, 255, b);
    else                           setLed(0, 255, 0, b);

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// ============================ Protokoll-Task ============================
static void printStatus() {
  logf("Motor %u mm, Faktor %.3f, Speed %u, M>D %lu, D>M %lu, Drops %lu, BusOff %lu",
       ctrlCircMm.load(), scaleFactor(), live.speed.load(), (unsigned long)stats.m2d.load(),
       (unsigned long)stats.d2m.load(), (unsigned long)stats.txDrop.load(), (unsigned long)stats.busOff.load());
}

static void taskLog(void *) {
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);
#endif
  Serial.begin(115200);
  LogLine l;
  for (;;) {
    bool usb = (bool)Serial;
    if (xQueueReceive(logQ, &l, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (usb) Serial.println(l.s);
      xSemaphoreTake(logMtx, portMAX_DELAY);
      logRing[logHead] = l; logHead = (logHead + 1) % LOG_N; if (logCount < LOG_N) logCount++;
      xSemaphoreGive(logMtx);
    }
    if (usb && Serial.available()) {
      char c = Serial.read();
      if (c == 'd') { dumpFrames = !dumpFrames.load(); logf("Mitschnitt seriell %s", dumpFrames.load() ? "AN" : "AUS"); }
      if (c == 's') printStatus();
      if (c == 'r') readRequest = true;
      if (c == 'w') apRequest = true;
      if (c == 'x') {                       // Gerätepasswort löschen (nur per USB)
        Settings st = getCfg(); st.apPass[0] = 0; saveSettings(st);
        logf("Geraetepasswort geloescht, WLAN offen zur Einrichtung"); wifiRestartReq = true;
      }
    }
  }
}

// ============================ Firmware-Update von GitHub ============================
enum UpdState : uint8_t { UPD_IDLE, UPD_CHECKING, UPD_CURRENT, UPD_AVAILABLE, UPD_LOADING, UPD_DONE, UPD_ERROR };
static std::atomic<uint8_t> updState{UPD_IDLE};
static std::atomic<uint8_t> updProgress{0};
static SemaphoreHandle_t updMtx;
static String updMsg, updTag, updNotes, updUrl, updSha;   // geschützt durch updMtx
static std::atomic<bool> updBusy{false};

static void setUpd(uint8_t st, const String &msg) {
  xSemaphoreTake(updMtx, portMAX_DELAY); updMsg = msg; xSemaphoreGive(updMtx);
  updState = st;
  if (msg.length()) logf("Update: %s", msg.c_str());
}

static bool parseVer(const String &v, int out[3]) {
  int i = 0; out[0] = out[1] = out[2] = 0;
  const char *p = v.c_str();
  while (*p && !isdigit((unsigned char)*p)) p++;
  if (!*p) return false;
  while (*p && i < 3) {
    out[i++] = atoi(p);
    while (isdigit((unsigned char)*p)) p++;
    if (*p == '.') p++; else break;
  }
  return true;
}
static bool newerThanMe(const String &tag) {
  int a[3], b[3];
  if (!parseVer(tag, a) || !parseVer(FW_VERSION, b)) return false;
  for (int i = 0; i < 3; i++) if (a[i] != b[i]) return a[i] > b[i];
  return false;
}

// Liest den Wert eines JSON-Strings ab Position "from" (einfacher Parser, reicht für die GitHub-API)
static String jsonStr(const String &j, const char *key, int from, int *endPos) {
  String k = String("\"") + key + "\":";
  int p = j.indexOf(k, from);
  if (p < 0) return "";
  p += k.length();
  while (p < (int)j.length() && j[p] == ' ') p++;
  if (p >= (int)j.length() || j[p] != '"') return "";
  String out; p++;
  while (p < (int)j.length() && j[p] != '"') {
    char c = j[p++];
    if (c == '\\' && p < (int)j.length()) {
      char e = j[p++];
      if (e == 'n') out += '\n'; else if (e == 'r') {} else if (e == 't') out += ' ';
      else if (e == 'u') { p += 4; out += '?'; } else out += e;
    } else out += c;
    if (out.length() > 1500) break;
  }
  if (endPos) *endPos = p;
  return out;
}

static void updCheck() {
  Settings s = getCfg();
  NetworkClientSecure c; c.useBuiltinCACertBundle();
  HTTPClient h;
  h.setUserAgent(String("bafang-gateway/") + FW_VERSION);
  h.setTimeout(15000);
  String url = String("https://api.github.com/repos/") + s.repo + "/releases/latest";
  if (!h.begin(c, url)) { setUpd(UPD_ERROR, "GitHub nicht erreichbar"); return; }
  h.addHeader("Accept", "application/vnd.github+json");
  int code = h.GET();
  if (code == 404) { h.end(); setUpd(UPD_ERROR, "Projekt oder Release auf GitHub nicht gefunden"); return; }
  if (code != 200) { h.end(); setUpd(UPD_ERROR, String("GitHub antwortet mit ") + code); return; }
  if (h.getSize() > 60000) { h.end(); setUpd(UPD_ERROR, "Antwort von GitHub zu gross"); return; }
  String j = h.getString();
  h.end();
  String tag = jsonStr(j, "tag_name", 0, nullptr);
  String notes = jsonStr(j, "body", 0, nullptr);
  String nameKey = String("\"name\":\"") + OTA_ASSET + "\"";
  int a = j.indexOf(nameKey);
  String dl, sha;
  if (a >= 0) {
    int e = 0;
    dl = jsonStr(j, "browser_download_url", a, &e);
    int d = j.indexOf("\"digest\":\"sha256:", a);
    if (d >= 0 && d < e) sha = j.substring(d + 17, d + 17 + 64);
  }
  if (!tag.length()) { setUpd(UPD_ERROR, "Release ohne Versionsnummer"); return; }
  xSemaphoreTake(updMtx, portMAX_DELAY); updTag = tag; updNotes = notes; updUrl = dl; updSha = sha; xSemaphoreGive(updMtx);
  if (!newerThanMe(tag)) { setUpd(UPD_CURRENT, String("Aktuell, neueste Version ist ") + tag); return; }
  if (!dl.length()) { setUpd(UPD_ERROR, String("Release ") + tag + " enthaelt keine Datei " + OTA_ASSET); return; }
  if (sha.length() != 64) { setUpd(UPD_ERROR, String("Release ") + tag + " ohne Pruefsumme, Update verweigert"); return; }
  setUpd(UPD_AVAILABLE, String("Neue Version ") + tag + " verfuegbar");
}

static bool updInstall() {
  String url, sha, tag;
  xSemaphoreTake(updMtx, portMAX_DELAY); url = updUrl; sha = updSha; tag = updTag; xSemaphoreGive(updMtx);
  updProgress = 0;
  NetworkClientSecure c; c.useBuiltinCACertBundle();
  HTTPClient h;
  h.setUserAgent(String("bafang-gateway/") + FW_VERSION);
  h.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  h.setTimeout(20000);
  if (!h.begin(c, url)) { setUpd(UPD_ERROR, "Download nicht moeglich"); return false; }
  int code = h.GET();
  if (code != 200) { h.end(); setUpd(UPD_ERROR, String("Download: Fehler ") + code); return false; }
  int len = h.getSize();
  if (len <= 0) { h.end(); setUpd(UPD_ERROR, "Download: Groesse unbekannt"); return false; }
  if (!Update.begin(len)) { h.end(); setUpd(UPD_ERROR, "Firmware zu gross fuer den Speicher"); return false; }
  SHA2Builder sha2(32); sha2.begin();
  NetworkClient *st = h.getStreamPtr();
  static uint8_t buf[1024];
  int got = 0; uint32_t lastData = millis(); bool broken = false;
  while (got < len) {
    if (!safeToService()) { setUpd(UPD_ERROR, "Abgebrochen: Rad faehrt"); broken = true; break; }
    size_t av = st->available();
    if (!av) {
      if (!h.connected() || millis() - lastData > 15000) { setUpd(UPD_ERROR, "Download abgebrochen"); broken = true; break; }
      delay(5); continue;
    }
    int n = st->readBytes(buf, av > sizeof(buf) ? sizeof(buf) : av);
    if (n <= 0) continue;
    lastData = millis();
    sha2.add(buf, n);
    if (Update.write(buf, n) != (size_t)n) { setUpd(UPD_ERROR, "Schreiben in den Speicher fehlgeschlagen"); broken = true; break; }
    got += n;
    updProgress = uint8_t(uint64_t(got) * 100 / len);
  }
  sha2.calculate();
  h.end();
  if (broken || got != len) { Update.abort(); return false; }
  if (!sha.equalsIgnoreCase(sha2.toString())) { Update.abort(); setUpd(UPD_ERROR, "Pruefsumme falsch, nichts installiert"); return false; }
  if (!Update.end(true)) { setUpd(UPD_ERROR, "Firmware-Datei ungueltig"); return false; }
  setUpd(UPD_DONE, String("Version ") + tag + " installiert, Neustart");
  return true;
}

static void taskUpdate(void *arg) {
  bool install = arg != nullptr;
  if (!install) updCheck();
  else if (updInstall()) { delay(1500); ESP.restart(); }
  updBusy = false;
  vTaskDelete(nullptr);
}

// ============================ WLAN + Webserver ============================
static WebServer server(80);
static DNSServer dns;
static uint32_t lastWebMs = 0;
static bool otaRejected = false;
// Nur Heim-WLAN (ohne eigenes Gateway-WLAN): nach Ablauf der WLAN-Zeit zu Hause, oder
// kurz zum Senden ungesendeter Fahrten. Ausserhalb der Reichweite geht es nach 2 min aus.
static bool staOnly = false;
static uint32_t staOkMs = 0, staTryMs = 0;
static bool sntpStarted = false;

static String apSsid() {
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  char b[24]; snprintf(b, sizeof(b), "Bafang-GW-%02X%02X", mac[4], mac[5]);
  return String(b);
}

static void stopWifiNow() {
  server.stop(); dns.stop();
  WiFi.disconnect(true);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiActive = false; staOnly = false;
}

// Heim-WLAN beobachten: Trenngrund ins Protokoll, Zähler für die Diagnose
static std::atomic<uint32_t> staDrops{0}, staHeals{0};
static std::atomic<uint32_t> staLostMs{0};          // 0 = verbunden
static void onWifiEvent(arduino_event_id_t ev, arduino_event_info_t info) {
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    if (!staLostMs.load()) { staLostMs = millis() | 1; staDrops++; logf("Heim-WLAN getrennt, Grund %u", info.wifi_sta_disconnected.reason); }
  } else if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    if (staLostMs.load()) logf("Heim-WLAN wieder verbunden");
    staLostMs = 0;
  }
}

static void startWifi() {
  if (wifiActive.load() && !staOnly) { lastWebMs = millis(); return; }
  if (wifiActive.load()) stopWifiNow();             // vom reinen Heim-WLAN auf beide umschalten
  Settings s = getCfg();
  bool sta = s.staSsid[0] && hasPass(s);
  WiFi.setHostname(HOSTNAME);
  static bool evReg = false;
  if (!evReg) { WiFi.onEvent(onWifiEvent); evReg = true; }
  WiFi.mode(sta ? WIFI_AP_STA : WIFI_AP);
  WiFi.setSleep(false);                               // kein Stromsparen: ESP-Clients verlieren damit gern die Verbindung
  String ssid = apSsid();
  bool ok = hasPass(s) ? WiFi.softAP(ssid.c_str(), s.apPass) : WiFi.softAP(ssid.c_str());
  if (!ok) { logf("WLAN-Start fehlgeschlagen"); WiFi.mode(WIFI_OFF); return; }
  if (sta) { WiFi.setAutoReconnect(true); WiFi.begin(s.staSsid, s.staPass); }
  dns.start(53, "*", WiFi.softAPIP());
  server.begin();
  lastWebMs = millis(); staOkMs = millis();
  wifiActive = true; staOnly = false;
  logf("WLAN %s an%s%s", ssid.c_str(), hasPass(s) ? "" : " (offen, Passwort setzen!)", sta ? ", verbinde mit Heim-WLAN" : "");
}

static void startWifiSta() {
  Settings s = getCfg();
  if (wifiActive.load() || !s.staSsid[0] || !hasPass(s)) return;
  WiFi.setHostname(HOSTNAME);
  static bool evReg = false;
  if (!evReg) { WiFi.onEvent(onWifiEvent); evReg = true; }
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(s.staSsid, s.staPass);
  server.begin();
  staOkMs = staTryMs = millis();
  wifiActive = true; staOnly = true;
  logf("Heim-WLAN wird gesucht");
}

static void stopWifi() {
  if (!wifiActive.load()) return;
  if (updBusy.load()) return;                       // laufendes Update nicht abschneiden
  stopWifiNow();
  staTryMs = millis();
  logf("WLAN aus");
}

// Nach Ablauf der WLAN-Zeit: eigenes WLAN aus, Heim-WLAN bleibt, solange es verbunden ist
static void apOffKeepSta() {
  if (updBusy.load()) return;
  if (WiFi.status() != WL_CONNECTED) { stopWifi(); return; }
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  staOnly = true; staOkMs = millis();
  logf("Gateway-WLAN aus, Heim-WLAN bleibt verbunden");
}

// ---------- Anmeldung ----------
constexpr int TOKEN_N = 4;
static String tokens[TOKEN_N];
static int tokenNext = 0;
static uint8_t loginFails = 0;
static uint32_t loginLockUntil = 0;

static String newToken() {
  char b[33];
  for (int i = 0; i < 4; i++) snprintf(b + 8 * i, 9, "%08lx", (unsigned long)esp_random());
  tokens[tokenNext] = b; tokenNext = (tokenNext + 1) % TOKEN_N;
  return String(b);
}
static void clearTokens() { for (auto &t : tokens) t = ""; }

static bool authed() {
  Settings s = getCfg();
  if (!hasPass(s)) return true;                     // Ersteinrichtung: noch kein Passwort
  String t = server.header("X-Token");
  if (!t.length()) t = server.arg("t");
  if (t.length() != 32) return false;
  for (auto &k : tokens) if (k == t) return true;
  return false;
}

static void sendJson(const String &j) { lastWebMs = millis(); server.send(200, "application/json", j); }
static void sendErrC(const char *msg, int code) {
  lastWebMs = millis();
  server.send(code, "application/json", String("{\"ok\":false,\"msg\":\"") + msg + "\"}");
}
static void sendErr(const char *msg) { sendErrC(msg, 400); }
static bool guard() {
  if (authed()) return true;
  sendErrC("Bitte anmelden", 401);
  return false;
}

static String jsonEsc(const String &in) {
  String o; o.reserve(in.length() + 8);
  for (unsigned i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}
static String recJson(const SpeedRec &r) {
  int i = wheelIndex(r.d0, r.d1);
  return String("{\"limit\":") + String(r.limit / 100.0f, 2) + ",\"wheel\":" + i +
         ",\"wheelName\":\"" + jsonEsc(i >= 0 ? WHEELS[i].name : "?") + "\",\"circ\":" + r.circ + "}";
}

// ---------- Fahrtenbuch und Home Assistant ----------
static void startUpdTask(bool install);
#include "rides.h"
#include "ha_mqtt.h"

// ---------- Handler ----------
static void handleInfo() {        // ohne Anmeldung: nur was die Anmeldeseite braucht
  Settings s = getCfg();
  sendJson(String("{\"fw\":\"" FW_VERSION "\",\"hasPass\":") + (hasPass(s) ? "true" : "false") +
           ",\"ssid\":\"" + apSsid() + "\",\"authed\":" + (authed() ? "true" : "false") + "}");
}

static void handleLogin() {
  Settings s = getCfg();
  if (millis() < loginLockUntil) return sendErrC("Zu viele Versuche, bitte 30 s warten", 429);
  if (!hasPass(s) || server.arg("pass") == s.apPass) {
    loginFails = 0;
    return sendJson(String("{\"ok\":true,\"token\":\"") + newToken() + "\"}");
  }
  if (++loginFails >= 5) { loginFails = 0; loginLockUntil = millis() + 30000; }
  sendErrC("Passwort falsch", 403);
}

static void handleStatus() {
  if (!guard()) return;
  Settings s = getCfg();
  float f = scaleFactor();
  uint16_t sp = live.speed.load();
  SpeedRec fast; const char *why = ""; bool fastOk = openRec(s, fast, &why);
  String j; j.reserve(3800);
  j += "{\"fw\":\"" FW_VERSION "\"";
  j += ",\"uptime\":" + String(millis() / 1000);
  j += ",\"alive\":" + String(motorAlive() ? "true" : "false");
  j += ",\"open\":" + String(modeOpen.load() ? "true" : "false");
  j += ",\"pending\":" + String(modePending.load() ? "true" : "false");
  j += ",\"writeFailed\":" + String(writeFailed.load() ? "true" : "false");
  j += ",\"input\":" + String(s.inputMode);
  j += ",\"sw\":" + String(switchClosed.load() ? "true" : "false");
  j += ",\"hasPass\":" + String(hasPass(s) ? "true" : "false");
  j += ",\"rimOk\":" + String(s.rimOk ? "true" : "false");
  j += ",\"fastOk\":" + String(fastOk ? "true" : "false");
  j += ",\"fastWhy\":\"" + jsonEsc(fastOk ? "" : why) + "\"";
  j += ",\"fast\":" + (fastOk ? recJson(fast) : String("null"));
  j += ",\"target\":" + String(s.targetKmh);
  j += ",\"method\":" + String(s.method);
  j += ",\"legalKmh\":" + String(s.oLimit / 100.0f, 2);
  j += ",\"ctrlKnown\":" + String(ctrlCircMm.load() ? "true" : "false");
  j += ",\"ctrl\":" + recJson(ctrlRec());
  j += ",\"readSeq\":" + String(readSeq.load());
  j += ",\"factor\":" + String(f, 4);
  j += ",\"speed\":" + String(sp == 0xFFFF ? -1.0f : sp * f / 100.0f, 1);
  j += ",\"speedRaw\":" + String(sp == 0xFFFF ? -1.0f : sp / 100.0f, 2);
  j += ",\"volt\":" + String(live.voltage.load() / 100.0f, 2);
  j += ",\"amp\":" + String(live.current.load() / 100.0f, 2);
  j += ",\"batt\":" + String(live.batt.load());
  j += ",\"cad\":" + String(live.cadence.load());
  j += ",\"torque\":" + String(live.torque.load());
  j += ",\"temp\":" + String(int(live.temp.load()) - 40);
  j += ",\"mtemp\":" + String(live.mtemp.load() == 0xFF ? -999 : int(live.mtemp.load()) - 40);
  j += ",\"trip\":" + String(live.trip.load() * f / 100.0f, 2);
  j += ",\"range\":" + String(live.range.load() == 0xFFFF ? -1.0f : live.range.load() * f / 100.0f, 1);
  j += ",\"m2d\":" + String(stats.m2d.load()) + ",\"d2m\":" + String(stats.d2m.load());
  j += ",\"drops\":" + String(stats.txDrop.load()) + ",\"busoff\":" + String(stats.busOff.load());
  j += ",\"errpass\":" + String(stats.errPass.load()) + ",\"writes\":" + String(stats.writes.load());
  int cc; portENTER_CRITICAL(&capMux); cc = capCount; portEXIT_CRITICAL(&capMux);
  j += ",\"capOn\":" + String(capOn.load() ? "true" : "false") + ",\"capCount\":" + String(cc);
  bool staOn = WiFi.status() == WL_CONNECTED;
  j += ",\"staOn\":" + String(staOn ? "true" : "false");
  j += ",\"staIp\":\"" + (staOn ? WiFi.localIP().toString() : String("")) + "\"";
  j += ",\"apClients\":" + String(WiFi.softAPgetStationNum());
  j += ",\"wifiAp\":" + String(wifiActive.load() && !staOnly ? "true" : "false");
  // Fahrtenbuch, MQTT, Extras
  j += ",\"log_on\":" + String(s.logOn ? "true" : "false");
  j += ",\"rideOn\":" + String(rides::inSeg ? "true" : "false");
  j += ",\"rideKm\":" + String(rides::inSeg ? rides::cur.distM / 1000.0f : 0.0f, 2);
  j += ",\"rideWh\":" + String(rides::inSeg ? rides::cur.eCWh / 100.0f : 0.0f, 1);
  j += ",\"rideMin\":" + String(rides::inSeg ? rides::cur.durS / 60.0f : 0.0f, 1);
  j += ",\"rideDemo\":" + String(rides::inSeg && (rides::cur.flags & rides::F_DEMO) ? "true" : "false");
  j += ",\"rides\":" + String(rides::rideCount) + ",\"odo\":" + String(rides::odoM / 1000.0f, 1);
  j += ",\"energyKwh\":" + String(rides::eTotCWh / 100000.0f, 3);
  j += ",\"whKm\":" + String(rides::whPerKm, 1);
  float re = rides::rangeEstimate(live.batt.load());
  j += ",\"rangeEst\":" + String(re, 0);
  j += ",\"ridesPending\":" + String(rides::pending()) + ",\"storePct\":" + String(rides::storePct(), 0);
  j += ",\"storeErr\":\"" + jsonEsc(rides::err) + "\"";
  j += ",\"storeKb\":" + String(rides::part ? rides::part->size / 1024 : 0);
  j += ",\"mqtt\":\"" + jsonEsc(ha::status) + "\",\"mqttId\":\"" + jsonEsc(ha::devId) + "\"";
  j += ",\"heatLock\":" + String(heatLock.load() ? "true" : "false");
  j += ",\"nvsOk\":" + String(nvsOk.load() ? "true" : "false");
  j += ",\"writesTotal\":" + String(motorWritesTotal.load());
  j += ",\"staDrops\":" + String(staDrops.load()) + ",\"staHeals\":" + String(staHeals.load());
  j += ",\"heap\":" + String(ESP.getFreeHeap()) + ",\"heapMin\":" + String(ESP.getMinFreeHeap());
  j += ",\"bootReason\":\"" + bootReason + "\",\"crash\":\"" + crashInfo + "\"";
  j += ",\"gpsFix\":" + String(rides::gps.fix ? "true" : "false") + ",\"gpsSats\":" + String(rides::gps.sats);
  j += ",\"timeOk\":" + String(rides::timeValid() ? "true" : "false");
  xSemaphoreTake(updMtx, portMAX_DELAY);
  j += ",\"upd\":{\"state\":" + String(updState.load()) + ",\"progress\":" + String(updProgress.load()) +
       ",\"msg\":\"" + jsonEsc(updMsg) + "\",\"tag\":\"" + jsonEsc(updTag) + "\",\"notes\":\"" + jsonEsc(updNotes) + "\"}";
  xSemaphoreGive(updMtx);
  j += ",\"log\":[";
  xSemaphoreTake(logMtx, portMAX_DELAY);
  for (int i = 0; i < logCount; i++) {
    int idx = (logHead - logCount + i + LOG_N) % LOG_N;
    if (i) j += ',';
    j += '"'; j += jsonEsc(logRing[idx].s); j += '"';
  }
  xSemaphoreGive(logMtx);
  j += "]}";
  sendJson(j);
}

static void handleGetSettings() {
  if (!guard()) return;
  Settings s = getCfg();
  String j; j.reserve(2200);
  j += "{\"rimOk\":" + String(s.rimOk ? "true" : "false");
  j += ",\"orig\":" + recJson(legalRec(s));
  j += ",\"target\":" + String(s.targetKmh) + ",\"method\":" + String(s.method);
  j += ",\"inputMode\":" + String(s.inputMode);
  j += ",\"bootLegal\":" + String(s.bootLegal ? "true" : "false");
  j += ",\"scaleTrip\":" + String(s.scaleTrip ? "true" : "false");
  j += ",\"ledBright\":" + String(s.ledBright);
  j += ",\"apAtBoot\":" + String(s.apAtBoot) + ",\"apTimeoutMin\":" + String(s.apTimeoutMin);
  j += ",\"hasPass\":" + String(hasPass(s) ? "true" : "false");
  j += ",\"ssid\":\"" + apSsid() + "\"";
  j += ",\"staSsid\":\"" + jsonEsc(s.staSsid) + "\",\"staHasPass\":" + String(s.staPass[0] ? "true" : "false");
  j += ",\"repo\":\"" + jsonEsc(s.repo) + "\"";
  j += ",\"logOn\":" + String(s.logOn ? "true" : "false") + ",\"gpsRx\":" + String(s.gpsRx);
  j += ",\"holdPin\":" + String(s.holdPin) + ",\"holdSec\":" + String(s.holdSec) + ",\"heatC\":" + String(s.heatC);
  j += ",\"mqttOn\":" + String(s.mqttOn ? "true" : "false") + ",\"mqttHost\":\"" + jsonEsc(s.mqttHost) + "\"";
  j += ",\"mqttPort\":" + String(s.mqttPort) + ",\"mqttUser\":\"" + jsonEsc(s.mqttUser) + "\"";
  j += ",\"mqttHasPass\":" + String(s.mqttPass[0] ? "true" : "false") + ",\"mqttBase\":\"" + jsonEsc(s.mqttBase) + "\"";
  j += ",\"haDisc\":" + String(s.haDisc ? "true" : "false") + ",\"bikeName\":\"" + jsonEsc(s.bikeName) + "\"";
  j += ",\"lang\":" + String(s.lang);
  j += ",\"wheels\":[";
  for (int i = 0; i < WHEEL_N; i++) {
    if (i) j += ',';
    j += "[\"" + jsonEsc(WHEELS[i].name) + "\"," + WHEELS[i].mn + "," + WHEELS[i].mx + "," + (WHEELS[i].autoPick ? 1 : 0) + "]";
  }
  j += "]}";
  sendJson(j);
}

static long argNum(const char *k, long def) { return server.hasArg(k) ? server.arg(k).toInt() : def; }

// Rad = Originalwerte des Motors (legaler Modus)
static void handleRim() {
  if (!guard()) return;
  Settings s = getCfg();
  long w = argNum("wheel", -1), circ = argNum("circ", 0);
  float lim = server.hasArg("limit") ? server.arg("limit").toFloat() : 0;
  if (w < 0 || w >= WHEEL_N) return sendErr("Bitte eine Zollgroesse waehlen");
  if (circ < WHEELS[w].mn || circ > WHEELS[w].mx) {
    char m[96]; snprintf(m, sizeof(m), "Umfang passt nicht zu %s (erlaubt %u bis %u mm)", WHEELS[w].name, WHEELS[w].mn, WHEELS[w].mx);
    return sendErr(m);
  }
  if (lim < 10 || lim > 25.0f) return sendErr("Originalgrenze muss zwischen 10 und 25 km/h liegen. Erst die Originalwerte im Motor herstellen.");
  s.oDia0 = WHEELS[w].c0; s.oDia1 = WHEELS[w].c1; s.oCirc = circ; s.oLimit = uint16_t(lim * 100 + 0.5f);
  s.rimOk = true;
  SpeedRec r;
  if (s.targetKmh && !openRec(s, r, nullptr)) s.targetKmh = 0;    // alte Wunschgeschwindigkeit passt nicht mehr
  saveSettings(s);
  logRec("Rad gespeichert", legalRec(s));
  sendJson("{\"ok\":true}");
}

static void handleSpeed() {
  if (!guard()) return;
  Settings s = getCfg();
  long t = argNum("target", s.targetKmh);
  if (t < 0 || t > TARGET_MAX_KMH) return sendErr("Wunschgeschwindigkeit hoechstens 60 km/h");
  Settings n = s; n.targetKmh = t; n.method = 0;
  SpeedRec r; const char *why = "";
  if (t && !openRec(n, r, &why)) return sendErr(why);
  saveSettings(n);
  logf("Schnell-Modus: %ld km/h", t);
  sendJson("{\"ok\":true}");
}

static void handleOps() {
  if (!guard()) return;
  Settings s = getCfg();
  long inp = argNum("inputMode", s.inputMode), led = argNum("ledBright", s.ledBright);
  if (inp < 0 || inp > 2 || led < 0 || led > 255) return sendErr("Ungueltiger Wert");
  s.inputMode = inp; s.ledBright = led;
  if (server.hasArg("bootLegal")) s.bootLegal = server.arg("bootLegal") == "1";
  if (server.hasArg("scaleTrip")) s.scaleTrip = server.arg("scaleTrip") == "1";
  saveSettings(s);
  sendJson("{\"ok\":true}");
}

static void handleNet() {
  if (!guard()) return;
  Settings s = getCfg();
  bool restart = false, passChanged = false;
  if (server.hasArg("apPass") && server.arg("apPass").length() > 0) {
    String p = server.arg("apPass");
    if (p.length() < 8 || p.length() > 63) return sendErr("Passwort braucht 8 bis 63 Zeichen");
    for (unsigned i = 0; i < p.length(); i++)
      if (p[i] < 32 || p[i] > 126) return sendErr("Passwort: nur einfache Zeichen ohne Umlaute");
    strlcpy(s.apPass, p.c_str(), sizeof(s.apPass));
    restart = passChanged = true;
  }
  if (server.hasArg("staSsid")) {
    String n = server.arg("staSsid");
    if (n.length() > 32) return sendErr("WLAN-Name zu lang");
    if (n.length() && !hasPass(s)) return sendErr("Erst das Geraetepasswort festlegen");
    if (n != s.staSsid) restart = true;
    strlcpy(s.staSsid, n.c_str(), sizeof(s.staSsid));
    if (!n.length()) s.staPass[0] = 0;
  }
  if (server.hasArg("staPass") && server.arg("staPass").length() > 0) {
    String p = server.arg("staPass");
    if (p.length() > 63) return sendErr("WLAN-Passwort zu lang");
    strlcpy(s.staPass, p.c_str(), sizeof(s.staPass));
    restart = true;
  }
  if (server.hasArg("repo")) {
    String r = server.arg("repo"); r.trim();
    if (r.startsWith("https://github.com/")) r = r.substring(19);
    while (r.endsWith("/")) r.remove(r.length() - 1);
    int slash = r.indexOf('/');
    if (r.length() && (slash <= 0 || slash != r.lastIndexOf('/') || slash == (int)r.length() - 1))
      return sendErr("GitHub-Projekt bitte als besitzer/projekt angeben");
    strlcpy(s.repo, r.c_str(), sizeof(s.repo));
  }
  long apb = argNum("apAtBoot", s.apAtBoot), apt = argNum("apTimeoutMin", s.apTimeoutMin);
  if (apb < 0 || apb > 1 || apt < 0 || apt > 240) return sendErr("WLAN-Zeit: 0 (dauerhaft an) bis 240 Minuten");
  s.apAtBoot = apb; s.apTimeoutMin = apt;
  saveSettings(s);
  logf("Verbindung gespeichert");
  if (passChanged) clearTokens();
  sendJson(String("{\"ok\":true,\"reconnect\":") + (restart ? "true" : "false") + ",\"relogin\":" + (passChanged ? "true" : "false") + "}");
  if (restart) wifiRestartReq = true;
}

static void handleMode() {
  if (!guard()) return;
  Settings s = getCfg();
  if (s.inputMode == 1) return sendErr("Der Modus wird mit dem Kippschalter gewaehlt");
  bool open = server.arg("open") == "1";
  SpeedRec r; const char *why = "";
  if (open && !openRec(s, r, &why)) return sendErr(why);
  s.webOpen = open;
  saveSettings(s);
  logf("Web: %s", open ? "SCHNELL" : "ORIGINAL");
  sendJson("{\"ok\":true}");
}

static void startUpdTask(bool install) {
  if (xTaskCreate(taskUpdate, install ? "updinst" : "updchk", 12288, install ? (void *)1 : nullptr, 3, nullptr) != pdPASS) {
    updBusy = false; setUpd(UPD_ERROR, "Kein Speicher fuer das Update");
  }
}

static void handleOtaCheck() {
  if (!guard()) return;
  Settings s = getCfg();
  if (!hasPass(s)) return sendErr("Erst das Geraetepasswort festlegen");
  if (!s.repo[0]) return sendErr("Erst das GitHub-Projekt eintragen");
  if (WiFi.status() != WL_CONNECTED) return sendErr("Keine Internetverbindung: Heim-WLAN eintragen und in Reichweite sein");
  if (updBusy.exchange(true)) return sendErr("Update laeuft bereits");
  setUpd(UPD_CHECKING, "Suche nach Updates");
  startUpdTask(false);
  sendJson("{\"ok\":true}");
}

static void handleOtaInstall() {
  if (!guard()) return;
  if (!hasPass(getCfg())) return sendErr("Erst das Geraetepasswort festlegen");
  if (updState.load() != UPD_AVAILABLE) return sendErr("Erst nach Updates suchen");
  if (!safeToService()) return sendErr("Nur im Stand");
  if (updBusy.exchange(true)) return sendErr("Update laeuft bereits");
  setUpd(UPD_LOADING, "Lade Firmware");
  startUpdTask(true);
  sendJson("{\"ok\":true}");
}

static void handleCapture() {
  if (!guard()) return;
  bool on = server.arg("on") == "1";
  if (on) { portENTER_CRITICAL(&capMux); capHead = 0; capCount = 0; portEXIT_CRITICAL(&capMux); }
  capOn = on;
  logf("Mitschnitt %s", on ? "gestartet" : "gestoppt");
  sendJson("{\"ok\":true}");
}

static void handleCaptureCsv() {
  if (!guard()) return;
  lastWebMs = millis();
  CapFrame *copy = (CapFrame *)malloc(sizeof(capBuf));
  if (!copy) return sendErr("Kein Speicher");
  int n, head;
  portENTER_CRITICAL(&capMux); memcpy(copy, capBuf, sizeof(capBuf)); n = capCount; head = capHead; portEXIT_CRITICAL(&capMux);
  server.sendHeader("Content-Disposition", "attachment; filename=bafang-mitschnitt.csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  server.sendContent("zeit_ms;richtung;id;ext;dlc;daten\n");
  String chunk; chunk.reserve(2048);
  for (int i = 0; i < n; i++) {
    const CapFrame &f = copy[(head - n + i + CAP_N) % CAP_N];
    char line[96];
    int k = snprintf(line, sizeof(line), "%lu;%s;%08lX;%u;%u;", (unsigned long)f.t, f.dir ? "D>M" : "M>D",
                     (unsigned long)f.id, f.ext, f.dlc);
    for (int b = 0; b < f.dlc && b < 8; b++) k += snprintf(line + k, sizeof(line) - k, "%02X ", f.data[b]);
    snprintf(line + k, sizeof(line) - k, "\n");
    chunk += line;
    if (chunk.length() > 1800) { server.sendContent(chunk); chunk = ""; }
  }
  if (chunk.length()) server.sendContent(chunk);
  server.sendContent("");
  free(copy);
}

// Text-Einstellung übernehmen: nur druckbare Zeichen, Länge begrenzt
static bool argText(const char *k, char *dst, size_t n, const char *what, String &err, bool keepIfEmpty = false) {
  if (!server.hasArg(k)) return true;
  String v = server.arg(k); v.trim();
  if (keepIfEmpty && !v.length()) return true;
  if (v.length() >= n) { err = String(what) + " zu lang"; return false; }
  for (unsigned i = 0; i < v.length(); i++) if ((uint8_t)v[i] < 32) { err = String(what) + ": ungueltige Zeichen"; return false; }
  strlcpy(dst, v.c_str(), n);
  return true;
}

static void handleMqtt() {
  if (!guard()) return;
  Settings s = getCfg(); String e;
  if (server.hasArg("mqttOn")) s.mqttOn = server.arg("mqttOn") == "1";
  if (server.hasArg("haDisc")) s.haDisc = server.arg("haDisc") == "1";
  if (server.hasArg("lang")) { long l = server.arg("lang").toInt(); s.lang = (l >= 0 && l <= 2) ? l : 0; }
  long port = argNum("mqttPort", s.mqttPort);
  if (port < 1 || port > 65535) return sendErr("Port 1 bis 65535");
  s.mqttPort = port;
  if (!argText("mqttHost", s.mqttHost, sizeof(s.mqttHost), "Server", e) ||
      !argText("mqttUser", s.mqttUser, sizeof(s.mqttUser), "Benutzer", e) ||
      !argText("mqttPass", s.mqttPass, sizeof(s.mqttPass), "Passwort", e, true) ||
      !argText("mqttBase", s.mqttBase, sizeof(s.mqttBase), "Basis-Topic", e) ||
      !argText("bikeName", s.bikeName, sizeof(s.bikeName), "Name", e)) return sendErr(e.c_str());
  if (server.hasArg("mqttPassClear") && server.arg("mqttPassClear") == "1") s.mqttPass[0] = 0;
  for (char *c = s.mqttBase; *c; c++) if (*c == '#' || *c == '+' || *c == ' ') return sendErr("Basis-Topic ohne Leerzeichen, # und +");
  if (!s.mqttBase[0]) strlcpy(s.mqttBase, "bafang", sizeof(s.mqttBase));
  if (!s.bikeName[0]) strlcpy(s.bikeName, "E-Bike", sizeof(s.bikeName));
  if (s.mqttOn && !s.mqttHost[0]) return sendErr("Bitte den MQTT-Server eintragen");
  if (s.mqttOn && !s.staSsid[0]) return sendErr("MQTT braucht das Heim-WLAN: erst unter Verbindung eintragen");
  saveSettings(s);
  logf("MQTT %s", s.mqttOn ? "gespeichert" : "aus");
  sendJson("{\"ok\":true}");
}

static void handleExtras() {
  if (!guard()) return;
  Settings s = getCfg();
  long gps = argNum("gpsRx", s.gpsRx), hold = argNum("holdPin", s.holdPin), hs = argNum("holdSec", s.holdSec), heat = argNum("heatC", s.heatC);
  if (gps != -1 && !rides::pinFree(gps)) return sendErr("GPS-Pin: -1 (keiner) oder 0, 1, 3, 18 bis 23");
  if (hold != -1 && !rides::pinFree(hold)) return sendErr("Nachlauf-Pin: -1 (keiner) oder 0, 1, 3, 18 bis 23");
  if (gps != -1 && gps == hold) return sendErr("GPS und Nachlauf brauchen verschiedene Pins");
  if (hs < 30 || hs > 900) return sendErr("Nachlauf 30 bis 900 Sekunden");
  if (heat != 0 && (heat < 60 || heat > 140)) return sendErr("Hitzeschutz: 0 (aus) oder 60 bis 140 Grad");
  bool restart = gps != s.gpsRx || hold != s.holdPin;
  if (server.hasArg("logOn")) s.logOn = server.arg("logOn") == "1";
  s.gpsRx = gps; s.holdPin = hold; s.holdSec = hs; s.heatC = heat;
  saveSettings(s);
  logf("Extras gespeichert%s", restart ? ", Pins gelten nach Neustart" : "");
  sendJson(String("{\"ok\":true,\"restart\":") + (restart ? "true" : "false") + "}");
}

static void handleRides() {
  if (!guard()) return;
  String j; j.reserve(400 + rides::QN * 620);
  j += "{\"rides\":[";
  xSemaphoreTake(rides::mtx, portMAX_DELAY);
  for (int i = rides::q.n - 1, k = 0; i >= 0; i--, k++) {
    const rides::QEnt &e = rides::q.e[i];
    String sj = rides::sumJson(e.s);
    if (k) j += ',';
    j += sj.substring(0, sj.length() - 1) + ",\"sent\":" + (e.sent ? "true" : "false") +
         ",\"detail\":" + (e.startAbs >= rides::oldestAbs() ? "true" : "false") + "}";
  }
  xSemaphoreGive(rides::mtx);
  j += "],\"store_pct\":" + String(rides::storePct(), 0) + "}";
  sendJson(j);
}

static void handleRideCsv() {
  if (!guard()) return;
  uint32_t id = server.arg("id").toInt();
  rides::QEnt e; bool found = false;
  xSemaphoreTake(rides::mtx, portMAX_DELAY);
  for (uint8_t i = 0; i < rides::q.n; i++) if (rides::q.e[i].s.seg == id) { e = rides::q.e[i]; found = true; }
  xSemaphoreGive(rides::mtx);
  if (!found) return sendErr("Fahrt nicht gefunden");
  lastWebMs = millis();
  server.sendHeader("Content-Disposition", String("attachment; filename=fahrt-") + id + ".csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  String chunk = String("# Fahrt ") + id + " " + rides::sumJson(e.s) + "\n" + rides::CSV_HEAD;
  rides::Dec dec;
  bool have = rides::forEachRec(e.startAbs, id, [&](const uint8_t *x) {
    chunk += rides::recCsv(x, dec);
    if (chunk.length() > 1800) { server.sendContent(chunk); chunk = ""; lastWebMs = millis(); }
    return true;
  });
  if (!have) chunk += "# Messpunkte bereits ueberschrieben, nur die Zusammenfassung ist erhalten\n";
  if (chunk.length()) server.sendContent(chunk);
  server.sendContent("");
}

static void setupRoutes() {
  static const char *hdrs[] = {"X-Token"};
  server.collectHeaders(hdrs, 1);
  server.on("/", HTTP_GET, []() {
    lastWebMs = millis();
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html; charset=utf-8", (const char *)WEB_UI_GZ, WEB_UI_GZ_LEN);
  });
  server.on("/api/info", HTTP_GET, handleInfo);
  server.on("/api/login", HTTP_POST, handleLogin);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/settings", HTTP_GET, handleGetSettings);
  server.on("/api/rim", HTTP_POST, handleRim);
  server.on("/api/speed", HTTP_POST, handleSpeed);
  server.on("/api/ops", HTTP_POST, handleOps);
  server.on("/api/net", HTTP_POST, handleNet);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/read", HTTP_POST, []() { if (!guard()) return; readRequest = true; sendJson("{\"ok\":true}"); });
  server.on("/api/ota/check", HTTP_POST, handleOtaCheck);
  server.on("/api/ota/install", HTTP_POST, handleOtaInstall);
  server.on("/api/capture", HTTP_POST, handleCapture);
  server.on("/api/capture.csv", HTTP_GET, handleCaptureCsv);
  server.on("/api/mqtt", HTTP_POST, handleMqtt);
  server.on("/api/extras", HTTP_POST, handleExtras);
  server.on("/api/rides", HTTP_GET, handleRides);
  server.on("/api/ride.csv", HTTP_GET, handleRideCsv);
  server.on("/api/rides/demo", HTTP_POST, []() {
    if (!guard()) return;
    if (motorAlive()) return sendErr("Testfahrt nur ohne Motor (am Schreibtisch)");
    rides::demoUntil = millis() + 120000; logf("Testfahrt 2 min gestartet");
    sendJson("{\"ok\":true}");
  });
  server.on("/api/rides/resend", HTTP_POST, []() {
    if (!guard()) return;
    xSemaphoreTake(rides::mtx, portMAX_DELAY);
    for (uint8_t i = 0; i < rides::q.n; i++) rides::q.e[i].sent = 0;
    rides::saveQueue();
    xSemaphoreGive(rides::mtx);
    ha::forceUpload = true; logf("Alle Fahrten werden neu gesendet");
    sendJson("{\"ok\":true}");
  });
  server.on("/api/reboot", HTTP_POST, []() { if (!guard()) return; sendJson("{\"ok\":true}"); delay(300); ESP.restart(); });
  server.on("/api/factory", HTTP_POST, []() {
    if (!guard()) return;
    prefs.begin("gw", false); prefs.clear(); prefs.end();
    sendJson("{\"ok\":true}"); delay(300); ESP.restart();
  });
  server.on("/api/wifioff", HTTP_POST, []() { if (!guard()) return; sendJson("{\"ok\":true}"); wifiStopReq = true; });
  server.on("/update", HTTP_POST,
    []() {
      lastWebMs = millis();
      if (otaRejected) {
        server.send(400, "application/json", "{\"ok\":false,\"msg\":\"Nur im Stand und nur angemeldet mit Geraetepasswort\"}");
        return;
      }
      bool ok = !Update.hasError();
      server.send(ok ? 200 : 400, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"msg\":\"Firmware-Datei ungueltig\"}");
      if (ok) { logf("Update ok, Neustart"); delay(500); ESP.restart(); }
    },
    []() {
      HTTPUpload &u = server.upload();
      lastWebMs = millis();
      if (u.status == UPLOAD_FILE_START) {
        otaRejected = !hasPass(getCfg()) || !authed() || !safeToService() || updBusy.load();
        if (!otaRejected) { logf("Update aus Datei: %s", u.filename.c_str()); Update.begin(UPDATE_SIZE_UNKNOWN); }
      } else if (u.status == UPLOAD_FILE_WRITE) {
        if (!otaRejected) Update.write(u.buf, u.currentSize);
      } else if (u.status == UPLOAD_FILE_END) {
        if (!otaRejected) Update.end(true);
      } else if (u.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
      }
    });
  server.onNotFound([]() {
    // Captive Portal nur im Gateway-WLAN: alles auf die Startseite. Im Heim-WLAN normales 404.
    if (server.client().localIP() == WiFi.softAPIP()) {
      server.sendHeader("Location", "http://192.168.4.1/", true);
      server.send(302, "text/plain", "");
    } else server.send(404, "text/plain", "Nicht gefunden");
  });
}

// ============================ Setup ============================
static twai_handle_t startBus(int ctrl, gpio_num_t tx, gpio_num_t rx) {
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT_V2(ctrl, tx, rx, TWAI_MODE_NORMAL);
  g.tx_queue_len = 32;
  g.rx_queue_len = 64;
  g.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED | TWAI_ALERT_ERR_PASS | TWAI_ALERT_RX_QUEUE_FULL;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_250KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  twai_handle_t h = nullptr;
  if (twai_driver_install_v2(&g, &t, &f, &h) != ESP_OK || twai_start_v2(h) != ESP_OK) {
    setLed(255, 0, 0, 60);
    for (;;) delay(1000);
  }
  return h;
}

void setup() {
  pinMode(PIN_MODE, INPUT_PULLUP);
  cfgMtx = xSemaphoreCreateMutex();
  logMtx = xSemaphoreCreateMutex();
  updMtx = xSemaphoreCreateMutex();
  logQ   = xQueueCreate(32, sizeof(LogLine));
  replyQ = xQueueCreate(4, sizeof(ParamReply));
  loadSettings();
  WiFi.mode(WIFI_OFF);

  // idle_core_mask 1: hängt der Chip (eine Aufgabe lässt keine andere mehr laufen), gibt es nach
  // 3 s einen Neustart mit Absturzbericht statt eines stummen Hängers ohne WLAN.
  esp_task_wdt_config_t wdt = { .timeout_ms = WDT_TIMEOUT_MS, .idle_core_mask = 1, .trigger_panic = true };
  if (esp_task_wdt_reconfigure(&wdt) != ESP_OK) esp_task_wdt_init(&wdt);

  hMotor   = startBus(0, PIN_MOTOR_TX, PIN_MOTOR_RX);
  hDisplay = startBus(1, PIN_DISPLAY_TX, PIN_DISPLAY_RX);

  xTaskCreate(taskMotorToDisplay, "m2d", 4096, nullptr, 20, nullptr);
  xTaskCreate(taskDisplayToMotor, "d2m", 4096, nullptr, 20, nullptr);
  xTaskCreate(taskControl,        "ctl", 4096, nullptr, 10, nullptr);
  xTaskCreate(taskLog,            "log", 4096, nullptr, 2,  nullptr);

  setupRoutes();
  Settings s = getCfg();
  logf("Bafang-Gateway " FW_VERSION);
  logBootReason();
  if (!nvsOk.load()) logf("Einstellungsspeicher defekt: Standardwerte aktiv");
  if (rides::begin()) logf("Fahrtenbuch: %lu Fahrten, %.1f km, %u ungesendet", (unsigned long)rides::rideCount, rides::odoM / 1000.0f, rides::pending());
  else logf("Fahrtenbuch aus: %s", rides::err.c_str());
  xTaskCreate(rides::task, "rides", 6144, nullptr, 5, nullptr);
  xTaskCreate(ha::task,    "mqtt",  8192, nullptr, 3, nullptr);
  if (s.rimOk) logRec("Rad", legalRec(s)); else logf("Rad nicht eingerichtet: es wird nichts in den Motor geschrieben");
  if (s.bootLegal && s.webOpen && s.inputMode != 1) {
    s.webOpen = false; saveSettings(s); logf("Start: Original erzwungen");
  }
  if (s.apAtBoot || s.inputMode == 0 || !hasPass(s) || !s.rimOk) apRequest = true;
  else if (s.staSsid[0] && hasPass(s)) startWifiSta();      // nur Heim-WLAN: Uhrzeit, Senden, Home Assistant
}

// Arduino-Loop (niedrigste Priorität): nur WLAN und Webserver
void loop() {
  if (apRequest.exchange(false)) startWifi();
  if (wifiStopReq)    { wifiStopReq = false; delay(300); stopWifi(); }
  if (wifiRestartReq) { wifiRestartReq = false; delay(500); stopWifi(); startWifi(); }
  Settings s = getCfg();
  uint32_t now = millis();
  static bool wasAlive = false;                         // Motor eben aus: sofort nach dem Heim-WLAN suchen
  bool alive = motorAlive();
  if (wasAlive && !alive) staTryMs = now - 120001;
  wasAlive = alive;
  if (wifiActive.load()) {
    if (!staOnly) dns.processNextRequest();
    server.handleClient();
    bool staOk = WiFi.status() == WL_CONNECTED;
    // Selbstheilung: Heim-WLAN länger als 60 s weg, oder verbunden aber MQTT seit 3 min tot
    // -> Verbindung neu aufbauen (höchstens jede Minute). Das eigene Gateway-WLAN bleibt dabei an.
    static uint32_t healMs = 0, mqttDeadSince = 0;
    if (!staOnly && s.staSsid[0] && hasPass(s) && now - healMs > 60000) {
      bool mqttDead = s.mqttOn && s.mqttHost[0] && staOk && !ha::connected.load();
      if (!mqttDead) mqttDeadSince = 0; else if (!mqttDeadSince) mqttDeadSince = now;
      uint32_t lost = staLostMs.load();
      bool staGone = !staOk && now - staOkMs > 60000;
      if (staGone || (mqttDeadSince && now - mqttDeadSince > 180000)) {
        healMs = now; staHeals++; mqttDeadSince = 0;
        logf("Heim-WLAN %s, baue Verbindung neu auf", staGone ? "seit 60 s weg" : "verbunden, aber MQTT tot");
        WiFi.disconnect(false, false);
        delay(100);
        WiFi.begin(s.staSsid, s.staPass);
        (void)lost;
      }
    }
    if (staOk) {
      staOkMs = now;
      if (!sntpStarted) { configTime(0, 0, "pool.ntp.org", "time.cloudflare.com"); sntpStarted = true; }
    }
    if (s.apTimeoutMin) {                               // 0 = dauerhaft an
      if (!staOnly) {
        uint32_t t = millis(), idle = (t > lastWebMs) ? t - lastWebMs : 0, lim = s.apTimeoutMin * 60000UL;   // lastWebMs kann neuer sein als "now"
        bool noClient = WiFi.softAPgetStationNum() == 0;
        if ((noClient && idle > lim) || idle > max(lim, 30 * 60000UL)) apOffKeepSta();
      } else if (millis() - staOkMs > 120000 && !ha::uploading.load()) stopWifi();   // ausser Reichweite
    }
    delay(2);
  } else {
    // Ungesendete Fahrten: alle 2 min kurz nach dem Heim-WLAN suchen (nur im Stand)
    if (s.staSsid[0] && hasPass(s) && s.mqttOn && rides::pending() && now - staTryMs > 120000 && safeToService()) startWifiSta();
    delay(50);
  }
}
