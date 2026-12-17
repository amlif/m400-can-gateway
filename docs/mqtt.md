# MQTT-Schnittstelle

Alle Themen liegen unter `<basis>/<geräte-id>/`. Die Basis ist `bafang` (in der Weboberfläche änderbar), die Geräte-ID ist `bafang_` plus die letzten 3 Byte der MAC-Adresse, zum Beispiel `bafang_a1b2c3`. Die Entitäten in Home Assistant heißen entsprechend `sensor.bafang_a1b2c3_odometer` und so weiter.

| Thema | Richtung | Gehalten (retain) | Inhalt |
|---|---|---|---|
| `status` | Gateway → | ja | `online` oder `offline` (Letzter Wille) |
| `state` | Gateway → | ja | Live-Werte als JSON, alle 2 s solange der Motor an ist, sonst alle 60 s |
| `ride/last` | Gateway → | ja | Zusammenfassung der letzten Fahrt (JSON, siehe unten) |
| `ride/event` | Gateway → | nein | `{"event_type":"ride_finished", …Zusammenfassung}` oder `{"event_type":"heat_protection"}` |
| `ride/<id>/summary` | Gateway → | nein | Zusammenfassung einer Fahrt |
| `ride/<id>/points` | Gateway → | nein | Messpunkte als CSV, in Stücken zu rund 1,5 KB, vor der Zusammenfassung |
| `update` | Gateway → | ja | Zustand des Firmware-Updates für die Update-Entität |
| `cmd` | → Gateway | nein | Befehle: `reboot`, `upload`, `demo`, `check`, `install` |

Die Discovery-Meldungen liegen unter `homeassistant/<komponente>/<geräte-id>/<objekt>/config`. Startet Home Assistant neu (`homeassistant/status` = `online`), meldet das Gateway alles erneut.

## Live-Werte (`state`)

```json
{"motor":true,"riding":true,"speed":21.4,"power":250,"battery":78,"voltage":40.12,
 "current":6.20,"cadence":72,"motor_temp":41,"controller_temp":35,"range":48,"range_est":44,
 "mode":"Original","ride_km":3.21,"odometer":512.40,"energy_kwh":5.1234,"rides":37,
 "wh_per_km":9.8,"rssi":-61,"store_pct":12,"pending":0,"bus_errors":0,"motor_writes":4,
 "heat_lock":false,"nvs_problem":false}
```

Im Modus Schnell ist `speed` immer `null`. Werte, die das Gateway gerade nicht kennt, sind `null`.

## Zusammenfassung einer Fahrt

```json
{"id":12,"boot":40,"start":1765725000,"end":1765727400,"duration_min":40.0,"moving_min":36.5,
 "distance_km":12.40,"distance_fast_km":0.00,"fast_share_pct":0,"energy_wh":118.0,"wh_per_km":9.5,
 "avg_speed_kmh":20.4,"max_speed_kmh":25.0,"battery_start":82,"battery_end":71,
 "max_motor_temp":48,"max_controller_temp":39,"avg_cadence":70,"gps":false,
 "heat_protection":false,"incomplete":false,"demo":false,"points":2190,"points_complete":true}
```

- `start`/`end` sind Unix-Zeit in Sekunden, `null` wenn das Gateway keine Uhrzeit hatte (keine Verbindung zum Heim-WLAN seit dem Einschalten und kein GPS).
- `avg_speed_kmh` und `max_speed_kmh` stammen nur aus Strecken im Modus Original.
- `points_complete` ist `false`, wenn ältere Messpunkte schon überschrieben waren.
- `demo` ist `true` für die Testfahrt über den Knopf; sie zählt nicht in Kilometerstand und Energie.

## Messpunkte (`ride/<id>/points`)

CSV, jede Nachricht beginnt bei der ersten mit zwei Kommentarzeilen:

```
# m,sekunde,kmh,ampere,volt,trittfrequenz,akku_pct,motor_c,controller_c,drehmoment
# g,sekunde,lat,lon,hoehe_m,satelliten,hdop
m,0,0.00,0.00,40.20,0,82,-99,30,0
m,1,8.40,4.10,40.05,55,82,-99,30,212
g,1,47.1234567,8.1234567,412,9,0.9
```

`sekunde` zählt ab Beginn der Fahrt. `motor_c` = -99 heißt unbekannt. `g`-Zeilen gibt es nur mit GPS-Empfänger. In Bewegung gibt es jede Sekunde einen Punkt, im Stand alle 30 s. Nur ältere Geräte mit der Standard-Aufteilung (128 KB) speichern sparsam: bei spürbarer Änderung, sonst alle 5 s.
