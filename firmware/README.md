# Firmware bauen

Arduino-ESP32 **4.0.0** (oder neuer), Board **ESP32C6 Dev Module**, keine weiteren Bibliotheken.

## Mit arduino-cli

```sh
arduino-cli core install esp32:esp32@4.0.0

# 4 MB Flash: eigene Aufteilung (partitions/4mb.csv als partitions.csv in den Sketch-Ordner)
cp firmware/partitions/4mb.csv firmware/BafangGateway/partitions.csv
arduino-cli compile --fqbn esp32:esp32:esp32c6:CDCOnBoot=cdc,PartitionScheme=custom \
  --build-property upload.maximum_size=1769472 \
  --output-dir out/4mb firmware/BafangGateway

# 16 MB Flash: eigene Aufteilung
cp firmware/partitions/16mb.csv firmware/BafangGateway/partitions.csv
arduino-cli compile --fqbn esp32:esp32:esp32c6:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=custom \
  --build-property upload.maximum_size=4194304 \
  --build-property 'compiler.cpp.extra_flags=-DOTA_ASSET_NAME="bafang-gateway-16mb-update.bin"' \
  --output-dir out/16mb firmware/BafangGateway
rm firmware/BafangGateway/partitions.csv
```

`upload.maximum_size` ist die Größe eines Programmplatzes. Wird die Firmware zu groß, bricht der Bau ab, statt ein Update zu erzeugen, das nicht passt.

In der Arduino-IDE: *USB CDC On Boot: Enabled* und *Partition Scheme: Custom*, vorher `partitions/4mb.csv` als `partitions.csv` neben die `.ino` legen.

Der Bau legt unter anderem ab:

| Datei | Zweck |
|---|---|
| `BafangGateway.ino.merged.bin` | Komplettabbild ab Adresse 0, für das erste Aufspielen per USB |
| `BafangGateway.ino.bin` | nur das Programm, für Updates über WLAN |

## Weboberfläche

Die Seite liegt lesbar in `webui/index.html`, die Übersetzungen in `webui/i18n.json` (je Eintrag Deutsch, Englisch, Russisch). Nach jeder Änderung:

```sh
python3 firmware/tools/make_webui.py
```

Das erzeugt `BafangGateway/webui.h` mit der gepackten Seite. Neue Texte in der Oberfläche schreibst du auf Deutsch; fehlt eine Übersetzung, zeigt die Seite den deutschen Text. Ein Eintrag in `i18n.json` ist `["Deutscher Text", "English text", "Русский текст"]`, Platzhalter heißen `{0}`, `{1}`.

## Fahrtenbuch am PC testen

```sh
sh firmware/test/run.sh
```

Der Test bindet `rides.h` unverändert ein und spielt Fahrten, Stromausfall, Moduswechsel und einen überlaufenden Speicher durch, für 4 MB, 16 MB und die alte Standard-Aufteilung. Bei den „echten“ Fahrten mit schwankenden Werten wird jeder gelesene Messpunkt mit dem geschriebenen verglichen; eine Abweichung lässt den Test scheitern.

## Speicheraufteilung

| Board | Programm | Fahrtenbuch | Bereich |
|---|---|---|---|
| 4 MB | 2 × 1,69 MB | 512 KB | `rides` (Typ data, Untertyp 0x40) |
| 16 MB | 2 × 4 MB | rund 8 MB | `rides` |
| ältere Geräte | 2 × 1,9 MB | 128 KB | `spiffs` der Standard-Aufteilung „Minimal SPIFFS“ |

Dazu je 64 KB `coredump`: Stürzt das Gateway ab, steht beim nächsten Start der Grund im Protokoll.
Die Firmware sucht zuerst `rides`, dann `spiffs`. Updates über WLAN tauschen nur das Programm; die Aufteilung bleibt.

## Speicherformat der Messpunkte

Datensätze sind 16 Byte groß, Byte 15 ist eine CRC8. Ein voller Messpunkt (`0xC1`) enthält alle Werte. Danach folgen Doppel-Datensätze (`0xC3`) mit zwei Messpunkten als Änderung zum vorigen (je 7 Byte: Sekunden 4 Bit, Tempo 10, Strom 11, Spannung 9, Trittfrequenz 7, Drehmoment 10). Ändern sich Akku oder Temperatur oder passt eine Änderung nicht, kommt wieder ein voller Messpunkt, spätestens jeder 60. Punkt. Ein beschädigter Datensatz kostet so höchstens die Punkte bis zum nächsten vollen. Alte Aufzeichnungen bleiben lesbar.
