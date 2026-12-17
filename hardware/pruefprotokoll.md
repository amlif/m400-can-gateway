# Bafang-Gateway – Prüfprotokoll (Ingenieursprüfung)

Zweck: Jede technische Aussage in Schaltplan, Anleitung und Firmware wird einzeln gegengeprüft.
Jeder Punkt hat eine Quelle und einen Status.

Status-Zeichen:
- **OK** = geprüft, Quelle genannt
- **KORRIGIERT** = Fehler gefunden und behoben
- **NEU** = Verbesserung ergänzt
- **MESSEN** = kann nur am Rad geklärt werden
- **ANNAHME** = nicht prüfbar, sicherer Weg gewählt

Prüfung vom 12.12.2026.

---

## 1. Spannungsversorgung

| Nr | Prüfpunkt | Rechnung / Quelle | Status |
|----|-----------|-------------------|--------|
| 1.1 | Akkuspannung | 36-V-System, voll geladen 42 V (10 Zellen × 4,2 V) | OK |
| 1.2 | U1 R-78HB5.0-0.5 Eingangsbereich | Datenblatt RECOM: 9–72 V, absolut max. 75 V, 0,5 A. Reserve zu 42 V: 30 V | OK |
| 1.2a | U1 AliExpress-Modul HW-788 7–100 V auf 5 V (12.12., AliExpress-Angebot 1005009202602330) | Nur Verkäuferangaben: 7–100 V Eingang (mind. 2 V über Ausgang), 5 V / 2 A, 25,8 × 16,5 mm laut Maßbild, Chip-Aufdruck auf Bild „L5101“. EN-Eingang muss laut Verkäuferbild mit VIN+ verbunden werden, sonst kein Ausgang. Mit Zugabe 26 mm, passt in Innenbreite 30,2 mm. Kein Datenblatt, Chip unbekannt. Reserve zu 42 V laut Angabe 58 V | ANNAHME: bei Lieferung Chip-Aufdruck ablesen, Ausgang ohne Last am Netzteil (oder Akku) messen, erst dann einbauen |
| 1.3 | Alternative LM2596HV | HV-Version bis 60 V Eingang. Größer (ca. 43 × 21 mm), passt nicht ins jetzige Gehäuse | OK, Hinweis ergänzt |
| 1.4 | TSR 1-2450 aus der ersten Vorgabe | nur bis 36 V → ungeeignet | OK |
| 1.5 | Strombedarf | ESP mit WLAN-Spitzen bis ca. 350 mA bei 3,3 V, CAN-Module 2 × max. 17 mA. Am 5-V-Ausgang unter 0,45 A → U1 mit 0,5 A reicht knapp, im Mittel weit darunter | OK |
| 1.6 | Strom am Akku | ca. 1,5 W / 36 V ≈ 40 mA Spitze, im Mittel ca. 15–25 mA | OK |
| 1.7a | F1 Bauform | Kabelhalter 5 × 20 ist ca. 70 mm lang, passt nicht ins Gehäuse → 3,6 × 10 mm mit Drähten, eingelötet, Schrumpfschlauch | KORRIGIERT (12.12.) |
| 1.7 | F1 500 mA flink | 10-fache Reserve zum Betriebsstrom, schützt die dünne Abzweigleitung bei Kurzschluss | OK |
| 1.8 | D1 1N5819 Sperrspannung | sitzt hinter U1, sieht höchstens 5 V. 1N5819 kann 40 V | OK |
| 1.9 | D1 Spannungsabfall | ca. 0,3–0,45 V → ca. 4,6 V am ESP-Pin 5V; der 3,3-V-Regler des DevKits braucht weniger Abstand | OK |
| 1.10 | D1 Einbaurichtung | Ring (Kathode) zum ESP | OK |
| 1.11 | USB und Akku gleichzeitig | Ob das jeweilige DevKit eine Diode zwischen USB und 5V hat, ist ungeklärt (Nachbauten verschieden) | ANNAHME: Test am Rad ohne USB, alles über die Webseite. Anleitung angepasst |
| 1.12 | Verpolung am Eingang | Higo-Stecker ist verpolsicher, kein eigener Schutz nötig | OK |
| 1.13 | Ruhestrom an P+ | P+ kann dauerhaft Spannung führen; seit 12.12. egal, weil U1 per EN über PL abschaltet (Abschnitt 2) | ERLEDIGT durch Abschnitt 2 |

## 2. Variante B: Abschaltung mit dem Rad über EN von U1 (12.12.)

Gilt nur für Räder, an denen P+ auch ausgeschaltet volle Akkuspannung führt. Am Prototyp schaltet das Rad P+ selbst, dort wird Variante A gebaut (Abschnitt 7).

Schaltung: PL → R1 10 kΩ → EN von U1 (HW-788); R2 100 kΩ von EN nach GND. VIN+ von U1 direkt hinter F1.

| Nr | Punkt | Rechnung / Quelle | Ergebnis |
|---|---|---|---|
| 2.1 | EN-Spannungsfestigkeit | Verkäufer: EN wird im Normalbetrieb an VIN+ (bis 100 V) gelegt → EN verträgt Eingangsspannung. Kein Datenblatt | OK (Verkäuferangabe) |
| 2.2 | EN-Pegel bei PL = 42 V | Teiler 100k/(10k+100k) → 38 V ≤ VIN | OK |
| 2.3 | EN-Pegel bei kleiner PL-Spannung, z. B. 5 V | 4,5 V; vergleichbare Regler schalten ab ca. 1–1,4 V ein (Pololu D36V28F, Pimoroni) – Schwelle des HW-788 unbekannt | MESSEN (Plan Phase 5, U1-Einzeltest) |
| 2.4 | Last auf PL | 42 V / 110 kΩ = 0,38 mA, falls EN intern auf wenige Volt klemmt höchstens (42 − 5)/10k = 3,7 mA, 0,14 W an R1 (0,25 W) | OK |
| 2.5 | Aus-Zustand | PL 0 V, R2 zieht EN auf GND → U1 aus. Leerlauf laut Verkäufer 1 mA gilt nur für EN an; Abschaltstrom unbekannt | MESSEN (Plan Phase 5) |
| 2.6 | Warum Pflicht | Dauerbetrieb: 1 mA Leerlauf ≈ 9 Ah/Jahr plus ESP + Module ≈ 0,2–0,4 W → Akku in Wochen leer | OK |
| 2.7 | PL-Verhalten am Rad | aus ≈ 0 V, an ≥ einige Volt erwartet, modellabhängig | MESSEN (Plan Phase 4) |
| 2.8 | Wegfall Option A | Q1, Q2 (TO-220), ZD1, R1–R4 alt entfallen; R1/R2 jetzt neu belegt (10k/100k). RECOM-Alternative ohne EN nicht mehr gleichwertig | OK |
| 2.9 | Platz im Gehäuse | R1, R2 bedrahtet mit Schrumpfschlauch an den Leitungen, kein Platzbedarf auf dem Boden | OK |

## 2a. Gehäuse (12.12.)

| Nr | Prüfpunkt | Rechnung / Quelle | Status |
|----|-----------|-------------------|--------|
| 2a.1 | CAN-Modul VP230 | AliExpress-Beschreibung: 28 × 11 × 11,5 mm (Höhe mit Stiftleiste). Alte Annahme 12 × 16 war falsch | KORRIGIERT: Module liegen quer. 12.12.: gerechnet mit Zugabe 12 × 29 mm, deshalb Außenbreite 35, innen 30,2 mm (0,6 mm Luft gefordert, 1,2 mm vorhanden) |
| 2a.2 | Außenmaß | OpenSCAD 12.12. neu gerechnet mit ESP 60 × 26 und 12 mm Stifthöhe: 118,5 × 36,6 × 25 mm (Deckel 121,4 × 39,5), Innenhöhe 17,4 mm (Deckel 3 mm wegen Senkung), Stiftspitze 15,6 mm (ESP auf 2 mm Klebeband). Vorher 114,8 × 35 × 22 mm, Innenhöhe 15,4 mm, STL ein geschlossener Körper, Bestückungsbild ohne Überschneidung | OK |
| 2a.3c | Kabeldurchführung (12.12.) | Kabel 3,0 mm gemessen. Schlitz und Halbkreis im Deckel 3,2 mm (0,1 mm Luft je Seite, eng für Dichtheit). Zugentlastung auf 9 mm erhöht, damit die Verschlusszunge am Deckel kurz und stabil bleibt (vorher wäre sie bei 3 mm Breite fast 12 mm hoch gewesen). Bei zu eng: Schlitz mit Feile/Bohrer 3,5 nacharbeiten oder cable_d 3.4 | OK, nach Druck probestecken |
| 2a.3b | ESP-Auflage (12.12.) | Das verwendete Board hat keine Befestigungslöcher. Stützzylinder entfernt, ESP auf 2 mm Schaumklebeband, Längsanschlag durch Stege vor und hinter dem ESP. Höhe: 2 + 1,6 + 12 = 15,6 mm bei 18,4 innen | OK |
| 2a.5 | Kabel einseitig, Deckel (12.12.) | Beide Kabel an einer Stirnseite (Abstand 6 mm), CAN 0, CAN 1, Wandler dort; ESP-Antenne am freien Ende. Durchschleifleitungen P+, GND, PL kurz an der Einführung. Montage mit Einführung nach unten + Tropfschlaufe | OK |
| 2a.6 | Dichtung | Nut 1,6 breit × 1,8 tief, Feder 1,0 × 0,7 → Restspalt 1,1 mm, 1,5-mm-Schnur ca. 27 % gequetscht (üblich 20–30 %). Wand dafür 3,2 mm (je 0,8 mm neben der Nut = 2 Druckbahnen). Deckelrand greift 3 mm außen über (0,25 mm Luft), Regen läuft außen ab | OK, nach Druck mit Schnur probeschließen |
| 2a.7 | Verrasten statt Schrauben | Abgelehnt: Rasthaken pressen die Dichtung nicht definiert an, PETG-Haken ermüden durch Vibration. Bleibt bei 4 Schrauben | OK |
| 2a.8 | Schrauben | M3 Standard: Dom 7,5 mm, Kernloch 2,6 selbstschneidend oder 4,0 für Einschmelzmutter, Durchgang 3,4. M4 per Schalter screw = "M4": Dom 9 mm, Zugentlastung rückt automatisch hinter die Dome, Gehäuse 134,4 lang. Beide Varianten gerechnet, geschlossener Körper. Senkung im Deckel entfernt (ließ nur 0,4 mm Material unter dem Kopf) | ÜBERHOLT durch 2a.10 |
| 2a.10 | Senkkopf + Eckdome (12.12.) | Senkung 90° für ISO 10642: M3 Ø 6,9 (Kopf max. 6,72), 1,75 tief; M4 Ø 9,2, 2,35 tief. Deckel dafür automatisch 3,0 (M3) bzw. 3,6 mm (M4), unter dem Kegel bleiben 1,25 mm. Kegel liegt beim Druck auf dem Bett, 45° ohne Stützen. Innenhöhe M3 17,4 mm, Stiftspitze ESP 15,6 → 1,8 mm Luft; M4 16,8 → 1,2 mm. Dome per Hülle mit beiden Wänden zum Eckblock verbunden, kein Spalt in der Ecke; Abstand zur Dichtnut 0,3 mm (Nut nicht angeschnitten). Beide Varianten gerechnet, geschlossener Körper | OK |
| 2a.9 | Kondenswasser | Nicht hermetisch verlassen: Platinenschutzlack auf alle Platinen (USB/Funkmodul abkleben) | ANNAHME, Hinweis in Anleitung |
| 2a.11 | Kürzen am Antennenende (12.12.) | ESP passt NICHT zwischen die Dome: Lücke zwischen den Domen 30,2 − 2 × 6 = 18,2 mm, Platine 26 mm. Umgesetzt: Steg + Spalt hinter dem ESP entfernt (ESP hält mit Klebeband), Dom selbstschneidend 6,5 statt 7,5 mm (1,95 mm Wand um 2,6-mm-Loch, Dom im Eckblock gestützt), ESP-Ende 0,5 mm vor den Domen. Länge 126,9 → 123,9 mm (−3 mm). Mit Einschmelzmuttern bleibt der Dom 7,5 → 125,9 mm. Alle 4 Varianten (M3/M4, mit/ohne Einsatz) gerechnet, geschlossener Körper | OK |
| 2a.12 | Antenne zwischen den Domen (12.12.) | Gemessen: Funkmodul mit Antenne steht 5 mm über das Platinenende, ist schmaler. Platine also 55 mm. Breite des Moduls ANGENOMMEN 18 mm (ESP32-C6-WROOM-1), Dicke 3,2. Dome am Antennenende bis 7,3 mm über Boden (Klebeband 2 + Platine 1,6 + Modul 3,2 + 0,5) auf Ø 5,7 verjüngt, ragen dort 5,6 mm in den Raum → Lücke 19 mm für 18-mm-Modul (0,5 Luft je Seite); 45°-Übergang zum vollen Dom, druckt ohne Stützen. Schraubloch erst ab 7,3 mm: Gewindelänge darüber 10,1 mm, M3 × 12 braucht 9. Platinenende 0,5 mm vor dem Domfuß, Stiftleisten (Annahme: enden 1 mm vor Platinenende) 1,1 mm vor dem vollen Dom. Länge 123,9 → 118,5 mm (−5,4). Variante M4 mit Einschmelzmutter: Dom zu dick, fällt automatisch auf alte Form zurück (133,4 mm). Alle 4 Varianten gerechnet, geschlossener Körper | OK (Modulbreite 18 mm bestätigt 12.12.), Stiftende nachmessen |
| 2a.13 | Andere Anordnung (12.12.) | Geprüft: (1) CAN-Module hochkant in Schlitzen: −13,6 mm → 104,9 × 36,6 × 25, Volumen −11 %. Gebaut als Schalter can_upright, Ordner gehaeuse/varianten/can_stehend. Annahmen: Moduldicke stehend 4,5 mm, Lötpunkte an der oberen Kante. (2) zusätzlich Stifte am ESP auf ca. 3 mm kürzen: Höhe 20,5 statt 25 (Schraube M3 × 8), Volumen −27 %, gerechnet, nicht als Datei abgelegt. (3) Wandler hochkant: würde ca. 7 mm sparen, braucht aber 17,5 mm Innenhöhe (vorhanden 17,4) und echte Kondensatorhöhe → erst nach Messung. (4) CAN-Module neben den ESP: Breite +8 mm, Länge −20 mm, Volumen gleich → kein Gewinn. (5) Teile über/unter dem ESP stapeln: scheitert an 12-mm-Stiften und freier Antenne, Verdrahtung schlecht → verworfen | Geprüft |
| 2a.14 | Wandler vorn (12.12.) | Schalter dc_first: Wandler direkt hinter der Kabeleinführung, CAN-Module stehend dahinter vor dem ESP. Länge unverändert 104,9 mm. Dome Kabelseite reichen 6 mm in den Raum, Wandler beginnt 7 mm hinter der Wand → frei. Wandler-Höhe 7 mm ANGENOMMEN, darüber ca. 10 mm für CAN-Leitungen. Alle 4 Schraubvarianten gerechnet, geschlossener Körper. Abgelegt in gehaeuse/varianten/wandler_vorn mit eigener .scad | OK, Wandlerhöhe nachmessen |
| 2a.15 | CAN-Modul WCMCU-230 (12.12.) | Verkäuferbilder: SN65HVD230 (Aufdruck VP230), 16,1 × 14,5 mm, 6 Lötpunkte 3V3/GND/CTX/CRX/CANH/CANL in einer Reihe an der 16-mm-Kante, R2 = „121“ = 120 Ω Abschluss (Regel 4b gilt), kein Pull-up an CTX erkennbar → R5/R6 bleiben. Stehend mit Lötpunkten oben, Höhe 14,5 (+0,3 Zugabe), Innenhöhe 17,4 → 2,6 mm über dem Modul: Drähte flach anlöten (Hinweis in Anleitung). Führungsschlitze an die Modulenden verlegt (vorher nur an der Wand, hätten das 16-mm-Modul nicht gehalten). Gehäuselänge stehend unverändert 104,9. Liegend nebeneinander verworfen (nur 0,6 mm Luft je Seite) | OK, Moduldicke und Höhe nachmessen |
| 2a.16 | CAN-Module seitlich (12.12.) | Module um 90° gedreht, Rückseite an linker/rechter Wand (Schalter can_side). Innenbreite 30,2 − 2 × 5,0 (Platine+Chip+Lötstellen+Band) = 20,2 frei → Wandler 17 breit passt gedreht dazwischen (je ~1,6 mm Luft). Zone = max(Wandler 26, Modul 16,5) → Länge 101,5 mm (−3,4 ggü. stehend quer), Höhe unverändert 25. Anschläge vorn/hinten je Modul; alle 4 Schraubvarianten gerendert, STL dicht. Ordner varianten/can_seitlich | OK, Moduldicke ab Rückseite nachmessen |
| 2a.17 | Wandler stehend (12.12., H 27) | Schalter dc_stand: Wandler hochkant quer direkt hinter den seitlichen CAN-Modulen, Bauteile (Annahme 18 mm breit, 5,4 hoch) ragen in die Lücke zwischen den Modulen (20,2 frei). Stehhöhe 17 + 0,5 ≤ Innenhöhe 19,4 → ca. 2 mm Luft; CAN-Module 4,6 mm Luft. Länge 96,6 mm (−4,9 ggü. can_seitlich). Halt: hintere CAN-Anschläge + 5-mm-Steg + Heißkleber. Alle 4 Schraubvarianten gerendert, STL dicht. Ordner varianten/wandler_stehend. Verkäuferangabe HW-788: Leerlaufstrom 1 mA (bei EN an, ohne Last), 25,8 × 16,5 mm | OK, Bauteilbereich Wandler nachmessen |
| 2a.18 | Druckbarkeit (12.12., Bambu „schwebende Regionen“) | Eigene Prüfung der STL: alle nach unten zeigenden Flächen über dem Bett. Gefunden: Boden über den Längsschienen 3050 mm² bei z = 3 (schwebend) und flache Decke im Kabelbindertunnel 38 mm². Fix: Sockel volle Grundfläche, Kabelbinderkanäle quer = 5,5-mm-Brücken; Tunnel mit 45°-Dach. Endgültige Hauptdatei = can_side + dc_stand + H 27 | OK nach Neuberechnung |
| 2a.19 | Sockel weg, Kerben (12.12.) | Sockel 3 mm und Kanäle entfallen, Boden 1,6 → 1,2 mm (6 Schichten à 0,2), Innenhöhe bleibt 19,4 → H 27 → 23,6. Kabelbinder um Gehäuse + Rahmen: je 2 Kerben 5,5 breit, 1,5 tief in Deckeloberseite/Boden, 2,0 in die Seite (Wand 3,2 → 1,2 Rest; Deckelplatte 3,0 → 1,5 Rest), Lage bei 28 % und 72 % der Länge, weit weg von den Senkschrauben (Asserts). Kerbdach = 2 mm Kragung über 5,5 mm, druckbar ohne Stützen | OK nach Neuberechnung |
| 2a.20 | Kerben als Schrägschnitt (12.12.) | Kerbe = Schräge von Außenkante zu Außenkante, Schenkel 1,8 × 1,8 mm (45°), Tiefe senkrecht zur Schräge 1,27 mm für Kabelbinder ca. 1,2 mm dick. Kein flacher Überhang mehr. Restwand 3,2 − 1,8 = 1,4, Deckel 3,0 − 1,8 = 1,2 | OK nach Neuberechnung |
| 2a.21 | Bambu meldet erneut schwebende Regionen (12.12.) | Eigene Schichtprüfung (0,2 mm, Inseln ohne Material darunter, Gegenprobe mit absichtlich schwebendem Würfel erkannt): 0 Inseln. Gefunden nur Naht Deckelplatte/Rand (0,01 mm Überlappung, Flächen ohne Größe) → Platte und Rand jetzt aus einem Stück. Restliche Schrägen 45° (Tunnel, Domfüße) | OK; falls Bambu weiter meldet: Bildschirmfoto der markierten Stelle |
| 2a.3 | Höhe ESP mit Stiftleisten | DevKit mit eingelöteten Stiftleisten (Pins ca. 8 mm unter der Platine) passt nicht auf 3-mm-Füßchen | OK (12.12.): Drähte werden direkt angelötet, ohne Stiftleisten unter dem ESP |
| 2a.4 | Maße aller Teile | nur Angebotsangaben | MESSEN bei Lieferung, dann Gehäuse final |

## 3. CAN-Teil

| Nr | Prüfpunkt | Rechnung / Quelle | Status |
|----|-----------|-------------------|--------|
| 3.1 | SN65HVD230 an 3,3 V | Datenblatt TI SLOS346: Versorgung 3,0–3,6 V, Eingangsschwelle D high ≥ 2 V | OK |
| 3.2 | Stromaufnahme CAN-Module | Datenblatt: je 10 mA typisch, 17 mA max. Im alten Plan stand „zusammen unter 20 mA“ | KORRIGIERT: „zusammen bis 34 mA“ |
| 3.3 | Sendeeingang D (CTX) beim Start | Datenblatt nennt keinen eingebauten Pull-up. Während Reset und Flashen ist der ESP-Pin offen → Modul kann zufällig „dominant“ senden und den Bus stören | NEU: R5 und R6 10 kΩ von CTX nach 3,3 V |
| 3.4 | TJA1050 | braucht 5 V, Eingang high ab 0,7 × VCC = 3,5 V → 3,3 V vom ESP reicht nicht sicher | OK, Option B aus dem Plan entfernt (verwirrt nur) |
| 3.5 | Bitrate | 250 kbit/s laut OpenBafangTool | MESSEN (Plan Phase 3, Mitschnitt) |
| 3.6 | Abschlusswiderstände | Messlogik im alten Text unvollständig: Fall „offen / sehr hoch“ fehlte | KORRIGIERT: 3 Fälle in Anleitung und Schaltplan |
| 3.7 | Nur ein Abschluss auf einer Bushälfte | Wenn das Gerät selbst keinen hat, gibt es auf dieser Hälfte nur R120 vom Modul. Bei unter 2 m Leitung und 250 kbit/s in der Praxis unkritisch, Kontrolle über Fehlerzähler auf der Webseite | OK mit Kontrolle |
| 3.8 | Pinbelegung Higo-Stecker | Farben und Pins nicht einheitlich dokumentiert | MESSEN (Plan Phase 1), nie nach Farbe raten |

## 4. ESP32-C6 Pins

| Nr | Prüfpunkt | Rechnung / Quelle | Status |
|----|-----------|-------------------|--------|
| 4.1 | GPIO 4 und 5 | Strapping-Pins MTMS/MTDI, steuern nur SDIO-Taktflanke. Für unseren Betrieb egal (Espressif DevKitC-1 Guide) | OK |
| 4.2 | Pull-up R5 an GPIO 4 | Pegel high beim Start ist auch für MTMS unkritisch | OK |
| 4.3 | GPIO 8, 9, 15 | Boot-Modus und JTAG → nicht benutzt | OK |
| 4.4 | GPIO 12, 13 | USB → nicht benutzt | OK |
| 4.5 | GPIO 2 Modus | Firmware: INPUT_PULLUP, Schalter gegen GND. Schaltermodus: zu = offen, auf = 25 km/h. Kabelbruch = 25 km/h | OK, fehlersicher |
| 4.6 | LED | eingebaute RGB-LED des DevKits (RGB_BUILTIN) | OK |

## 5. Firmware

| Nr | Prüfpunkt | Quelle | Status |
|----|-----------|--------|--------|
| 5.1 | Kompiliert | arduino-cli, Core esp32 4.0.0, 58 % Programmspeicher, eigene Dateien ohne Warnung | OK |
| 5.2 | Pins in Firmware = Schaltplan | PIN_MOTOR_TX 4, RX 5, DISPLAY_TX 6, RX 7, MODE 2 | OK |
| 5.3 | Protokoll-Bytes | OpenBafangTool-Quelltext | OK (Quelle), MESSEN am Rad |
| 5.4 | Umfang schreiben nur im Stand | Firmware prüft Geschwindigkeit | OK |
| 5.5 | Kilometerzähler im Display | ob er der umgerechneten Geschwindigkeit folgt | MESSEN (Plan Phase 7) |
| 5.6 | Firmware 3.0 (13.12.) kompiliert | arduino-cli, Core esp32 4.0.0, 1 429 051 Byte = 72 % Programmspeicher, 18 % RAM. Einzige Warnung: alter TWAI-Treiber (wie in 2.0) | OK |
| 5.7 | Fehler in 2.0 behoben | 2.0 schrieb nur den Umfang und schon vor der Einrichtung einen Standardwert in den Motor. 3.0 schreibt nichts, bevor das Rad auf der Webseite übernommen ist, und dann immer den ganzen Datensatz aus Grenze, Zollgröße und Umfang, mit Gegenprobe | KORRIGIERT |
| 5.8 | Radtabelle | Zollgrößen, Codes und erlaubte Umfang-Bereiche aus OpenBafangTool (BafangCanConstants.ts, WheelDiameterTable). Ob der Motor Werte außerhalb ablehnt, ist nicht gemessen; die Firmware bleibt immer innerhalb | OK (Quelle), MESSEN am Rad |
| 5.9 | Berechnung Schnell-Modus | Programmtest mit dem echten C-Code, 228 Fälle: 29 Zoll 2249 mm bei 35 km/h → 24 Zoll 1606 mm; 45 → 17 Zoll 1249 mm; 60 → 14 Zoll 937 mm; 24, 25 und 61 km/h werden abgelehnt. Webseiten-Vorschau rechnet in allen 228 Fällen identisch | OK |
| 5.10 | Display zeigt echte Geschwindigkeit | Faktor echter Umfang / eingetragener Umfang auf Geschwindigkeit, Tagesstrecke, Reichweite. Bei Original genau 1. Für 28 Zoll 2249 mm: 30 km/h → 24 Zoll 1874 mm, 35 → 24 Zoll 1606, 40 → 24 Zoll 1406, 45 → 17 Zoll 1249 | OK (Rechnung), MESSEN am Rad mit GPS |
| 5.11 | Methode „Grenze direkt“ | Test 13.12.: Die Motor-Firmware lässt keine höhere Grenze zu. Methode aus Webseite und Firmware entfernt, alte Einstellung wird ignoriert | ENTFALLEN |
| 5.12 | Update von GitHub | TLS mit eingebautem Zertifikatsbündel, Prüfsumme SHA-256 aus der GitHub-Angabe, nur im Stand, nur mit Gerätepasswort, automatischer Rücksprung, wenn die neue Firmware keine 10 s läuft | OK (Code), MESSEN mit echtem Release |
| 5.13 | Webseite | Browsertest mit nachgebautem Gateway in Handybreite: Einrichtung, Passwort und Anmeldung, falsches Passwort, Rad lesen, falscher Umfang abgelehnt, Vorschau, Umschalten, Diagnose. Keine Fehler in der Konsole | OK |

## 6. Anleitung

| Nr | Prüfpunkt | Status |
|----|-----------|--------|
| 6.1 | Kopfzeile sagte „noch nicht kompiliert“ | KORRIGIERT |
| 6.2 | Test am Rad mit USB am Laptop | KORRIGIERT: Test über die Webseite, USB nur bei abgezogenem Gateway |
| 6.3 | Fehlersuche verwies auf serielle Befehle bei laufendem Rad | KORRIGIERT: Webseite |
| 6.4 | Bauteile ohne Kennzeichen | KORRIGIERT: jedes Teil hat jetzt ein Kurzzeichen (X1, A1, T0 …) in Schaltplan, Stückliste, Lötschritten |
| 6.5 | Anleitung auf Firmware 3.0 (13.12.) | KORRIGIERT: Betriebsarten Original/Schnell, nur Methode Umfang, Einrichtung in drei Schritten, neue Seitennamen, Update von GitHub, Lampe weiß, Fehlersuche |

## 7. Aufbau am Prototyp-Rad (16.12.2026)

Rad: Bafang M400, Steuerung CR X10B, Display DP C221.CAN. Gebaut als Variante A: EN von U1 an VIN+, PL nur durchgeschleift, ohne R1, R2, R6 und D1. Gateway läuft am Rad mit Firmware 3.1.0, Motor erkannt, Busfehler 0.

| Nr | Prüfpunkt | Rechnung / Quelle | Status |
|----|-----------|-------------------|--------|
| 7.1 | P+ geschaltet? | Messung: P+ gegen GND bei Rad aus etwas über 3 V, an 36 V. P+ führt im Stand keine Akkuspannung, Abschnitt 2 (Variante B) ist an diesem Rad nicht nötig | OK (Messung) |
| 7.2 | U1 bei Rad aus | HW-788 laut Verkäufer ab 7 V Eingang → bei 3 V kein geregelter Ausgang. Start-Grund nach mehreren Einschaltvorgängen „Strom eingeschaltet“, nie „Spannung eingebrochen“ | MESSEN beim Aufbau: Pin 5V bei Rad aus ≈ 0 V, WLAN des Gateways verschwindet |
| 7.3 | EN an VIN+ | Verkäuferangabe: EN muss an VIN+, sonst kein Ausgang; verträgt Eingangsspannung (2.1) | OK |
| 7.4 | GPIO 4 beim Start ohne R5 | ESP32-C6 Datenblatt v1.6, Tabelle 2-1, Pin 10 MTMS (GPIO4): „At Reset IE“, „After Reset IE“, also kein Pull-up und kein Pull-down. Der Pin hängt offen, bis die Firmware den CAN-Treiber startet → T0 kann in dieser Zeit den Motorbus stören. Am Prototyp bisher keine Störung beobachtet | NEU: R5 empfohlen; ohne R5 10× aus/ein ohne Display-Fehler prüfen |
| 7.5 | GPIO 6 beim Start ohne R6 | Datenblatt Tabelle 2-1, Pin 12 MTCK (GPIO6): „At Reset“ leer, „After Reset IE, WPU“ (Fußnote 5: bei EFUSE_DIS_PAD_JTAG = 0, Standard). Nur während des Reset selbst offen, danach interner Pull-up | OK, R6 entfällt |
| 7.6 | Ohne D1 | ESP bekommt 5,0 statt ca. 4,6 V, unkritisch. USB am Rad würde in den Ausgang von U1 zurückspeisen | OK mit Regel: nie USB am Rad |
| 7.7 | F1 | Ohne Sicherung schützt bei einem Kurzschluss hinter dem Abgriff nur, was in Steuerung oder Akku sitzt (nicht bekannt). Leitung 0,25 mm² könnte durchbrennen | Pflicht |
| 7.8 | Firmware | Firmware liest PL nicht und braucht weder R1/R2 noch D1/F1. Pins 4/5/6/7 unverändert | OK |
| 7.9 | Weboberfläche | Kein Bezug auf PL, Widerstände, Sicherung oder Diode. Nachlauf-Ausgang bleibt −1: Bei vom Rad geschaltetem P+ gibt es nach dem Ausschalten keine Versorgung | OK, Nachlauf bei Variante A nicht nutzbar |
| 7.10 | Seiten vertauscht | Mitschnitt beim ersten Anschluss: auf T1 Controller (Quelle 2), Drehmomentsensor (1), Akku (4); auf T0 Display (3) → Durchreichen ging, Motor nicht erkannt. Nach Tausch der Seiten richtig. In die Fehlersuche der Anleitung aufgenommen | KORRIGIERT |
| 7.11 | Geräte am Bus | Mitschnitt: Controller, Display, Drehmomentsensor, Akku. Speed 0x32/0x01 Byte 0–1 bestätigt, Leseantwort 0x32/0x03 bestätigt, Spannung und Temperaturen passen zur Anzeige. Schreiben von Zoll und Umfang mit Gegenprobe bestätigt | OK (Messung) |

---

## Offene Punkte aus dieser Prüfung

Offene Punkte mit Status MESSEN prüft jeder beim eigenen Aufbau nach der Bauanleitung.
