# Änderungen

## 3.1.2 – 2026-12
- Fehler behoben: Eine nur halb angekommene Webanfrage (zum Beispiel, wenn das Handy beim Laden der Seite die Verbindung verliert) startete das Gateway nach 3 Sekunden neu. Betroffen sind alle Versionen bis 3.1.1

## 3.1.1 – 2026-12
- Fahrt wird nach 30 Sekunden Stillstand im Heimnetz abgeschlossen und sofort gesendet, wenn Home Assistant verbunden ist. Bisher kam sie erst beim nächsten Einschalten. Halte unterwegs teilen eine Fahrt nicht

## 3.1.0 – 2026-12
- Fahrtenbuch mit Ringspeicher: Sichern beim Anhalten und laufend während der Fahrt, Zusammenfassung der letzten 24 Fahrten bleibt immer erhalten
- Messpunkte verlustfrei gepackt (gut 8 statt 16 Byte je Sekunde)
- Home Assistant per MQTT-Discovery: 31 Werte, 3 Knöpfe, Firmware-Update, Ereignis „Fahrt beendet“ und „Hitzeschutz“
- Weboberfläche auf Deutsch, Englisch und Russisch, Namen in Home Assistant ebenfalls in drei Sprachen
- WLAN-Zeit 0 = dauerhaft an; nach Ablauf bleibt die Verbindung zum Heim-WLAN bestehen
- Firmware verschlankt: Weboberfläche gepackt, Namensdienst (.local) entfernt; eigene Aufteilung für 4 MB (512 KB Fahrtenbuch) und 16 MB; einmal per USB, danach Updates über WLAN
- Start-Grund und Absturzbericht im Protokoll, WLAN-Stromsparen aus, Heim-WLAN verbindet sich nach Abbrüchen selbst neu
- Hitzeschutz, gelernter Verbrauch, ehrliche Reichweite, Schreibzähler, optional GPS-Empfänger und Nachlauf
- Fehler behoben: Motor in der ersten Sekunde fälschlich als verbunden erkannt, eigenes WLAN ging nach 3 s aus

## 3.0.0
- Weboberfläche mit Einrichtung in drei Schritten, Updates von GitHub mit Prüfsumme und Rücksprung
