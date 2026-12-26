// rides.h – Fahrtenbuch des Bafang-Gateways
// ---------------------------------------------------------------------------
// Messpunkte liegen in einem eigenen Flash-Bereich (Partition "rides", Ringspeicher
// aus 4-KB-Sektoren mit 16-Byte-Datensätzen). Die Zusammenfassung jeder Fahrt liegt
// zusätzlich im NVS (Warteschlange der letzten 24 Fahrten), damit sie nie verloren
// geht, auch wenn der Ring ältere Messpunkte überschreibt.
//
// Regeln (siehe Konzept):
//  - Gesichert wird beim Anhalten (Tempo 0 seit 2 s), Messpunkte spätestens alle 30 s,
//    die Zusammenfassung während der Fahrt jede Minute.
//    Das Rad schaltet sich nur im Stillstand selbst ab, dann ist nichts mehr offen.
//  - Sektoren werden nur im Stand gelöscht (Löschen hält die CPU ~40 ms an).
//    Unterwegs wird nur in vorab gelöschte Sektoren geschrieben.
//  - Modus Schnell: keine Messpunkte, keine Ortung, kein Höchsttempo. Nur echte
//    Summen (Strecke, Zeit, Energie, Akku, Temperaturen). Werte werden nie verfälscht.
//  - Ein Abschnitt (Segment) = eine Einschaltung mit Motor. Ohne Uhrzeit (kein
//    Heim-WLAN, kein GPS) bleibt die Startzeit 0; das Archiv setzt Touren zusammen.
#pragma once
#include "esp_partition.h"
#include <time.h>
#include <sys/time.h>

namespace rides {

// ---------- Datensatz-Typen (Byte 0), Byte 15 = CRC8 ----------
// T_SAMPLE = voller Messpunkt, T_PAIR = zwei Messpunkte als Änderung zum jeweils vorigen
// (verlustfrei, 7 Byte je Punkt). Passt eine Änderung nicht oder ändert sich Akku/Temperatur,
// folgt ein voller Messpunkt; spätestens jeder KEY_EVERY-te Punkt ist ein voller.
constexpr uint8_t T_SECTOR = 0xA1, T_SEG = 0xB1, T_SAMPLE = 0xC1, T_GPS = 0xC2, T_PAIR = 0xC3, T_SUM = 0xD0;  // T_SUM..T_SUM+4
constexpr uint16_t KEY_EVERY = 60;
constexpr uint32_t SECT = 4096, REC = 16, PER_SECT = SECT / REC;
constexpr uint8_t  SUM_PARTS = 5;                    // 5 × 14 Byte Nutzlast
constexpr uint32_t ERASE_AHEAD = 16;                 // vorab gelöschte Sektoren (≈ 68 min bei 1 Hz)
constexpr uint32_t BUF_MAX = 1024;                   // RAM-Puffer, falls unterwegs kein Sektor frei ist
constexpr uint32_t HOME_END_MS = 30000;              // so lange Stillstand im Heimnetz beendet die Fahrt (seit 3.1.1)
constexpr uint32_t MIN_SEG_M = 100;                  // kürzere Abschnitte gelten nicht als Fahrt
constexpr uint8_t  QN = 24;                          // Zusammenfassungen im NVS

// Flags der Zusammenfassung
enum : uint16_t { F_DEMO = 1, F_ENDED = 2, F_GPS = 4, F_FAST = 8, F_HEAT = 16, F_DROPPED = 32 };

struct __attribute__((packed)) Sum {
  uint32_t seg;            // fortlaufende Nummer
  uint16_t boot;           // Startzähler des Gateways
  uint32_t tStart, tEnd;   // Unix-Zeit, 0 = unbekannt
  uint32_t durS;           // Zeit mit Motor
  uint32_t movS;           // Zeit in Bewegung
  uint32_t movOrigS;       // davon im Modus Original
  uint32_t distM;          // Strecke gesamt
  uint32_t distFastM;      // davon im Modus Schnell
  uint32_t distOrigM;      // davon im Modus Original
  uint32_t eCWh;           // Energie in 0,01 Wh
  uint16_t vmaxOrig;       // Höchsttempo nur im Modus Original, 0,01 km/h
  uint8_t  battA, battB;   // Akku Anfang/Ende in %
  uint8_t  mtMax, ctMax;   // Temperaturen roh (°C + 40), 0 = unbekannt
  uint32_t cadSum, cadS;   // Summe Trittfrequenz und Sekunden mit Treten
  uint16_t flags;
  uint8_t  crc;
};
static_assert(sizeof(Sum) <= SUM_PARTS * 14, "Sum zu gross");

struct __attribute__((packed)) QEnt { Sum s; uint32_t startAbs; uint8_t sent; };
struct __attribute__((packed)) Queue { uint8_t n; QEnt e[QN]; };

// ---------- Zustand ----------
static const esp_partition_t *part = nullptr;
static uint32_t nSect = 0;
static uint32_t wSect = 0, wRec = 0, wSeq = 0;       // Schreibposition
static uint32_t baseSeq = 0, baseIdx = 0;            // Abbildung Sektor-Folgenummer -> Index
static uint32_t oldSeq = 1;                          // ältester gültiger Sektor
static uint32_t erasedAhead = 0;                     // nachweislich leere Sektoren hinter wSect
static uint32_t eraseMax = ERASE_AHEAD;              // bei kleinem Speicher weniger vorhalten
static bool sparse = false;                          // kleiner Speicher: Messpunkte nur bei Änderung, sonst alle 5 s
static uint8_t  buf[BUF_MAX][REC];
static uint32_t bufN = 0;
static uint32_t dropped = 0;
static SemaphoreHandle_t mtx = nullptr;              // schützt Flash-Zugriff + Warteschlange
static Preferences rp;                               // eigener NVS-Bereich "rides"
static Queue q;                                      // Kopie der NVS-Warteschlange
static bool ready = false;
static String err;

// Summen und Lernwerte (NVS)
static uint32_t odoM = 0, eTotCWh = 0, rideCount = 0, segNext = 1;
static uint16_t bootId = 0;
static float whPerKm = 0, whPerPct = 0;              // gelernt, 0 = noch unbekannt

// Laufender Abschnitt
static bool inSeg = false;
static Sum cur;
static uint32_t curStartAbs = 0, segStartMs = 0, lastSumWriteMs = 0, lastFlushMs = 0;
static uint32_t stillSinceMs = 0, lastMoveMs = 0, lastSampleMs = 0, deadSinceMs = 0;
static float distAcc = 0, distFastAcc = 0, eAcc = 0; // Meter / Wh mit Nachkommastellen
struct LastRec { uint16_t speedC = 0, cur = 0; uint8_t cad = 0; bool moving = false; uint32_t atMs = 0; };
static LastRec lastRec;               // zuletzt gespeicherter Messpunkt (sparsamer Modus)

// ---------- Messpunkte packen ----------
struct Pt { uint16_t t, speedC, cur, volt, torque; uint8_t cad, batt, mt, ct; };
struct Enc { bool have = false; Pt prev{}; uint16_t sinceKey = 0; bool half = false; uint8_t h[7]; };
static Enc enc;

// Bitweise in 7 Byte (56 Bit): dt 4, dSpeed 10, dCur 11, dVolt 9, dCad 7, dTorque 10 = 51 Bit
struct BitW { uint8_t *d; uint32_t pos = 0; void put(uint32_t v, int n) { for (int i = 0; i < n; i++, pos++) if (v & (1u << i)) d[pos >> 3] |= uint8_t(1u << (pos & 7)); } };
struct BitR { const uint8_t *d; uint32_t pos = 0; uint32_t get(int n) { uint32_t v = 0; for (int i = 0; i < n; i++, pos++) if (d[pos >> 3] & (1u << (pos & 7))) v |= 1u << i; return v; }
              int32_t sget(int n) { uint32_t v = get(n); return (v & (1u << (n - 1))) ? int32_t(v) - int32_t(1u << n) : int32_t(v); } };
static bool fitS(int32_t v, int n) { return v >= -(1 << (n - 1)) && v < (1 << (n - 1)); }
static bool encDelta(const Pt &a, const Pt &b, uint8_t *out) {      // b relativ zu a
  int32_t dt = int32_t(b.t) - int32_t(a.t), ds = int32_t(b.speedC) - a.speedC, dc = int32_t(b.cur) - a.cur,
          dv = int32_t(b.volt) - a.volt, dk = int32_t(b.cad) - a.cad, dq = int32_t(b.torque) - a.torque;
  if (dt < 1 || dt > 15 || b.batt != a.batt || b.mt != a.mt || b.ct != a.ct) return false;
  if (!fitS(ds, 10) || !fitS(dc, 11) || !fitS(dv, 9) || !fitS(dk, 7) || !fitS(dq, 10)) return false;
  memset(out, 0, 7); BitW w{out};
  w.put(dt, 4); w.put(uint32_t(ds), 10); w.put(uint32_t(dc), 11); w.put(uint32_t(dv), 9); w.put(uint32_t(dk), 7); w.put(uint32_t(dq), 10);
  return true;
}
static bool decDelta(const Pt &a, const uint8_t *in, Pt &b) {       // false = leerer Platz
  BitR r{in}; uint32_t dt = r.get(4); if (!dt) return false;
  b = a; b.t = uint16_t(a.t + dt); b.speedC = uint16_t(a.speedC + r.sget(10)); b.cur = uint16_t(a.cur + r.sget(11));
  b.volt = uint16_t(a.volt + r.sget(9)); b.cad = uint8_t(a.cad + r.sget(7)); b.torque = uint16_t(a.torque + r.sget(10));
  return true;
}
static std::atomic<bool> heatEvent{false};
static std::atomic<uint32_t> demoUntil{0};
static std::atomic<bool> homeLink{false};            // Heimnetz + MQTT verbunden (setzt der MQTT-Task)
static std::atomic<bool> finishedEvent{false};       // für MQTT: neue Fahrt fertig

// GPS
struct Gps { bool fix = false; int32_t lat = 0, lon = 0; int16_t alt = 0; uint8_t sats = 0, hdop = 0; uint32_t atMs = 0; };
static Gps gps;
static bool gpsStarted = false;

// Nachlauf
static bool holdActive = false, holdReleased = false, hadMotor = false;
static uint32_t holdDeadMs = 0;

static uint8_t crc8(const uint8_t *d, int n) {
  uint8_t c = 0;
  for (int i = 0; i < n; i++) { c ^= d[i]; for (int b = 0; b < 8; b++) c = (c & 0x80) ? uint8_t((c << 1) ^ 0x07) : uint8_t(c << 1); }
  return c;
}
static bool recValid(const uint8_t *r) { return r[0] != 0xFF && crc8(r, 15) == r[15]; }
static bool recBlank(const uint8_t *r) { for (int i = 0; i < 16; i++) if (r[i] != 0xFF) return false; return true; }
static void put32(uint8_t *d, uint32_t v) { memcpy(d, &v, 4); }
static uint32_t get32(const uint8_t *d) { uint32_t v; memcpy(&v, d, 4); return v; }
static void put16(uint8_t *d, uint16_t v) { memcpy(d, &v, 2); }
static uint16_t get16(const uint8_t *d) { uint16_t v; memcpy(&v, d, 2); return v; }

static uint32_t idxOfSeq(uint32_t seq) {
  int64_t d = (int64_t)baseIdx + (int64_t)seq - (int64_t)baseSeq;
  d %= (int64_t)nSect; if (d < 0) d += nSect;
  return uint32_t(d);
}
static uint32_t absNow() { return wSeq * PER_SECT + wRec + bufN; }  // Position des nächsten Datensatzes (inkl. Puffer)
static uint32_t oldestAbs() { return oldSeq * PER_SECT; }

static bool timeValid() { return time(nullptr) > 1700000000; }

// ---------- Flash ----------
static bool sectorBlank(uint32_t idx) {
  static uint8_t tmp[512];
  for (uint32_t o = 0; o < SECT; o += sizeof(tmp)) {
    if (esp_partition_read(part, idx * SECT + o, tmp, sizeof(tmp)) != ESP_OK) return false;
    for (uint32_t i = 0; i < sizeof(tmp); i++) if (tmp[i] != 0xFF) return false;
  }
  return true;
}

// Sorgt im Stand dafür, dass genug Sektoren vorab gelöscht sind. Höchstens einen pro Aufruf.
static void eraseAheadStep() {
  if (!ready || erasedAhead >= eraseMax || erasedAhead + 1 >= nSect) return;
  uint32_t idx = (wSect + 1 + erasedAhead) % nSect;
  uint32_t seqThere = wSeq + 1 + erasedAhead;        // Folgenummer, die dieser Sektor bekommen wird
  if (!sectorBlank(idx)) {
    if (esp_partition_erase_range(part, idx * SECT, SECT) != ESP_OK) { err = "Loeschen fehlgeschlagen"; return; }
  }
  // Der Sektor hielt die Folgenummer seqThere - nSect: alles bis dahin ist weg
  if (seqThere >= nSect && oldSeq <= seqThere - nSect) oldSeq = seqThere - nSect + 1;
  erasedAhead++;
}

static void mkRec(uint8_t *r, uint8_t type) { memset(r, 0, REC); r[0] = type; }
static void sealRec(uint8_t *r) { r[15] = crc8(r, 15); }

// Wechselt in den nächsten (vorab gelöschten) Sektor und schreibt dessen Kopf
static bool nextSector() {
  if (erasedAhead == 0) return false;
  wSect = (wSect + 1) % nSect; wSeq++; wRec = 0; erasedAhead--;
  if (wSeq == 1) { baseSeq = 1; baseIdx = wSect; }
  uint8_t r[REC]; mkRec(r, T_SECTOR); put32(r + 1, wSeq); sealRec(r);
  if (esp_partition_write(part, wSect * SECT, r, REC) != ESP_OK) { err = "Schreiben fehlgeschlagen"; return false; }
  wRec = 1;
  return true;
}

// Schreibt den RAM-Puffer, so weit freie Sektoren da sind
static void flush() {
  if (!ready || !bufN) return;
  uint32_t done = 0;
  while (done < bufN) {
    if (wRec >= PER_SECT && !nextSector()) break;
    uint32_t room = PER_SECT - wRec, n = min(room, bufN - done);
    if (esp_partition_write(part, wSect * SECT + wRec * REC, buf[done], n * REC) != ESP_OK) { err = "Schreiben fehlgeschlagen"; break; }
    wRec += n; done += n;
  }
  if (done) { memmove(buf, buf[done], (bufN - done) * REC); bufN -= done; }
  lastFlushMs = millis();
}

static void push(const uint8_t *r) {
  if (bufN >= BUF_MAX) { dropped++; cur.flags |= F_DROPPED; return; }
  memcpy(buf[bufN++], r, REC);
}

static void encFlushHalf() {                         // offenen halben Doppel-Datensatz schreiben
  if (!enc.half) return;
  uint8_t r[REC]; mkRec(r, T_PAIR); memcpy(r + 1, enc.h, 7); sealRec(r); push(r);   // zweiter Platz leer (dt 0)
  enc.half = false;
}
static void encSample(const Pt &p) {
#ifdef RIDES_TEST_HOOK
  RIDES_TEST_HOOK(p);
#endif
  uint8_t d[7];
  if (enc.have && enc.sinceKey < KEY_EVERY && encDelta(enc.prev, p, d)) {
    if (!enc.half) { memcpy(enc.h, d, 7); enc.half = true; }
    else { uint8_t r[REC]; mkRec(r, T_PAIR); memcpy(r + 1, enc.h, 7); memcpy(r + 8, d, 7); sealRec(r); push(r); enc.half = false; }
    enc.sinceKey++;
  } else {
    encFlushHalf();
    uint8_t r[REC]; mkRec(r, T_SAMPLE);
    put16(r + 1, p.t); put16(r + 3, p.speedC); put16(r + 5, p.cur); put16(r + 7, p.volt);
    r[9] = p.cad; r[10] = p.batt; r[11] = p.mt; r[12] = p.ct; put16(r + 13, p.torque);
    sealRec(r); push(r);
    enc.sinceKey = 0; enc.have = true;
  }
  enc.prev = p;
}

static void writeSum(const Sum &s) {
  Sum t = s; t.crc = crc8((const uint8_t *)&t, sizeof(Sum) - 1);
  uint8_t raw[SUM_PARTS * 14] = {0}; memcpy(raw, &t, sizeof(Sum));
  for (uint8_t i = 0; i < SUM_PARTS; i++) { uint8_t r[REC]; mkRec(r, T_SUM + i); memcpy(r + 1, raw + 14 * i, 14); sealRec(r); push(r); }
  lastSumWriteMs = millis();
}

// ---------- NVS ----------
static void saveQueue() { rp.putBytes("q", &q, sizeof(q)); }
static void saveTotals() {
  rp.putUInt("odo", odoM); rp.putUInt("ecwh", eTotCWh); rp.putUInt("rides", rideCount);
  rp.putFloat("whkm", whPerKm); rp.putFloat("whpct", whPerPct);
}

static void enqueue(const Sum &s, uint32_t startAbs) {
  if (q.n == QN) { memmove(&q.e[0], &q.e[1], sizeof(QEnt) * (QN - 1)); q.n--; }
  q.e[q.n].s = s; q.e[q.n].startAbs = startAbs; q.e[q.n].sent = 0; q.n++;
  saveQueue();
}

// Lernwerte und Gesamtsummen nach einer fertigen Fahrt
static void learn(const Sum &s) {
  if (s.flags & F_DEMO) return;
  odoM += s.distM; eTotCWh += s.eCWh; rideCount++;
  float km = s.distM / 1000.0f, wh = s.eCWh / 100.0f;
  if (km >= 2.0f && wh > 1.0f) whPerKm = whPerKm > 0 ? whPerKm * 0.7f + (wh / km) * 0.3f : wh / km;
  if (s.battA > s.battB && s.battA - s.battB >= 3) {
    float wpp = wh / float(s.battA - s.battB);
    whPerPct = whPerPct > 0 ? whPerPct * 0.7f + wpp * 0.3f : wpp;
  }
  saveTotals();
}

static void fixTimes(Sum &s, uint32_t startMs, bool ending) {
  if (!timeValid()) return;
  uint32_t now = time(nullptr);
  if (!s.tStart) s.tStart = now - (millis() - startMs) / 1000;
  if (ending) { s.tEnd = now; s.flags |= F_ENDED; }
}

// Abschnitt abschließen (im selben Start, z. B. Motor 60 s weg oder Nachlauf)
static void finishSeg(const char *why) {
  if (!inSeg) return;
  fixTimes(cur, segStartMs, true);
  encFlushHalf(); writeSum(cur); flush();
  inSeg = false;
  bool isRide = cur.distM >= MIN_SEG_M || (cur.flags & F_DEMO);
  rp.putUInt("fin", cur.seg);
  if (isRide) {
    enqueue(cur, curStartAbs); learn(cur); finishedEvent = true;
    logf("Fahrt %lu beendet (%s): %.2f km, %.1f Wh", (unsigned long)cur.seg, why, cur.distM / 1000.0f, cur.eCWh / 100.0f);
  } else logf("Abschnitt %lu ohne Fahrt verworfen", (unsigned long)cur.seg);
}

// ---------- Start: Ring durchsuchen, letzte Fahrt aus dem vorigen Start übernehmen ----------
static void scanAtBoot() {
  uint8_t r[REC];
  bool any = false; uint32_t newSeq = 0, newIdx = 0, minSeq = 0xFFFFFFFF;
  for (uint32_t i = 0; i < nSect; i++) {
    if (esp_partition_read(part, i * SECT, r, REC) != ESP_OK) continue;
    if (r[0] == T_SECTOR && recValid(r)) {
      uint32_t s = get32(r + 1);
      if (!any || s > newSeq) { newSeq = s; newIdx = i; }
      if (s < minSeq) minSeq = s;
      any = true;
    }
  }
  if (!any) {                                   // leerer Speicher: nächster Sektor wird Nr. 1 an Index 0
    wSect = nSect - 1; wSeq = 0; wRec = PER_SECT; baseSeq = 1; baseIdx = 0; oldSeq = 1;
    erasedAhead = 0;
    return;
  }
  baseSeq = newSeq; baseIdx = newIdx; wSeq = newSeq; wSect = newIdx;
  oldSeq = (newSeq >= nSect) ? max(minSeq, newSeq - nSect + 1) : minSeq;
  // Schreibposition im neuesten Sektor
  wRec = PER_SECT;
  for (uint32_t k = 1; k < PER_SECT; k++) {
    esp_partition_read(part, wSect * SECT + k * REC, r, REC);
    if (recBlank(r)) { wRec = k; break; }
  }
  // Letzten Abschnitt samt neuester Zusammenfassung finden (Ring von alt nach neu)
  uint32_t lastSeg = 0, lastSegAbs = 0; Sum best; bool haveBest = false;
  uint8_t sumRaw[SUM_PARTS * 14] = {0}; uint8_t partsSeen = 0;
  static uint8_t sec[SECT];
  // Bei großem Speicher nicht alles lesen: rückwärts den Sektor mit dem letzten Abschnittsbeginn suchen
  uint32_t from = oldSeq;
  for (uint32_t seq = wSeq; seq >= oldSeq && seq > 0; seq--) {
    if (esp_partition_read(part, idxOfSeq(seq) * SECT, sec, SECT) != ESP_OK) continue;
    bool hasSeg = false;
    for (uint32_t k = 1; k < PER_SECT && !hasSeg; k++) { const uint8_t *x = sec + k * REC; if (recBlank(x)) break; if (x[0] == T_SEG && recValid(x)) hasSeg = true; }
    if (hasSeg) { from = seq; break; }
    if (seq == oldSeq) break;
  }
  for (uint32_t seq = from; seq <= wSeq; seq++) {
    uint32_t idx = idxOfSeq(seq);
    if (esp_partition_read(part, idx * SECT, sec, SECT) != ESP_OK) continue;
    if (!(sec[0] == T_SECTOR && recValid(sec) && get32(sec + 1) == seq)) continue;
    for (uint32_t k = 1; k < PER_SECT; k++) {
      const uint8_t *x = sec + k * REC;
      if (recBlank(x)) break;
      if (!recValid(x)) continue;
      if (x[0] == T_SEG) { lastSeg = get32(x + 1); lastSegAbs = seq * PER_SECT + k; haveBest = false; partsSeen = 0; }
      else if (x[0] >= T_SUM && x[0] < T_SUM + SUM_PARTS) {
        uint8_t p = x[0] - T_SUM;
        if (p == 0) partsSeen = 0;
        memcpy(sumRaw + 14 * p, x + 1, 14);
        partsSeen |= (1 << p);
        if (partsSeen == (1 << SUM_PARTS) - 1) {
          Sum s; memcpy(&s, sumRaw, sizeof(Sum));
          if (crc8((const uint8_t *)&s, sizeof(Sum) - 1) == s.crc && s.seg == lastSeg) { best = s; haveBest = true; }
          partsSeen = 0;
        }
      }
    }
  }
  if (lastSeg >= segNext) { segNext = lastSeg + 1; rp.putUInt("segnext", segNext); }
  uint32_t fin = rp.getUInt("fin", 0);
  if (haveBest && best.seg > fin) {
    rp.putUInt("fin", best.seg);
    if (best.tStart && !best.tEnd) best.tEnd = best.tStart + best.durS;
    if (best.distM >= MIN_SEG_M || (best.flags & F_DEMO)) {
      enqueue(best, lastSegAbs); learn(best); finishedEvent = true;
      logf("Fahrt %lu aus letztem Start uebernommen: %.2f km", (unsigned long)best.seg, best.distM / 1000.0f);
    }
  }
}

static bool begin() {
  mtx = xSemaphoreCreateMutex();
  if (!rp.begin("rides", false)) { err = "NVS-Bereich nicht nutzbar"; return false; }
  size_t ql = rp.getBytesLength("q");
  if (ql == sizeof(q)) rp.getBytes("q", &q, sizeof(q)); else memset(&q, 0, sizeof(q));
  if (q.n > QN) q.n = 0;
  odoM = rp.getUInt("odo", 0); eTotCWh = rp.getUInt("ecwh", 0); rideCount = rp.getUInt("rides", 0);
  segNext = rp.getUInt("segnext", 1); whPerKm = rp.getFloat("whkm", 0); whPerPct = rp.getFloat("whpct", 0);
  bootId = uint16_t(rp.getUShort("boot", 0) + 1); rp.putUShort("boot", bootId);
  // Eigener Bereich "rides" (16-MB-Aufteilung) oder der Bereich "spiffs" der Standard-Aufteilung
  // "Minimal SPIFFS" (4 MB). Beide gehen ohne USB: Updates tauschen nur das Programm.
  part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40, "rides");
  if (!part) part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x82, "spiffs");
  if (!part) { err = "Kein Fahrtenspeicher in der Partitionstabelle"; return false; }
  nSect = part->size / SECT;
  if (nSect < 16) { err = "Fahrtenspeicher zu klein"; part = nullptr; return false; }
  eraseMax = min<uint32_t>(ERASE_AHEAD, nSect / 4);
  sparse = nSect < 128;                                // nur der kleine Ausweichbereich (128 KB) speichert sparsam
  logf("Fahrtenspeicher %lu KB, Messpunkte %s", (unsigned long)(part->size / 1024), sparse ? "sparsam" : "jede Sekunde");
  scanAtBoot();
  ready = true;
  for (int i = 0; i < 4; i++) eraseAheadStep();       // beim Start (Rad steht) Sektoren vorbereiten
  return true;
}

// ---------- GPS (NMEA, optional) ----------
static int32_t nmeaDeg(const char *v, const char *hemi) {
  if (!*v) return 0;
  double x = atof(v); int deg = int(x / 100); double mins = x - deg * 100;
  double d = deg + mins / 60.0; if (*hemi == 'S' || *hemi == 'W') d = -d;
  return int32_t(d * 1e7);
}
static int dd(const char *p) { return (p[0] - '0') * 10 + (p[1] - '0'); }
static void nmeaLine(char *l) {
  if (strlen(l) < 6 || l[0] != '$') return;
  char *star = strchr(l, '*'); if (star) *star = 0;
  char *f[20]; int n = 0; char *p = l;
  while (n < 20) { f[n++] = p; char *c = strchr(p, ','); if (!c) break; *c = 0; p = c + 1; }
  const char *t = f[0] + 3;
  if (!strcmp(t, "RMC") && n >= 10) {
    bool ok = f[2][0] == 'A';
    gps.fix = ok;
    if (ok) { gps.lat = nmeaDeg(f[3], f[4]); gps.lon = nmeaDeg(f[5], f[6]); gps.atMs = millis(); }
    if (ok && !timeValid() && strlen(f[1]) >= 6 && strlen(f[9]) == 6) {
      struct tm tmv = {};
      tmv.tm_hour = dd(f[1]); tmv.tm_min = dd(f[1] + 2); tmv.tm_sec = dd(f[1] + 4);
      tmv.tm_mday = dd(f[9]); tmv.tm_mon = dd(f[9] + 2) - 1; tmv.tm_year = 100 + dd(f[9] + 4);
      setenv("TZ", "UTC0", 1); tzset();
      time_t tt = mktime(&tmv);
      if (tt > 1700000000) { struct timeval tv = {tt, 0}; settimeofday(&tv, nullptr); logf("Uhrzeit vom GPS"); }
    }
  } else if (!strcmp(t, "GGA") && n >= 10) {
    gps.sats = atoi(f[7]); gps.hdop = uint8_t(min(25.5, atof(f[8])) * 10); gps.alt = int16_t(atof(f[9]));
  }
}
static void gpsPoll(int8_t rxPin) {
  if (rxPin < 0) return;
  if (!gpsStarted) { Serial1.begin(9600, SERIAL_8N1, rxPin, -1); gpsStarted = true; logf("GPS an GPIO %d", rxPin); }
  static char line[100]; static uint8_t ln = 0;
  while (Serial1.available()) {
    char c = Serial1.read();
    if (c == '\n' || c == '\r') { if (ln) { line[ln] = 0; nmeaLine(line); ln = 0; } }
    else if (ln < sizeof(line) - 1) line[ln++] = c; else ln = 0;
  }
  if (gps.fix && millis() - gps.atMs > 3000) gps.fix = false;
}

// ---------- Erlaubte Pins für GPS und Nachlauf (ESP32-C6-DevKit, frei und kein Strapping-Pin) ----------
static bool pinFree(int p) {
  static const int ok[] = {0, 1, 3, 18, 19, 20, 21, 22, 23};
  for (int x : ok) if (x == p) return true;
  return false;
}

// ---------- Messung ----------
struct Now { bool alive, demo; float kmh; uint16_t speedC, cur, volt, torque; uint8_t cad, batt, mt, ct; bool fast; };

static Now sampleNow() {
  Now n = {};
  uint32_t ms = millis();
  n.demo = demoUntil.load() > ms && !motorAlive();
  n.alive = motorAlive() || n.demo;
  if (n.demo) {                                          // Testfahrt am Schreibtisch, als Demo markiert
    float ph = (ms % 60000) / 60000.0f * 6.2832f;
    n.kmh = 21.0f + 3.0f * sinf(ph); n.speedC = uint16_t(n.kmh * 100);
    n.cur = uint16_t((6.0f + 2.0f * sinf(ph * 2)) * 100); n.volt = 3620;
    n.cad = 72; n.torque = 180; n.batt = 80; n.mt = 40 + 45; n.ct = 40 + 32; n.fast = false;
    return n;
  }
  float f = scaleFactor();
  uint16_t raw = live.speed.load();
  bool fresh = raw != 0xFFFF && int32_t(ms - lastSpeedMs.load()) < 1000;   // Wert kann neuer sein als ms
  n.kmh = fresh ? raw * f / 100.0f : 0; n.speedC = uint16_t(n.kmh * 100 + 0.5f);
  n.cur = live.current.load(); n.volt = live.voltage.load(); n.torque = live.torque.load();
  n.cad = live.cadence.load(); n.batt = live.batt.load(); n.mt = live.mtemp.load() == 0xFF ? 0 : live.mtemp.load(); n.ct = live.temp.load();
  n.fast = f > 1.001f;                                   // Motor hat den kleineren Umfang = Schnell aktiv
  return n;
}

static void startSeg(const Now &n) {
  memset(&cur, 0, sizeof(cur));
  cur.seg = segNext++; rp.putUInt("segnext", segNext);
  cur.boot = bootId; cur.battA = cur.battB = n.batt;
  if (n.demo) cur.flags |= F_DEMO;
  lastRec = LastRec(); enc = Enc();
  segStartMs = millis(); distAcc = distFastAcc = eAcc = 0; stillSinceMs = segStartMs; lastMoveMs = 0; lastSampleMs = 0;
  fixTimes(cur, segStartMs, false);
  curStartAbs = absNow();
  uint8_t r[REC]; mkRec(r, T_SEG); put32(r + 1, cur.seg); put16(r + 5, bootId); put32(r + 7, cur.tStart);
  r[11] = n.demo ? 1 : 0; sealRec(r); push(r);
  inSeg = true;
  logf("Fahrt %lu beginnt%s", (unsigned long)cur.seg, n.demo ? " (Testfahrt)" : "");
}

// Wird alle 200 ms aus dem Fahrtenbuch-Task aufgerufen
static void tick(const Settings &s) {
  if (!ready) return;
  uint32_t ms = millis();
  Now n = sampleNow();
  gpsPoll(s.gpsRx);

  // Nachlauf: Ausgang hält den Wandler, solange gearbeitet wird
  if (s.holdPin >= 0 && pinFree(s.holdPin) && !holdActive && !holdReleased) {
    pinMode(s.holdPin, OUTPUT); digitalWrite(s.holdPin, HIGH); holdActive = true;
  }
  if (n.alive) {
    hadMotor = true; holdDeadMs = 0;
    if (holdReleased && s.holdPin >= 0) { digitalWrite(s.holdPin, HIGH); holdReleased = false; holdActive = true; }
  }

  if (!s.logOn) { if (inSeg) finishSeg("Aufzeichnung aus"); return; }

  if (n.alive && !inSeg) startSeg(n);
  if (!inSeg) {
    if (ms - lastFlushMs > 1000) eraseAheadStep();
    return;
  }
  bool allowDetail = !n.fast;                            // Modus Schnell: nur Summen

  // Integration (200 ms)
  if (n.alive) {
    float dM = n.kmh / 3.6f * 0.2f;
    distAcc += dM;
    if (n.fast) { distFastAcc += dM; cur.flags |= F_FAST; }
    eAcc += (n.volt / 100.0f) * (n.cur / 100.0f) * 0.2f / 3600.0f;
    cur.distM = uint32_t(distAcc);
    cur.distFastM = min(uint32_t(distFastAcc), cur.distM);
    cur.distOrigM = cur.distM - cur.distFastM;
    cur.eCWh = uint32_t(eAcc * 100);
    if (n.batt) { if (!cur.battA) cur.battA = n.batt; cur.battB = n.batt; }
    if (n.mt > cur.mtMax) cur.mtMax = n.mt;
    if (n.ct > cur.ctMax) cur.ctMax = n.ct;
    if (n.kmh > 2.0f) { lastMoveMs = ms; stillSinceMs = 0; } else if (!stillSinceMs) stillSinceMs = ms;
    deadSinceMs = 0;

    // Hitzeschutz: Motor im Modus Schnell 30 s über der Grenze -> Original bis zum Neustart
    static uint32_t hotSince = 0;
    if (s.heatC && n.fast && n.mt && int(n.mt) - 40 >= s.heatC) {
      if (!hotSince) hotSince = ms;
      if (ms - hotSince > 30000 && !heatLock.load()) {
        heatLock = true; heatEvent = true; cur.flags |= F_HEAT;
        logf("Hitzeschutz: Motor %d C, zurueck auf Original", int(n.mt) - 40);
      }
    } else hotSince = 0;
  } else if (!deadSinceMs) deadSinceMs = ms;

  // Jede Sekunde: Zeiten, Messpunkt
  if (n.alive && ms - lastSampleMs >= 1000) {
    lastSampleMs = ms;
    cur.durS++;
    bool moving = n.kmh > 2.0f;
    if (moving) { cur.movS++; if (!n.fast) cur.movOrigS++; }
    if (moving && n.cad) { cur.cadSum += n.cad; cur.cadS++; }
    if (!n.fast && n.speedC > cur.vmaxOrig) cur.vmaxOrig = n.speedC;
    // Messpunkt: großer Speicher jede Sekunde in Bewegung; kleiner Speicher nur bei spürbarer
    // Änderung (Tempo 1 km/h, Strom 1 A, Trittfrequenz 8) oder spätestens alle 5 s. Im Stand alle 30 s.
    bool recent = ms - lastMoveMs < 5000;
    bool want = moving || recent || (cur.durS % 30) == 0;
    if (want && sparse) {
      bool changed = abs(int(n.speedC) - int(lastRec.speedC)) >= 100 || abs(int(n.cur) - int(lastRec.cur)) >= 100 ||
                     abs(int(n.cad) - int(lastRec.cad)) >= 8 || moving != lastRec.moving;
      want = changed || ms - lastRec.atMs >= (moving ? 5000u : 30000u);
    }
    if (allowDetail && want) {
      lastRec.speedC = n.speedC; lastRec.cur = n.cur; lastRec.cad = n.cad; lastRec.moving = moving; lastRec.atMs = ms;
      int32_t since = int32_t(ms - segStartMs);            // ms kann vor dem Abschnittsbeginn liegen
      uint16_t dt = uint16_t(since <= 0 ? 0 : min<uint32_t>((uint32_t(since) + 500) / 1000, 65535));   // gerundet
      Pt p{dt, n.speedC, n.cur, n.volt, n.torque, n.cad, n.batt, n.mt, n.ct};
      encSample(p);
      if (gps.fix && s.gpsRx >= 0) {
        cur.flags |= F_GPS;
        uint8_t g[REC]; mkRec(g, T_GPS);
        put16(g + 1, dt); put32(g + 3, uint32_t(gps.lat)); put32(g + 7, uint32_t(gps.lon)); put16(g + 11, uint16_t(gps.alt));
        g[13] = gps.sats; g[14] = gps.hdop; sealRec(g); push(g);
      }
    }
  }

  // Sichern: Zusammenfassung beim Anhalten (2 s Stillstand) sofort, während der Fahrt jede Minute.
  // Messpunkte alle 30 s oder wenn der Puffer wächst. Das Rad schaltet sich nur im Stand ab;
  // ein Stromausfall während der Fahrt kostet höchstens 1 min der Summen.
  bool still = stillSinceMs && ms - stillSinceMs > 2000;
  bool sumDue = ms - lastSumWriteMs > 60000, due = ms - lastFlushMs > 30000;
  if (still) encFlushHalf();                             // im Stand auch den letzten Einzelpunkt sichern
  if ((still && ms - lastSumWriteMs > 3000) || sumDue) { fixTimes(cur, segStartMs, false); writeSum(cur); }
  if (still || due || sumDue || bufN >= 64) flush();
  if (still || !n.alive) eraseAheadStep();

  // Zu Hause angekommen, Rad noch an: Fahrt gleich abschließen und senden, statt erst beim nächsten Einschalten
  if (n.alive && !n.demo && homeLink.load() && cur.distM >= MIN_SEG_M && stillSinceMs && ms - stillSinceMs >= HOME_END_MS) {
    finishSeg("Stand im Heimnetz");
    return;
  }

  // Motor weg (am Schreibtisch mit USB-Strom 60 s, mit Nachlauf 5 s): Abschnitt beenden
  uint32_t endAfter = (s.holdPin >= 0) ? 5000 : 60000;
  if (!n.alive && deadSinceMs && ms - deadSinceMs > endAfter) finishSeg("Motor aus");
}

// Nachlauf: nach Fahrtende und Upload (oder Zeitablauf) Strom freigeben
static void holdCheck(const Settings &s, bool uploadIdle) {
  if (s.holdPin < 0 || !holdActive || !hadMotor || inSeg) return;
  uint32_t ms = millis();
  if (!holdDeadMs) holdDeadMs = ms;
  if ((uploadIdle && ms - holdDeadMs > 3000) || ms - holdDeadMs > uint32_t(s.holdSec) * 1000) {
    logf("Nachlauf: Strom wird freigegeben");
    encFlushHalf(); flush(); delay(200);
    digitalWrite(s.holdPin, LOW); holdActive = false; holdReleased = true; hadMotor = false;
  }
}

// ---------- Zugriff für Webseite und MQTT ----------
static uint8_t pending() { uint8_t c = 0; for (uint8_t i = 0; i < q.n; i++) if (!q.e[i].sent) c++; return c; }
static float storePct() { if (!ready || wSeq < oldSeq) return 0; return min(100.0f, (wSeq - oldSeq + 1) * 100.0f / nSect); }
static float rangeEstimate(uint8_t batt) { if (whPerKm <= 0 || whPerPct <= 0 || !batt) return -1; return batt * whPerPct / whPerKm; }

// Liest alle Datensätze eines Abschnitts ab startAbs; cb gibt false zurück zum Abbrechen.
// Rückgabe false = Messpunkte nicht (mehr) vorhanden.
template <typename F> static bool forEachRec(uint32_t startAbs, uint32_t segId, F cb) {
  if (!ready || startAbs < oldestAbs()) return false;
  static uint8_t sec[SECT];
  bool inMine = false;
  // startAbs ist nur ungefähr (Puffer, Sektorköpfe): ab dem Sektor davor suchen, der Abschnitt
  // wird an seiner Nummer im Kopf-Datensatz erkannt.
  uint32_t first = startAbs / PER_SECT;
  if (first > oldSeq) first--;
  for (uint32_t seq = first; seq <= wSeq; seq++) {
    uint32_t idx = idxOfSeq(seq);
    xSemaphoreTake(mtx, portMAX_DELAY);
    esp_err_t e = esp_partition_read(part, idx * SECT, sec, SECT);
    xSemaphoreGive(mtx);
    if (e != ESP_OK || !(sec[0] == T_SECTOR && recValid(sec) && get32(sec + 1) == seq)) return inMine;
    for (uint32_t k = 1; k < PER_SECT; k++) {
      const uint8_t *x = sec + k * REC;
      if (recBlank(x)) return inMine;
      if (!recValid(x)) { if (inMine && !cb(nullptr)) return true; continue; }   // Kette unterbrochen
      if (x[0] == T_SEG) { uint32_t id = get32(x + 1); if (inMine && id != segId) return true; inMine = (id == segId); continue; }
      if (inMine && !cb(x)) return true;
    }
  }
  return inMine;
}

static String sumJson(const Sum &s) {
  float km = s.distM / 1000.0f, wh = s.eCWh / 100.0f;
  String j; j.reserve(640);
  j += "{\"id\":" + String(s.seg) + ",\"boot\":" + String(s.boot);
  j += ",\"start\":" + (s.tStart ? String(s.tStart) : String("null"));
  uint32_t te = s.tEnd ? s.tEnd : (s.tStart ? s.tStart + s.durS : 0);
  j += ",\"end\":" + (te ? String(te) : String("null"));
  j += ",\"duration_min\":" + String(s.durS / 60.0f, 1) + ",\"moving_min\":" + String(s.movS / 60.0f, 1);
  j += ",\"distance_km\":" + String(km, 2) + ",\"distance_fast_km\":" + String(s.distFastM / 1000.0f, 2);
  j += ",\"fast_share_pct\":" + String(s.distM ? s.distFastM * 100.0f / s.distM : 0.0f, 0);
  j += ",\"energy_wh\":" + String(wh, 1) + ",\"wh_per_km\":" + (km > 0.2f ? String(wh / km, 1) : String("null"));
  j += ",\"avg_speed_kmh\":" + (s.movOrigS > 30 ? String(s.distOrigM / 1000.0f / (s.movOrigS / 3600.0f), 1) : String("null"));
  j += ",\"max_speed_kmh\":" + (s.vmaxOrig ? String(s.vmaxOrig / 100.0f, 1) : String("null"));
  j += ",\"battery_start\":" + String(s.battA) + ",\"battery_end\":" + String(s.battB);
  j += ",\"max_motor_temp\":" + (s.mtMax ? String(int(s.mtMax) - 40) : String("null"));
  j += ",\"max_controller_temp\":" + (s.ctMax ? String(int(s.ctMax) - 40) : String("null"));
  j += ",\"avg_cadence\":" + (s.cadS ? String(s.cadSum / float(s.cadS), 0) : String("null"));
  j += ",\"gps\":" + String((s.flags & F_GPS) ? "true" : "false");
  j += ",\"heat_protection\":" + String((s.flags & F_HEAT) ? "true" : "false");
  j += ",\"incomplete\":" + String((s.flags & F_DROPPED) ? "true" : "false");
  j += ",\"demo\":" + String((s.flags & F_DEMO) ? "true" : "false") + "}";
  return j;
}

// Liest die Messpunkte eines Abschnitts der Reihe nach (volle und gepackte)
struct Dec { bool have = false; Pt prev{}; uint32_t n = 0; };
static void ptCsv(String &o, const Pt &p) {
  char b[112];
  snprintf(b, sizeof(b), "m,%u,%.2f,%.2f,%.2f,%u,%u,%d,%d,%u\n", p.t, p.speedC / 100.0f, p.cur / 100.0f, p.volt / 100.0f,
           p.cad, p.batt, p.mt ? int(p.mt) - 40 : -99, int(p.ct) - 40, p.torque);
  o += b;
}
// Ruft f(Pt) für jeden Messpunkt im Datensatz x auf; x == nullptr = beschädigter Datensatz
template <typename F> static void decodeRec(const uint8_t *x, Dec &d, F f) {
  if (!x) { d.have = false; return; }                // bis zum nächsten vollen Messpunkt überspringen
  if (x[0] == T_SAMPLE) {
    Pt p{get16(x + 1), get16(x + 3), get16(x + 5), get16(x + 7), get16(x + 13), x[9], x[10], x[11], x[12]};
    d.prev = p; d.have = true; d.n++; f(p);
  } else if (x[0] == T_PAIR && d.have) {
    for (int k = 0; k < 2; k++) { Pt p; if (!decDelta(d.prev, x + 1 + 7 * k, p)) break; d.prev = p; d.n++; f(p); }
  }
}
// CSV-Zeilen eines Datensatzes (Messpunkte oder GPS), leer für andere Typen
static String recCsv(const uint8_t *x, Dec &d) {
  String o;
  decodeRec(x, d, [&](const Pt &p) { ptCsv(o, p); });
  if (!x) return o;
  char b[112];
  if (x[0] == T_GPS) {
    snprintf(b, sizeof(b), "g,%u,%.7f,%.7f,%d,%u,%.1f\n", get16(x + 1), int32_t(get32(x + 3)) / 1e7, int32_t(get32(x + 7)) / 1e7,
             int16_t(get16(x + 11)), x[13], x[14] / 10.0f);
    o += b;
  }
  return o;
}
static const char *CSV_HEAD =
  "# m,sekunde,kmh,ampere,volt,trittfrequenz,akku_pct,motor_c,controller_c,drehmoment\n"
  "# g,sekunde,lat,lon,hoehe_m,satelliten,hdop\n";

// Fahrtenbuch-Task
static void task(void *) {
  for (;;) {
    Settings s = getCfg();
    xSemaphoreTake(mtx, portMAX_DELAY);
    tick(s);
    xSemaphoreGive(mtx);
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

}  // namespace rides
