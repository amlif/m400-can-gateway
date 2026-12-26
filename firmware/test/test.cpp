// Host-Test für rides.h: Flash und NVS liegen in Dateien, jeder Programmlauf = ein Start des Gateways.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <map>
#include <vector>
#include <atomic>
#include <algorithm>
#include <type_traits>
#include "esp_partition.h"
using std::min; using std::max;
#ifndef FLASHKB
#define FLASHKB 512
#endif
uint32_t g_flashSize = FLASHKB * 1024; uint8_t g_flash[FLASHKB * 1024]; int g_erases = 0, g_writeErr = 0;
static uint32_t nowMs = 0; static uint32_t millis() { return nowMs; }
static void delay(uint32_t) {}
static int logLines = 0;
static void logf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); if (getenv("V")) { vprintf(fmt, ap); printf("\n"); } va_end(ap); logLines++; }
// --- String ---
struct String { std::string s;
  String() {} String(const char *c) : s(c) {} String(const std::string &x) : s(x) {}
  template <typename T, typename std::enable_if<std::is_integral<T>::value, int>::type = 0> String(T v) : s(std::to_string(v)) {}
  String(double v, int d) { char b[48]; snprintf(b, sizeof b, "%.*f", d, v); s = b; }
  String(float v, int d) : String((double)v, d) {}
  unsigned length() const { return s.size(); } const char *c_str() const { return s.c_str(); }
  String substring(unsigned a, unsigned b) const { return String(s.substr(a, b - a)); }
  String substring(unsigned a) const { return String(s.substr(a)); }
  void reserve(unsigned) {} String &operator+=(const String &o) { s += o.s; return *this; } String &operator+=(const char *o) { s += o; return *this; } String &operator+=(char c) { s += c; return *this; }
  bool operator==(const char *o) const { return s == o; }
};
static String operator+(const String &a, const String &b) { return String(a.s + b.s); }
static String operator+(const String &a, const char *b) { return String(a.s + b); }
static String operator+(const char *a, const String &b) { return String(std::string(a) + b.s); }
// --- FreeRTOS / Arduino ---
typedef void *SemaphoreHandle_t; static SemaphoreHandle_t xSemaphoreCreateMutex() { return (void *)1; }
static int xSemaphoreTake(SemaphoreHandle_t, int) { return 1; } static int xSemaphoreGive(SemaphoreHandle_t) { return 1; }
#define portMAX_DELAY 0
static void vTaskDelay(int) {} static int pdMS_TO_TICKS(int x) { return x; }
#define OUTPUT 1
#define HIGH 1
#define LOW 0
#define SERIAL_8N1 0
static void pinMode(int, int) {} static void digitalWrite(int, int) {}
struct { void begin(int, int, int, int) {} int available() { return 0; } int read() { return -1; } } Serial1;
// --- Preferences (Datei) ---
static std::map<std::string, std::vector<uint8_t>> nvs;
static void nvsLoad() { nvs.clear(); FILE *f = fopen("nvs.bin", "rb"); if (!f) return; uint32_t kl, vl; while (fread(&kl, 4, 1, f) == 1) { std::string k(kl, 0); fread(&k[0], 1, kl, f); fread(&vl, 4, 1, f); std::vector<uint8_t> v(vl); if (vl) fread(v.data(), 1, vl, f); nvs[k] = v; } fclose(f); }
static void nvsSave() { FILE *f = fopen("nvs.bin", "wb"); for (auto &kv : nvs) { uint32_t kl = kv.first.size(), vl = kv.second.size(); fwrite(&kl, 4, 1, f); fwrite(kv.first.data(), 1, kl, f); fwrite(&vl, 4, 1, f); if (vl) fwrite(kv.second.data(), 1, vl, f); } fclose(f); }
struct Preferences { std::string ns;
  bool begin(const char *n, bool) { ns = n; return true; }
  template <typename T> void put(const char *k, T v) { auto &x = nvs[ns + "/" + k]; x.assign((uint8_t *)&v, (uint8_t *)&v + sizeof v); nvsSave(); }
  template <typename T> T get(const char *k, T d) { auto it = nvs.find(ns + "/" + k); if (it == nvs.end() || it->second.size() != sizeof(T)) return d; T v; memcpy(&v, it->second.data(), sizeof v); return v; }
  void putUInt(const char *k, uint32_t v) { put(k, v); } uint32_t getUInt(const char *k, uint32_t d) { return get(k, d); }
  void putUShort(const char *k, uint16_t v) { put(k, v); } uint16_t getUShort(const char *k, uint16_t d) { return get(k, d); }
  void putFloat(const char *k, float v) { put(k, v); } float getFloat(const char *k, float d) { return get(k, d); }
  void putBytes(const char *k, const void *p, size_t n) { auto &x = nvs[ns + "/" + k]; x.assign((const uint8_t *)p, (const uint8_t *)p + n); nvsSave(); }
  size_t getBytesLength(const char *k) { auto it = nvs.find(ns + "/" + k); return it == nvs.end() ? 0 : it->second.size(); }
  void getBytes(const char *k, void *p, size_t n) { memcpy(p, nvs[ns + "/" + k].data(), n); }
};
// --- Gateway-Umgebung ---
struct Settings { bool logOn = true; int8_t gpsRx = -1, holdPin = -1; uint16_t holdSec = 120; uint8_t heatC = 0; };
static Settings g_cfg; static Settings getCfg() { return g_cfg; }
struct Live { std::atomic<uint16_t> speed{0xFFFF}, current{0}, voltage{0}, trip{0}, range{0xFFFF}, torque{0}; std::atomic<uint8_t> batt{0}, cadence{0}, temp{0}, mtemp{0xFF}; };
static Live live; static std::atomic<uint32_t> lastSpeedMs{0};
static bool g_motor = false; static float g_factor = 1.0f;
static bool motorAlive() { return g_motor; }
static float scaleFactor() { return g_factor; }
static std::atomic<bool> heatLock{false};
struct PtRec { uint16_t t, speedC, cur, volt, torque; uint8_t cad, batt, mt, ct; };
static std::vector<PtRec> g_truth;
#define RIDES_TEST_HOOK(p) g_truth.push_back(PtRec{p.t, p.speedC, p.cur, p.volt, p.torque, p.cad, p.batt, p.mt, p.ct})
#include "../BafangGateway/rides.h"

// ---------- Simulation ----------
static void loadFlash() { FILE *f = fopen("flash.bin", "rb"); if (f) { fread(g_flash, 1, g_flashSize, f); fclose(f); } else memset(g_flash, 0xFF, g_flashSize); }
static void saveFlash() { FILE *f = fopen("flash.bin", "wb"); fwrite(g_flash, 1, g_flashSize, f); fclose(f); }
static bool g_real = false;              // realistische, schwankende Werte
static uint32_t g_rng = 12345;
static float rnd() { g_rng = g_rng * 1103515245u + 12345u; return ((g_rng >> 8) & 0xFFFF) / 65535.0f; }   // 0..1
static float rs = 20, rc = 8, rk = 75, rq = 180; static uint32_t realSec = 0;
static void step(float kmh, int ms) {   // ms Millisekunden fahren, tick alle 200 ms
  for (int t = 0; t < ms; t += 200) {
    nowMs += 200;
    if (g_motor && !g_real) { live.speed = uint16_t(kmh * 100 / g_factor); lastSpeedMs = nowMs; live.current = 800; live.voltage = 3600; live.batt = 80; live.mtemp = 40 + 50; live.temp = 40 + 30; live.cadence = kmh > 1 ? 70 : 0; }
    if (g_motor && g_real) {
      if (nowMs % 1000 == 0) {             // jede Sekunde neue Werte (Motor sendet ähnlich oft)
        realSec++;
        bool stop = kmh < 1;
        rs += (rnd() - 0.5f) * 2.4f; if (rs < 12) rs = 12; if (rs > 27) rs = 27;
        rc += (rnd() - 0.5f) * 3.0f; if (rc < 0.5f) rc = 0.5f; if (rc > 16) rc = 16;
        rk += (rnd() - 0.5f) * 10; if (rk < 50) rk = 50; if (rk > 95) rk = 95;
        rq += (rnd() - 0.5f) * 80; if (rq < 0) rq = 0; if (rq > 600) rq = 600;
        float sp = stop ? 0 : rs, cu = stop ? 0.2f : rc;
        live.speed = uint16_t(sp * 100 / g_factor + rnd() * 9); live.current = uint16_t(cu * 100 + rnd() * 9);
        int b = 85 - int(realSec / 90); live.batt = uint8_t(b < 5 ? 5 : b);
        live.voltage = uint16_t(4100 - (85 - live.batt.load()) * 6 - cu * 18 + rnd() * 5);
        live.cadence = stop ? 0 : uint8_t(rk); live.torque = stop ? 0 : uint16_t(rq);
        live.mtemp = uint8_t(40 + 30 + min<uint32_t>(realSec / 120, 40)); live.temp = uint8_t(40 + 25 + min<uint32_t>(realSec / 200, 25));
      }
      lastSpeedMs = nowMs;
    }
    rides::tick(g_cfg);
  }
}
static void boot() { loadFlash(); nvsLoad(); nowMs = 1000; if (!rides::begin()) { printf("BEGIN FEHLER %s\n", rides::err.c_str()); exit(2); } }
static void powerOff() { saveFlash(); }   // Strom weg: RAM-Puffer ist verloren
static int countSamples(const rides::QEnt &e) {
  rides::Dec d; bool ok = rides::forEachRec(e.startAbs, e.s.seg, [&](const uint8_t *x) { rides::decodeRec(x, d, [](const rides::Pt &) {}); return true; });
  return ok ? int(d.n) : -1;
}
// Liest die letzte Fahrt zurück und vergleicht jeden Messpunkt mit dem, was geschrieben wurde
static bool g_fail = false;
static void verifyLast() {
  if (!rides::q.n) { printf("PRUEFUNG: keine Fahrt\n"); return; }
  auto &e = rides::q.e[rides::q.n - 1];
  std::vector<PtRec> got; int full = 0, pair = 0, other = 0;
  rides::Dec d;
  rides::forEachRec(e.startAbs, e.s.seg, [&](const uint8_t *x) {
    if (x && x[0] == rides::T_SAMPLE) full++; else if (x && x[0] == rides::T_PAIR) pair++; else other++;
    rides::decodeRec(x, d, [&](const rides::Pt &p) { got.push_back(PtRec{p.t, p.speedC, p.cur, p.volt, p.torque, p.cad, p.batt, p.mt, p.ct}); });
    return true; });
  size_t bad = 0;
  if (got.size() != g_truth.size()) bad = 1;
  for (size_t i = 0; i < got.size() && i < g_truth.size(); i++) if (memcmp(&got[i], &g_truth[i], sizeof(PtRec))) { if (!bad) printf("  erster Fehler bei Punkt %zu\n", i); bad++; }
  if (bad) g_fail = true;
  printf("PRUEFUNG: geschrieben %zu, gelesen %zu, abweichend %zu | Datensaetze: voll %d, doppelt %d, sonstige %d | %.1f Byte je Messpunkt\n",
         g_truth.size(), got.size(), bad, full, pair, other, got.size() ? (full + pair) * 16.0 / got.size() : 0.0);
}
static void expect(bool ok, const char *what) { printf("%s: %s\n", ok ? "ok" : "FEHLER", what); if (!ok) g_fail = true; }
static void report(const char *tag) {
  printf("[%s] Fahrten=%u odo=%.2f km Warteschlange=%u ungesendet=%u Speicher=%.0f%% oldSeq=%u wSeq=%u erases=%d writeErr=%d\n", tag, rides::rideCount, rides::odoM / 1000.0, rides::q.n, rides::pending(), rides::storePct(), rides::oldSeq, rides::wSeq, g_erases, g_writeErr);
  for (int i = 0; i < rides::q.n; i++) { auto &e = rides::q.e[i]; printf("   Fahrt %u: %.3f km (Schnell %.3f) %u s, vmax %.1f, Messpunkte %d\n", e.s.seg, e.s.distM / 1000.0, e.s.distFastM / 1000.0, e.s.durS, e.s.vmaxOrig / 100.0, countSamples(e)); }
}
int main(int argc, char **argv) {
  std::string sc = argc > 1 ? argv[1] : "";
  boot();
  if (sc == "ride10") {                       // 10 min mit 20 km/h, anhalten, Strom aus (Rad schaltet ab)
    g_motor = true; step(0, 5000); step(20, 600000); step(0, 6000); g_motor = false; powerOff();
  } else if (sc == "cut") {                   // Strom weg MITTEN in der Fahrt (schlimmster Fall)
    g_motor = true; step(0, 5000); step(25, 95000); powerOff();
  } else if (sc == "fast") {                  // 5 min Original 22, 5 min Schnell (Motor kleiner Umfang) 35, Ende
    g_motor = true; step(0, 5000); step(22, 300000); g_factor = 1.6f; step(35, 300000); g_factor = 1.0f; step(0, 6000); g_motor = false; powerOff();
  } else if (sc == "long") {                  // 70 min mit Ampelstopps alle 10 min
    g_motor = true; step(0, 5000); for (int i = 0; i < 7; i++) { step(24, 600000); step(0, 20000); } g_motor = false; powerOff();
  } else if (sc == "desk") {                  // USB-Strom, Motor geht aus, Gateway läuft weiter
    g_motor = true; step(0, 5000); step(18, 120000); step(0, 3000); g_motor = false; step(0, 65000); powerOff();
  } else if (sc == "short") {                 // 30 m Rangieren: keine Fahrt
    g_motor = true; step(0, 5000); step(5, 20000); step(0, 5000); g_motor = false; powerOff();
  } else if (sc == "real") {                  // realistische Fahrt 60 min mit 3 Ampelstopps, danach Prüfung
    g_real = true; g_motor = true; step(0, 5000); for (int i = 0; i < 3; i++) { step(20, 1170000); step(0, 30000); } step(0, 3000); g_motor = false; step(0, 65000);
    verifyLast(); powerOff();
  } else if (sc == "reallong") {              // wie real, ohne Prüfung (für Kapazität)
    g_rng = 777 + rides::bootId; g_real = true; g_motor = true; step(0, 5000); for (int i = 0; i < 3; i++) { step(20, 1170000); step(0, 30000); } step(0, 3000); g_motor = false; powerOff();
  } else if (sc == "home") {                  // Ampel 25 s, heim, Stand im Heimnetz: Fahrt endet nach 30 s, nicht vorher
    g_motor = true; step(0, 5000); step(20, 120000); step(0, 25000); step(20, 120000); rides::homeLink = true;
    step(0, 29000); expect(rides::pending() == 0, "nach 29 s noch offen"); step(0, 3000); expect(rides::pending() == 1, "nach 32 s fertig");
    step(0, 60000); g_motor = false; powerOff(); expect(rides::q.n == 1, "genau eine Fahrt");
  } else if (sc == "homeagain") {             // zu Hause 1 min Stand, dann noch eine Fahrt
    g_motor = true; rides::homeLink = true; step(0, 5000); step(20, 60000); step(0, 60000); step(20, 60000); step(0, 40000); g_motor = false; powerOff();
    expect(rides::q.n == 2, "zwei getrennte Fahrten");
  } else if (sc == "away") {                  // 10 min Stand ohne Heimnetz: bleibt eine Fahrt
    g_motor = true; step(0, 5000); step(20, 60000); step(0, 600000); expect(rides::pending() == 0, "Halt unterwegs teilt nicht"); step(20, 60000); step(0, 6000); g_motor = false; powerOff();
  } else if (sc == "one") {                   // Neustart: genau eine Fahrt vorhanden
    expect(rides::q.n == 1, "nach Neustart genau eine Fahrt");
  } else if (sc == "upload") {               // alles als gesendet markieren
    for (int i = 0; i < rides::q.n; i++) rides::q.e[i].sent = 1; rides::saveQueue(); powerOff();
  }
  report(sc.c_str());
  if (g_fail) { printf("FEHLER: Test nicht bestanden\n"); return 1; }
  return 0;
}
