# Home Assistant

Das Gateway meldet sich per MQTT-Discovery selbst an. Du brauchst nur einen MQTT-Server (zum Beispiel das Add-on *Mosquitto broker*) und trägst ihn im Gateway unter *Verbindung → Home Assistant (MQTT)* ein. Am besten legst du dafür in Home Assistant einen eigenen Benutzer an, etwa `ebike`, mit der Option „nur lokal anmelden“.

Danach erscheint unter *Einstellungen → Geräte → MQTT* ein Gerät mit dem Namen, den du im Gateway vergeben hast.

In allen Beispielen steht `bafang_xxxxxx` für deine Geräte-ID. Du findest sie in der Weboberfläche des Gateways unter *Verbindung → Home Assistant* oder in den Entitäts-IDs des Geräts.

| Datei | Was es ist | Einbinden |
|---|---|---|
| [`blueprints/ride_finished_notify.yaml`](blueprints/ride_finished_notify.yaml) | Benachrichtigung nach jeder Fahrt | *Einstellungen → Automationen → Blueprints → Blueprint importieren*, Adresse der Datei auf GitHub einfügen |
| [`blueprints/heat_protection_notify.yaml`](blueprints/heat_protection_notify.yaml) | Meldung, wenn der Hitzeschutz eingreift | wie oben |
| [`dashboard.yaml`](dashboard.yaml) | Dashboard-Ansicht „E-Bike“ nur mit Standardkarten | Dashboard bearbeiten → *Rohdaten-Editor*, Ansicht einfügen, `bafang_xxxxxx` ersetzen |
| [`statistik.yaml`](statistik.yaml) | Kilometer und Energie je Woche, Monat, Jahr | als Paket in `configuration.yaml` oder die Zähler per Oberfläche anlegen (*Helfer → Verbrauchszähler*) |

## Energie-Dashboard

`sensor.bafang_xxxxxx_energy_total` (kWh, steigend) kannst du unter *Einstellungen → Dashboards → Energie → Einzelne Geräte* eintragen. Dann siehst du, was das Rad an Akkuenergie verbraucht hat.

## Karte der Fahrten

Ohne GPS-Empfänger im Gateway kommt die Strecke vom Handy: Die Companion-App liefert ihre Positionen ohnehin. Die Karte im Dashboard-Beispiel zeigt den Verlauf deines Handys der letzten Stunden. Mit GPS-Empfänger stecken die Positionen in den Messpunkten jeder Fahrt (`ride/<id>/points`, siehe [docs/mqtt.md](../docs/mqtt.md)) und lassen sich zum Beispiel als GPX-Datei weiterverarbeiten.

## Ereignis „Fahrt beendet“

`event.bafang_xxxxxx_ride` löst nach jeder hochgeladenen Fahrt aus. Die Attribute enthalten die ganze Zusammenfassung: `distance_km`, `duration_min`, `energy_wh`, `wh_per_km`, `avg_speed_kmh`, `battery_start`, `battery_end`, `demo` und mehr. Damit lassen sich eigene Automationen bauen, etwa ein Wartungszähler oder das Ladegerät nach der Fahrt einschalten.
