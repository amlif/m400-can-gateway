# M400 CAN-Gateway

**Deutsch** · [English](README.en.md) · [Русский](README.ru.md)

Ein kleines, **inoffizielles** Bastelprojekt für E-Bikes mit Bafang-M400-Motor und CAN-Display (getestet mit Steuerung CR X10B und Display DP C221.CAN).

Ein ESP32-C6 wird zwischen Motor und Display gesteckt. Er reicht alle Nachrichten durch und kann im Motor zwischen zwei Radeinstellungen umschalten: **Original** und **Schnell**. Das Display zeigt dabei immer die echte Geschwindigkeit. Bedient wird alles über eine kleine Webseite am Handy.

> [!CAUTION]
> **Nur für Privatgelände. Nutzung auf eigene Gefahr.**
> Ein Pedelec darf im öffentlichen Straßenverkehr nur bis 25 km/h unterstützen. Im Modus **Schnell** unterstützt der Motor länger. Damit ist das Rad kein Fahrrad mehr im Sinne des Gesetzes: Auf öffentlichen Wegen fehlen dann Zulassung, Versicherung und Führerschein. Das kann eine Straftat sein, und bei einem Unfall haftest du selbst. Für die Straße immer **Original** einstellen.
> Es gibt **keinerlei Garantie und keine Haftung**, siehe [Rechtliches](#rechtliches).

## Was es kann

- Umschalten zwischen Original und Schnell, nur im Stand und mit Kontrolle, ob der Motor die Werte übernommen hat
- echte Geschwindigkeit, Strecke und Reichweite im Display
- Fahrtenbuch mit Strecke, Zeit, Energie und Akku
- auf Wunsch Anbindung an Home Assistant über MQTT
- Updates über WLAN, Webseite auf Deutsch, Englisch und Russisch

## Was du brauchst

- ein ESP32-C6-Board mit 4 MB oder 16 MB Speicher
- zwei CAN-Module WCMCU-230 (SN65HVD230)
- einen Spannungswandler HW-788 (7–100 V auf 5 V) und eine Sicherung 500 mA
- eine 5-polige Bafang-Verlängerung, die aufgeschnitten wird
- Lötkolben, Multimeter und etwas Erfahrung mit Elektronik

Die genaue Liste, den Schaltplan und alle Schritte findest du in der **[Bauanleitung](hardware/bauanleitung.html)** und im **[Schaltplan](hardware/schaltplan.html)**. Ein Gehäuse zum Drucken liegt in [`enclosure/`](enclosure/).

## So geht's

1. **Bauen** nach der Bauanleitung. Vorher am Rad messen, wie dein Rad den Plus-Anschluss schaltet. Davon hängt ab, wie der Wandler angeschlossen wird.
2. **Firmware aufspielen**, einmal per USB: Aus dem [neuesten Release](../../releases/latest) die Datei `bafang-gateway-4mb-komplett.bin` (oder `-16mb-`) laden und ab Adresse `0x0` aufspielen. Das geht direkt im Browser, ohne Programm zu installieren: in **Chrome oder Edge** die Seite [esptool-js](https://espressif.github.io/esptool-js/) öffnen (Firefox und Safari können das nicht).
3. **Einrichten:** Mit dem Handy ins WLAN **Bafang-GW-…** gehen und `http://192.168.4.1` öffnen. Die Seite führt in drei Schritten durch: Passwort festlegen, Originalwerte aus dem Motor übernehmen, Wunschgeschwindigkeit eintragen.

Spätere Updates gehen über die Webseite: unter „Verbindung“ das GitHub-Projekt `amlif/m400-can-gateway` eintragen. **Nie ein USB-Kabel anstecken, solange das Gateway am Rad hängt.**

Home Assistant: siehe [`homeassistant/`](homeassistant/) und [`docs/mqtt.md`](docs/mqtt.md). Firmware selbst bauen: siehe [`firmware/README.md`](firmware/README.md).

## Stand

Am Schreibtisch ausführlich getestet, auch mit einem Dauertest über 7 Stunden. Am Prototyp-Rad angeschlossen und funktionsfähig. Längere Fahrerfahrung und andere Räder fehlen noch. Rückmeldungen über Issues sind willkommen.

## Rechtliches

**Haftungsausschluss.** Dies ist ein privates Bastelprojekt. Es wird so bereitgestellt, wie es ist. Nachbau, Einbau und Nutzung erfolgen ausschließlich auf eigene Gefahr und eigene Verantwortung.

- **Keine Garantie oder Gewährleistung:** weder für die Funktion noch für die Richtigkeit der Anleitung oder die Eignung für dein Rad.
- **Keine Haftung**, soweit gesetzlich zulässig: für keine Schäden an Rad, Motor, Akku oder anderen Sachen, für keine Unfälle oder Verletzungen, für keine Bußgelder und für keinen Verlust von Garantie oder Versicherungsschutz.
- **Elektrik:** Arbeiten am Akku und an der Fahrrad-Elektrik können Kurzschlüsse und Brände verursachen.
- **Gesetze:** Für die Einhaltung der Verkehrsregeln bist allein du verantwortlich.
- **Keine Verbindung zu Bafang:** Bafang ist eine Marke ihres Inhabers. Dieses Projekt ist nicht von Bafang und wird von Bafang weder unterstützt noch geprüft.

Das CAN-Protokoll stammt aus dem Projekt [OpenBafangTool](https://github.com/andrey-pr/OpenBafangTool) (MIT), siehe [THIRD_PARTY.md](THIRD_PARTY.md). Lizenz: [MIT](LICENSE). Auch sie schließt jede Gewährleistung und Haftung aus.
