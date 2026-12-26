// ha_mqtt.h – MQTT und Home-Assistant-Anbindung des Bafang-Gateways
// ---------------------------------------------------------------------------
// - Meldet sich per MQTT-Discovery an: In Home Assistant erscheint ein Gerät mit
//   Sensoren, Knöpfen, Firmware-Update und dem Ereignis "Fahrt beendet".
// - Themen (base = <Basis-Topic>/<Geräte-ID>, z. B. bafang/bafang_a1b2c3):
//     base/status          online | offline (Last Will), retained
//     base/state           Live-Werte und Summen als JSON, retained
//     base/ride/last       Zusammenfassung der letzten Fahrt, retained
//     base/ride/event      {"event_type":"ride_finished", ...} je Fahrt
//     base/ride/<id>/points  Messpunkte als CSV in Stücken (QoS 1)
//     base/ride/<id>/summary Zusammenfassung je Fahrt (QoS 1)
//     base/update          Firmware-Stand für die Update-Entität, retained
//     base/cmd             Befehle: reboot | upload | demo | install | check
// - Der Modus des Motors (Original/Schnell) ist bewusst nur lesbar: Umschalten
//   bleibt am Rad (Webseite, Taster, Schalter).
// - Im Modus Schnell wird kein Tempo veröffentlicht (keine Tempo-Historie).
#pragma once
#include "mqtt_client.h"

namespace ha {

static esp_mqtt_client_handle_t cli = nullptr;
static std::atomic<bool> connected{false};
static std::atomic<int>  lastAck{-1};
static std::atomic<bool> needDisc{false}, forceUpload{false};
static String devId, base, uri, user, pass, willTopic;
static uint32_t cfgHash = 0;
static std::atomic<bool> uploading{false};
static String status = "aus";
static bool updChecked = false;
static uint8_t lastUpdState = 255;

static uint32_t hashCfg(const Settings &s) {
  String k = String(s.mqttOn) + s.mqttHost + s.mqttPort + s.mqttUser + s.mqttPass + s.mqttBase + s.bikeName + s.haDisc + s.lang;
  uint32_t h = 2166136261u; for (unsigned i = 0; i < k.length(); i++) { h ^= uint8_t(k[i]); h *= 16777619u; }
  return h;
}

static String makeDevId() {
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char b[20]; snprintf(b, sizeof(b), "bafang_%02x%02x%02x", mac[3], mac[4], mac[5]);
  return String(b);
}

static int pub(const String &topic, const String &payload, int qos, bool retain) {
  if (!cli || !connected.load()) return -1;
  return esp_mqtt_client_publish(cli, topic.c_str(), payload.c_str(), payload.length(), qos, retain ? 1 : 0);
}
static bool pubWait(const String &topic, const String &payload, bool retain = false) {
  int id = pub(topic, payload, 1, retain);
  if (id < 0) return false;
  if (id == 0) return true;
  uint32_t end = millis() + 8000;
  while (millis() < end) { if (lastAck.load() == id) return true; if (!connected.load()) return false; delay(20); }
  return false;
}

static void onEvent(void *, esp_event_base_t, int32_t id, void *data) {
  esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)data;
  switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
      connected = true; needDisc = true; status = "verbunden";
      esp_mqtt_client_subscribe(cli, (base + "/cmd").c_str(), 1);
      esp_mqtt_client_subscribe(cli, "homeassistant/status", 1);
      logf("MQTT verbunden");
      break;
    case MQTT_EVENT_DISCONNECTED:
      if (connected.load()) logf("MQTT getrennt");
      connected = false; status = "getrennt";
      break;
    case MQTT_EVENT_PUBLISHED: lastAck = ev->msg_id; break;
    case MQTT_EVENT_ERROR:
      if (ev->error_handle && ev->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) status = "Anmeldung abgelehnt";
      else status = "Fehler";
      break;
    case MQTT_EVENT_DATA: {
      String t(ev->topic, ev->topic_len), p(ev->data, ev->data_len);
      if (t == "homeassistant/status" && p == "online") needDisc = true;
      else if (t == base + "/cmd") {
        logf("MQTT-Befehl: %s", p.c_str());
        if (p == "reboot" && safeToService()) { delay(300); ESP.restart(); }
        else if (p == "upload") forceUpload = true;
        else if (p == "demo" && !motorAlive()) rides::demoUntil = millis() + 120000;
        else if (p == "check" && getCfg().repo[0] && !updBusy.exchange(true)) { setUpd(UPD_CHECKING, "Suche nach Updates"); startUpdTask(false); }
        else if (p == "install" && updState.load() == UPD_AVAILABLE && safeToService() && !updBusy.exchange(true)) { setUpd(UPD_LOADING, "Lade Firmware"); startUpdTask(true); }
      }
      break;
    }
    default: break;
  }
}

static void stopClient() {
  if (!cli) return;
  esp_mqtt_client_stop(cli); esp_mqtt_client_destroy(cli); cli = nullptr;
  connected = false;
}

static void startClient(const Settings &s) {
  devId = makeDevId();
  base = String(s.mqttBase[0] ? s.mqttBase : "bafang") + "/" + devId;
  uri = String("mqtt://") + s.mqttHost + ":" + String(s.mqttPort ? s.mqttPort : 1883);
  user = s.mqttUser; pass = s.mqttPass; willTopic = base + "/status";
  esp_mqtt_client_config_t c = {};
  c.broker.address.uri = uri.c_str();
  c.credentials.client_id = devId.c_str();
  if (user.length()) c.credentials.username = user.c_str();
  if (pass.length()) c.credentials.authentication.password = pass.c_str();
  c.session.last_will.topic = willTopic.c_str();
  c.session.last_will.msg = "offline"; c.session.last_will.msg_len = 7;
  c.session.last_will.qos = 1; c.session.last_will.retain = 1;
  c.session.keepalive = 30;
  c.buffer.size = 2048; c.buffer.out_size = 2048;
  c.network.reconnect_timeout_ms = 10000;
  c.task.stack_size = 6144;
  cli = esp_mqtt_client_init(&c);
  if (!cli) { status = "Start fehlgeschlagen"; return; }
  esp_mqtt_client_register_event(cli, MQTT_EVENT_ANY, onEvent, nullptr);
  esp_mqtt_client_start(cli);
  status = "verbinde";
}

// ---------- Discovery ----------
struct Ent {
  const char *comp, *obj, *de, *en, *ru, *tpl, *unit, *dcls, *scls, *cat, *icon; int8_t prec; const char *topic;  // topic: s=state, l=ride/last
};
static const Ent ENTS[] = {
  {"sensor", "speed", "Geschwindigkeit", "Speed", "Скорость", "speed", "km/h", "speed", "measurement", nullptr, nullptr, 1, "s"},
  {"sensor", "power", "Leistung", "Power", "Мощность", "power", "W", "power", "measurement", nullptr, nullptr, 0, "s"},
  {"sensor", "battery", "Akku", "Battery", "Аккумулятор", "battery", "%", "battery", "measurement", nullptr, nullptr, 0, "s"},
  {"sensor", "voltage", "Akkuspannung", "Battery voltage", "Напряжение аккумулятора", "voltage", "V", "voltage", "measurement", nullptr, nullptr, 1, "s"},
  {"sensor", "current", "Strom", "Current", "Ток", "current", "A", "current", "measurement", nullptr, nullptr, 1, "s"},
  {"sensor", "cadence", "Trittfrequenz", "Cadence", "Каденс", "cadence", "rpm", nullptr, "measurement", nullptr, "mdi:rotate-right", 0, "s"},
  {"sensor", "motor_temp", "Motortemperatur", "Motor temperature", "Температура мотора", "motor_temp", "°C", "temperature", "measurement", nullptr, nullptr, 0, "s"},
  {"sensor", "controller_temp", "Controller-Temperatur", "Controller temperature", "Температура контроллера", "controller_temp", "°C", "temperature", "measurement", "diagnostic", nullptr, 0, "s"},
  {"sensor", "range", "Reichweite Display", "Display range", "Запас хода (дисплей)", "range", "km", "distance", "measurement", nullptr, "mdi:map-marker-distance", 0, "s"},
  {"sensor", "range_est", "Reichweite geschätzt", "Estimated range", "Запас хода (расчёт)", "range_est", "km", "distance", "measurement", nullptr, "mdi:map-marker-distance", 0, "s"},
  {"sensor", "mode", "Modus", "Mode", "Режим", "mode", nullptr, nullptr, nullptr, nullptr, "mdi:speedometer", -1, "s"},
  {"sensor", "ride_km", "Aktuelle Fahrt", "Current ride", "Текущая поездка", "ride_km", "km", "distance", "measurement", nullptr, "mdi:bike", 2, "s"},
  {"sensor", "odometer", "Kilometerstand", "Odometer", "Пробег", "odometer", "km", "distance", "total_increasing", nullptr, "mdi:counter", 1, "s"},
  {"sensor", "energy_total", "Energie gesamt", "Total energy", "Энергия всего", "energy_kwh", "kWh", "energy", "total_increasing", nullptr, nullptr, 3, "s"},
  {"sensor", "rides", "Fahrten", "Rides", "Поездки", "rides", nullptr, nullptr, "total_increasing", nullptr, "mdi:bike", 0, "s"},
  {"sensor", "wh_per_km", "Verbrauch gelernt", "Learned consumption", "Расход (расчёт)", "wh_per_km", "Wh/km", nullptr, "measurement", nullptr, "mdi:lightning-bolt", 1, "s"},
  {"sensor", "last_distance", "Letzte Fahrt Strecke", "Last ride distance", "Последняя поездка: путь", "distance_km", "km", "distance", nullptr, nullptr, "mdi:map-marker-path", 2, "l"},
  {"sensor", "last_duration", "Letzte Fahrt Dauer", "Last ride duration", "Последняя поездка: время", "duration_min", "min", "duration", nullptr, nullptr, nullptr, 0, "l"},
  {"sensor", "last_energy", "Letzte Fahrt Energie", "Last ride energy", "Последняя поездка: энергия", "energy_wh", "Wh", "energy", nullptr, nullptr, nullptr, 0, "l"},
  {"sensor", "last_wh_km", "Letzte Fahrt Verbrauch", "Last ride consumption", "Последняя поездка: расход", "wh_per_km", "Wh/km", nullptr, nullptr, nullptr, "mdi:lightning-bolt", 1, "l"},
  {"sensor", "last_avg", "Letzte Fahrt Schnitt", "Last ride average", "Последняя поездка: средняя скорость", "avg_speed_kmh", "km/h", "speed", nullptr, nullptr, nullptr, 1, "l"},
  {"sensor", "last_battery", "Letzte Fahrt Akkuverbrauch", "Last ride battery used", "Последняя поездка: расход аккумулятора", "battery_used", "%", nullptr, nullptr, nullptr, "mdi:battery-minus", 0, "l"},
  {"sensor", "rssi", "WLAN-Signal", "WiFi signal", "Сигнал Wi‑Fi", "rssi", "dBm", "signal_strength", "measurement", "diagnostic", nullptr, 0, "s"},
  {"sensor", "storage", "Fahrtenspeicher belegt", "Ride storage used", "Память поездок занята", "store_pct", "%", nullptr, "measurement", "diagnostic", "mdi:database", 0, "s"},
  {"sensor", "pending", "Fahrten nicht gesendet", "Rides not sent", "Не отправлено поездок", "pending", nullptr, nullptr, "measurement", "diagnostic", "mdi:upload", 0, "s"},
  {"sensor", "bus_errors", "CAN-Fehler", "CAN errors", "Ошибки CAN", "bus_errors", nullptr, nullptr, "total_increasing", "diagnostic", "mdi:alert-circle-outline", 0, "s"},
  {"sensor", "motor_writes", "Schreibvorgänge Motor", "Motor writes", "Записи в мотор", "motor_writes", nullptr, nullptr, "total_increasing", "diagnostic", "mdi:content-save-edit", 0, "s"},
  {"binary_sensor", "riding", "Fährt", "Riding", "Едет", "riding", nullptr, "moving", nullptr, nullptr, nullptr, -1, "s"},
  {"binary_sensor", "motor", "Motor verbunden", "Motor connected", "Мотор подключён", "motor", nullptr, "connectivity", nullptr, "diagnostic", nullptr, -1, "s"},
  {"binary_sensor", "heat_lock", "Hitzeschutz aktiv", "Heat protection active", "Защита от перегрева", "heat_lock", nullptr, "heat", nullptr, nullptr, nullptr, -1, "s"},
  {"binary_sensor", "nvs_problem", "Einstellungsspeicher", "Settings storage", "Память настроек", "nvs_problem", nullptr, "problem", nullptr, "diagnostic", nullptr, -1, "s"},
};

static void addKV(String &j, const char *k, const char *v) { if (v) { j += ",\""; j += k; j += "\":\""; j += v; j += "\""; } }

static uint8_t L = 0;   // Sprache der Namen: 0 de, 1 en, 2 ru
static const char *nm(const char *de, const char *en, const char *ru) { return L == 1 ? en : L == 2 ? ru : de; }

static String devJson(const Settings &s) {
  String j = "\"dev\":{\"ids\":[\"" + devId + "\"],\"name\":\"" + jsonEsc(s.bikeName[0] ? s.bikeName : "E-Bike") +
             "\",\"mf\":\"Bafang-Gateway (Open Source)\",\"mdl\":\"M400 CAN-Gateway ESP32-C6\",\"sw\":\"" FW_VERSION "\"";
  if (WiFi.status() == WL_CONNECTED) j += ",\"cu\":\"http://" + WiFi.localIP().toString() + "\"";
  j += "},\"o\":{\"name\":\"bafang-gateway\",\"sw\":\"" FW_VERSION "\"";
  if (s.repo[0]) j += String(",\"url\":\"https://github.com/") + s.repo + "\"";
  j += "},\"avty_t\":\"" + base + "/status\"";
  return j;
}

static bool sendDiscovery(const Settings &s) {
  L = s.lang;
  String dev = devJson(s);
  for (const Ent &e : ENTS) {
    String j = "{\"name\":\"" + String(nm(e.de, e.en, e.ru)) + "\",\"uniq_id\":\"" + devId + "_" + e.obj + "\",\"def_ent_id\":\"" + String(e.comp) + "." + devId + "_" + e.obj + "\"";
    j += ",\"stat_t\":\"" + base + (e.topic[0] == 'l' ? "/ride/last" : "/state") + "\"";
    if (!strcmp(e.comp, "binary_sensor")) j += String(",\"val_tpl\":\"{{ 'ON' if value_json.") + e.tpl + " else 'OFF' }}\"";
    else if (!strcmp(e.obj, "last_battery")) j += ",\"val_tpl\":\"{{ (value_json.battery_start - value_json.battery_end) if value_json.battery_start else None }}\"";
    else j += String(",\"val_tpl\":\"{{ value_json.") + e.tpl + " }}\"";
    addKV(j, "unit_of_meas", e.unit); addKV(j, "dev_cla", e.dcls); addKV(j, "stat_cla", e.scls);
    addKV(j, "ent_cat", e.cat); addKV(j, "ic", e.icon);
    if (e.prec >= 0) j += ",\"sug_dsp_prc\":" + String(e.prec);
    if (!strcmp(e.obj, "last_distance")) j += ",\"json_attr_t\":\"" + base + "/ride/last\"";
    j += "," + dev + "}";
    String t = String("homeassistant/") + e.comp + "/" + devId + "/" + e.obj + "/config";
    if (!pubWait(t, j, true)) return false;
  }
  // Knöpfe
  struct Btn { const char *obj, *de, *en, *ru, *cmd, *dcls, *icon; };
  static const Btn BTN[] = {
    {"reboot", "Neustart", "Restart", "Перезапуск", "reboot", "restart", nullptr},
    {"upload", "Fahrten jetzt senden", "Send rides now", "Отправить поездки", "upload", nullptr, "mdi:upload"},
    {"demo", "Testfahrt (2 min, ohne Motor)", "Test ride (2 min, no motor)", "Тестовая поездка (2 мин, без мотора)", "demo", nullptr, "mdi:bike-fast"},
  };
  for (const Btn &b : BTN) {
    String j = "{\"name\":\"" + String(nm(b.de, b.en, b.ru)) + "\",\"uniq_id\":\"" + devId + "_" + b.obj + "\",\"def_ent_id\":\"button." + devId + "_" + b.obj + "\"";
    j += ",\"cmd_t\":\"" + base + "/cmd\",\"pl_prs\":\"" + b.cmd + "\",\"ent_cat\":\"diagnostic\"";
    addKV(j, "dev_cla", b.dcls); addKV(j, "ic", b.icon);
    j += "," + dev + "}";
    if (!pubWait(String("homeassistant/button/") + devId + "/" + b.obj + "/config", j, true)) return false;
  }
  // Firmware-Update
  {
    String j = "{\"name\":\"" + String(nm("Firmware", "Firmware", "Прошивка")) + "\",\"uniq_id\":\"" + devId + "_fw\",\"def_ent_id\":\"update." + devId + "_firmware\",\"stat_t\":\"" + base +
               "/update\",\"cmd_t\":\"" + base + "/cmd\",\"pl_inst\":\"install\",\"dev_cla\":\"firmware\",\"ent_cat\":\"config\"," + dev + "}";
    if (!pubWait(String("homeassistant/update/") + devId + "/fw/config", j, true)) return false;
  }
  // Ereignis
  {
    String j = "{\"name\":\"" + String(nm("Fahrt", "Ride", "Поездка")) + "\",\"uniq_id\":\"" + devId + "_ride_event\",\"def_ent_id\":\"event." + devId +
               "_ride\",\"stat_t\":\"" + base + "/ride/event\",\"evt_typ\":[\"ride_finished\",\"heat_protection\"],\"ic\":\"mdi:bike\"," + dev + "}";
    if (!pubWait(String("homeassistant/event/") + devId + "/ride/config", j, true)) return false;
  }
  return true;
}

// ---------- Zustand ----------
static String stateJson() {
  Settings s = getCfg();
  rides::Now n = rides::sampleNow();
  bool fast = n.fast;
  auto num = [](float v, int d) { return String(v, d); };
  String j; j.reserve(700);
  j += "{\"motor\":" + String(motorAlive() ? "true" : "false");
  j += ",\"riding\":" + String(n.alive && n.kmh > 2.0f ? "true" : "false");
  j += ",\"speed\":" + ((n.alive && !fast) ? num(n.kmh, 1) : String("null"));     // Schnell: kein Tempo
  j += ",\"power\":" + (n.alive ? num(n.volt / 100.0f * n.cur / 100.0f, 0) : String("null"));
  j += ",\"battery\":" + (n.batt ? String(n.batt) : String("null"));
  j += ",\"voltage\":" + (n.volt ? num(n.volt / 100.0f, 2) : String("null"));
  j += ",\"current\":" + (n.alive ? num(n.cur / 100.0f, 2) : String("null"));
  j += ",\"cadence\":" + (n.alive ? String(n.cad) : String("null"));
  j += ",\"motor_temp\":" + (n.mt ? String(int(n.mt) - 40) : String("null"));
  j += ",\"controller_temp\":" + (n.alive ? String(int(n.ct) - 40) : String("null"));
  uint16_t rg = live.range.load();
  j += ",\"range\":" + ((motorAlive() && rg != 0xFFFF) ? num(rg * scaleFactor() / 100.0f, 0) : String("null"));
  float re = rides::rangeEstimate(n.batt);
  j += ",\"range_est\":" + (re >= 0 ? num(re, 0) : String("null"));
  j += ",\"mode\":\"" + String(!s.rimOk ? nm("nicht eingerichtet", "not set up", "не настроено") : fast ? nm("Schnell", "Fast", "Быстро") : nm("Original", "Original", "Оригинал")) + "\"";
  j += ",\"ride_km\":" + (rides::inSeg ? num(rides::cur.distM / 1000.0f, 2) : String("0"));
  uint32_t odo = rides::odoM + ((rides::inSeg && !(rides::cur.flags & rides::F_DEMO)) ? rides::cur.distM : 0);
  uint32_t ecwh = rides::eTotCWh + ((rides::inSeg && !(rides::cur.flags & rides::F_DEMO)) ? rides::cur.eCWh : 0);
  j += ",\"odometer\":" + num(odo / 1000.0f, 2) + ",\"energy_kwh\":" + num(ecwh / 100000.0f, 4);
  j += ",\"rides\":" + String(rides::rideCount);
  j += ",\"wh_per_km\":" + (rides::whPerKm > 0 ? num(rides::whPerKm, 1) : String("null"));
  j += ",\"rssi\":" + String(WiFi.RSSI());
  j += ",\"store_pct\":" + num(rides::storePct(), 0) + ",\"pending\":" + String(rides::pending());
  j += ",\"bus_errors\":" + String(stats.busOff.load() + stats.errPass.load());
  j += ",\"motor_writes\":" + String(motorWritesTotal.load());
  j += ",\"heat_lock\":" + String(heatLock.load() ? "true" : "false");
  j += ",\"nvs_problem\":" + String(nvsOk.load() ? "false" : "true") + "}";
  return j;
}

static void publishUpdate(const Settings &s) {
  String tag; xSemaphoreTake(updMtx, portMAX_DELAY); tag = updTag; xSemaphoreGive(updMtx);
  uint8_t st = updState.load();
  String latest = (st == UPD_AVAILABLE || st == UPD_LOADING) && tag.length() ? tag : String(FW_VERSION);
  if (latest.startsWith("v")) latest = latest.substring(1);
  String j = "{\"installed_version\":\"" FW_VERSION "\",\"latest_version\":\"" + jsonEsc(latest) + "\",\"title\":\"Bafang-Gateway\"";
  if (s.repo[0]) j += String(",\"release_url\":\"https://github.com/") + s.repo + "/releases\"";
  j += ",\"in_progress\":" + String(st == UPD_LOADING ? "true" : "false");
  if (st == UPD_LOADING) j += ",\"update_percentage\":" + String(updProgress.load());
  j += "}";
  pub(base + "/update", j, 0, true);
}

// ---------- Fahrten senden ----------
static bool uploadOne() {
  // älteste nicht gesendete Fahrt
  int i = -1; rides::QEnt e;
  xSemaphoreTake(rides::mtx, portMAX_DELAY);
  for (uint8_t k = 0; k < rides::q.n; k++) if (!rides::q.e[k].sent) { i = k; e = rides::q.e[k]; break; }
  xSemaphoreGive(rides::mtx);
  if (i < 0) return false;
  uploading = true;
  String topic = base + "/ride/" + String(e.s.seg);
  String chunk = rides::CSV_HEAD; uint32_t parts = 0, lines = 0; bool ok = true;
  rides::Dec dec;
  bool have = rides::forEachRec(e.startAbs, e.s.seg, [&](const uint8_t *x) {
    String l = rides::recCsv(x, dec);
    if (!l.length()) return true;
    chunk += l;
    for (unsigned i = 0; i < l.length(); i++) if (l[i] == '\n') lines++;
    if (chunk.length() > 1500) {
      if (!pubWait(topic + "/points", chunk)) { ok = false; return false; }
      parts++; chunk = "";
      if (!safeToService()) { ok = false; return false; }   // losgefahren: später weiter
    }
    return true;
  });
  if (ok && chunk.length() && lines) { ok = pubWait(topic + "/points", chunk); parts++; }
  if (!ok) { uploading = false; return false; }
  String js = rides::sumJson(e.s);
  String meta = js.substring(0, js.length() - 1) + ",\"points\":" + String(lines) + ",\"points_complete\":" + String(have ? "true" : "false") + "}";
  if (!pubWait(topic + "/summary", meta)) { uploading = false; return false; }
  pubWait(base + "/ride/last", meta, true);
  String evt = "{\"event_type\":\"ride_finished\"," + meta.substring(1);
  pubWait(base + "/ride/event", evt);
  xSemaphoreTake(rides::mtx, portMAX_DELAY);
  for (uint8_t k = 0; k < rides::q.n; k++) if (rides::q.e[k].s.seg == e.s.seg) rides::q.e[k].sent = 1;
  rides::saveQueue();
  xSemaphoreGive(rides::mtx);
  logf("Fahrt %lu gesendet (%lu Messpunkte)", (unsigned long)e.s.seg, (unsigned long)lines);
  uploading = false;
  return true;
}

// ---------- Task ----------
static void task(void *) {
  uint32_t lastState = 0, lastUpd = 0;
  bool stateDue = true;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(250));
    Settings s = getCfg();
    bool want = s.mqttOn && s.mqttHost[0] && WiFi.status() == WL_CONNECTED;
    rides::homeLink = want && connected.load();          // vor jedem continue: unterwegs sicher false
    uint32_t h = hashCfg(s);
    if (!want || h != cfgHash) {
      if (cli) { stopClient(); status = s.mqttOn ? "wartet auf Heim-WLAN" : "aus"; }
      if (!want) { if (!s.mqttOn) status = "aus"; else if (!s.mqttHost[0]) status = "Server fehlt"; else status = "wartet auf Heim-WLAN"; rides::holdCheck(s, true); continue; }
      cfgHash = h;
    }
    if (!cli) startClient(s);
    if (!connected.load()) { rides::holdCheck(s, !rides::pending()); continue; }

    uint32_t ms = millis();
    if (needDisc.exchange(false)) {
      bool ok = !s.haDisc || sendDiscovery(s);
      pubWait(base + "/status", "online", true);
      publishUpdate(s);
      stateDue = true;
      if (!ok) needDisc = true;
    }
    rides::Now n = rides::sampleNow();
    if (stateDue || ms - lastState > (n.alive ? 2000u : 60000u)) { pub(base + "/state", stateJson(), 0, true); lastState = ms; stateDue = false; }

    // Firmware: einmal je Start prüfen, Stand an HA melden
    if (s.repo[0] && !updChecked && !updBusy.exchange(true)) { updChecked = true; setUpd(UPD_CHECKING, "Suche nach Updates"); startUpdTask(false); }
    if (updState.load() != lastUpdState || (updState.load() == UPD_LOADING && ms - lastUpd > 2000)) { lastUpdState = updState.load(); lastUpd = ms; publishUpdate(s); }

    if (rides::heatEvent.exchange(false)) pubWait(base + "/ride/event", "{\"event_type\":\"heat_protection\"}");

    // Fahrten senden: nur im Stand oder ohne Motor
    if ((rides::pending() && safeToService()) || forceUpload.exchange(false)) {
      while (rides::pending() && connected.load() && safeToService()) { if (!uploadOne()) break; }
      pub(base + "/state", stateJson(), 0, true);
    }
    rides::holdCheck(s, !uploading.load() && !rides::pending());
  }
}

}  // namespace ha
