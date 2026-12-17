# M400 CAN Gateway

[Deutsch](README.md) · **English** · [Русский](README.ru.md)

A small, **unofficial** hobby project for e-bikes with a Bafang M400 motor and a CAN display (tested with controller CR X10B and display DP C221.CAN).

An ESP32-C6 is plugged in between motor and display. It passes all messages through and can switch the motor between two wheel settings: **Original** and **Fast**. The display always shows the real speed. Everything is controlled from a small web page on your phone.

> [!CAUTION]
> **Private property only. Use at your own risk.**
> On public roads a pedelec may only assist up to 25 km/h (EU). In **Fast** mode the motor assists longer. The bike is then no longer a bicycle in the legal sense: on public roads it lacks type approval, insurance and a driving licence. This can be a criminal offence, and you are personally liable in an accident. Always use **Original** on the road.
> There is **no warranty and no liability whatsoever**, see [Legal](#legal).

## What it does

- switches between Original and Fast, only at standstill and with a check that the motor accepted the values
- real speed, distance and range on the display
- ride log with distance, time, energy and battery
- optional Home Assistant integration via MQTT
- updates over Wi-Fi, web page in German, English and Russian

## What you need

- an ESP32-C6 board with 4 MB or 16 MB flash
- two CAN modules WCMCU-230 (SN65HVD230)
- a DC-DC converter HW-788 (7–100 V to 5 V) and a 500 mA fuse
- a 5-pin Bafang extension cable that gets cut in half
- soldering iron, multimeter and some electronics experience

The full parts list, the schematic and all steps are in the **[build guide](hardware/bauanleitung.html)** and the **[schematic](hardware/schaltplan.html)** (both in German). A printable enclosure is in [`enclosure/`](enclosure/).

## How it works

1. **Build** it following the build guide. First measure how your bike switches the plus line; this decides how the converter is wired.
2. **Flash the firmware** once over USB: download `bafang-gateway-4mb-komplett.bin` (or `-16mb-`) from the [latest release](../../releases/latest) and write it at address `0x0`. This works right in the browser, no software to install: open [esptool-js](https://espressif.github.io/esptool-js/) in **Chrome or Edge** (Firefox and Safari cannot do this).
3. **Set up:** join the Wi-Fi **Bafang-GW-…** with your phone and open `http://192.168.4.1`. Three steps: set a password, take over the original values from the motor, enter the desired speed.

Later updates go through the web page: under “Verbindung” (Connection) enter the GitHub project `amlif/m400-can-gateway`. **Never plug in a USB cable while the gateway is connected to the bike.**

Home Assistant: see [`homeassistant/`](homeassistant/) and [`docs/mqtt.md`](docs/mqtt.md). Building the firmware yourself: see [`firmware/README.md`](firmware/README.md).

## Status

Thoroughly bench-tested, including a 7-hour endurance test. Connected and working on the prototype bike. Longer riding experience and other bikes are still missing. Feedback via issues is welcome.

## Legal

**Disclaimer.** This is a private hobby project, provided as is. Building, installing and using it is entirely at your own risk and responsibility.

- **No warranty or guarantee:** not for function, not for the accuracy of the instructions, not for suitability for your bike.
- **No liability**, to the extent permitted by law: not for any damage to bike, motor, battery or other property, not for accidents or injuries, not for fines and not for loss of warranty or insurance cover.
- **Electrics:** working on the battery and the bike's wiring can cause short circuits and fire.
- **Laws:** you alone are responsible for complying with traffic laws.
- **Not affiliated with Bafang:** Bafang is a trademark of its owner. This project is not made, endorsed or reviewed by Bafang.

The CAN protocol comes from [OpenBafangTool](https://github.com/andrey-pr/OpenBafangTool) (MIT), see [THIRD_PARTY.md](THIRD_PARTY.md). License: [MIT](LICENSE), which also excludes any warranty and liability.
