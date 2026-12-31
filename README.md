# rf32

**One open firmware for your 433 / 868 MHz home: heaters, blinds, plugs, doorbells and weather sensors, straight into Home Assistant.**

[![Build](https://github.com/o0Zz/rf32/actions/workflows/build.yml/badge.svg)](https://github.com/o0Zz/rf32/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![RFXtrx compatible](https://img.shields.io/badge/RFXtrx-compatible-orange.svg)](projects/RFXCOMProXL1/README.md)
[![Home Assistant](https://img.shields.io/badge/Home%20Assistant-MQTT%20discovery-41BDF5.svg)](doc/home-assistant.md)

rf32 is an open source, multi-protocol sub-GHz radio gateway. It comes in two flavours:

- **An open firmware replacement for the RFXCOM RFXtrx433XL.** Flash rf32 on the transceiver you already own. It still speaks the RFXtrx protocol on USB, so Home Assistant, Domoticz and RFXmngr see an RFXCOM device as before. The code is open, you can fix it, and you can add protocols.
- **A ready-made ESP32 gateway.** An ESP32-C6 and one or two CC1101 radios, about €10 of parts. It adds WiFi, a web page, MQTT, Home Assistant auto-discovery and 868 MHz.

Both run the same C++ library, which you can also embed in your own ESP-IDF, Arduino or PIC24 project.

<table align="center">
<tr>
<td align="center"><img src="doc/images/rfxtrx433xl-case.jpg" height="220" alt="RFXCOM RFXtrx433XL"></td>
<td align="center"><img src="hardware/carrier/supermini/render-top.png" height="220" alt="rf32 ESP32 carrier board"></td>
</tr>
<tr>
<td align="center"><b>RFXCOM RFXtrx433XL</b><br>flash rf32, keep your RFXCOM integration</td>
<td align="center"><b>ESP32 gateway</b><br>433 + 868 MHz, WiFi, MQTT</td>
</tr>
</table>

## Why rf32

- **Your RFXtrx433XL, open.** The firmware runs on the board's own PIC24 and TH71221 radio. Each command gets its ACK or NAK. The receiving modes are saved in flash. Somfy RTS remotes can be listed and erased from the host. Firmware type "Pro XL", ready for the Home Assistant RFXCOM integration.
- **33 protocols, one message format.** Somfy RTS, Dooya blinds, Chacon DIO / HomeEasy, Sauter heaters, Oregon Scientific (with OWL energy meters), La Crosse, Nexus / Rubicson, Fine Offset, Hideki, Ambient F007TH, WT450, Maverick BBQ thermometers, PT2262 / EV1527, ARC / KlikAanKlikUit, X10 lighting and security, LightwaveRF, Blyss, Kambrook, Livolo, Byron SX and SelectPlus doorbells, ELRO, IMPULS, Energenie (5-gang and ENER002) and more. [Full list](doc/protocols.md).
- **Home Assistant, zero YAML.** The ESP32 gateway announces what it hears through MQTT discovery:
  - heaters as climate entities (modes, presets, setpoint, room temperature);
  - plugs as switches;
  - door and motion sensors as binary sensors;
  - weather sensors and energy meters as sensors.
  
  Or keep the RFXCOM integration: the ESP32 also speaks RFXtrx over WiFi.
- **Sauter heaters at 868 MHz.** rf32 learns your remote in one click and becomes its exact duplicate. It sends comfort / eco / boost / off and waits for the heater's acknowledgement, like the original remote, so Home Assistant shows the real state. Reverse engineered and tested on real heaters.
- **Somfy RTS done right.** Virtual remotes have rolling codes that survive reboots and power cuts. Real remotes are decoded too, so their presses also show up in Home Assistant.
- **Web page and USB console.** Settings tabs, live logs, raw pulse dump for unknown remotes, frequency sweep, firmware update over WiFi. You can also configure everything over USB with `tools/rf32_console.py`.
- **Built for small chips.** No heap allocation, no exceptions, no RTTI. 57 KB of flash on the PIC24. Settings survive a power cut at any byte.
- **Tested on a PC.** Every protocol has a loopback test with timing distortion and noise, and is checked against real captures. The RFXtrx host sessions and the Home Assistant bridge run on fake radios. CI builds both firmwares on every commit.

## Get started

### Replace your RFXCOM firmware

> [!CAUTION]
> ## 🛑 NO WAY BACK TO THE ORIGINAL RFXCOM FIRMWARE
>
> **Flashing rf32 on an RFXtrx433XL permanently erases the RFXCOM firmware, its bootloader and its decryption key.**
>
> - **You cannot make a backup first**: the PIC is read-protected.
> - **You cannot reinstall the RFXCOM firmware afterwards**: the files RFXCOM publishes are encrypted, and only the erased bootloader can load them. RFXflash will no longer work.
> - **Only the original PIC keeps the RFXCOM firmware.** To be able to go back, use a second unit, or replace the PIC with a new PIC24FJ128GA202 and keep the original one untouched.
> - **This firmware has not run on a real board yet**: the radio may not work.
>
> **Do not flash your only working RFXCOM.**

1. Download `rf32-rfxtrx433xl.hex` from the latest [CI build](https://github.com/o0Zz/rf32/actions/workflows/build.yml), or build it with MPLAB XC-DSC: `python projects/RFXCOMProXL1/build.py`.
2. Flash it with a PICkit (PIC24FJ128GA202).
3. Keep your Home Assistant RFXCOM integration as is.

Details, console build and first-run checklist: [projects/RFXCOMProXL1](projects/RFXCOMProXL1/README.md).

### Build the ESP32 gateway

1. Build the carrier board ([hardware](doc/hardware.md); the Gerbers are ready for JLCPCB), or wire an ESP32 to CC1101 modules.
2. Flash `rf32-esp32-full.bin` from the [CI build](https://github.com/o0Zz/rf32/actions/workflows/build.yml) at offset 0, or build it with ESP-IDF 5.5: `idf.py -C projects/esp32 build flash`.
3. Join the `rf32-setup` WiFi access point and open http://192.168.4.1. Or, over USB: `python tools/rf32_console.py wifi`.
4. Set your MQTT broker. Your devices appear in Home Assistant as they are heard.

Full guide: [ESP32 gateway](doc/esp32-gateway.md), [Home Assistant](doc/home-assistant.md).

### Use the library

```cpp
#include <RF32.h>

rf32::Hub hub;
hub.add(somfy, radio433);
hub.add(sauter, radio868);
hub.init();
hub.send(rf32::protocols::SomfyRts::message(0x1A2B3C, rf32::protocols::SomfyButton::Up));
```

ESP-IDF component, Arduino library (`library.properties`, `library.json`) and PIC24. [Examples](doc/library.md), [architecture](doc/architecture.md).

## Documentation

Everything is in [doc/](doc/README.md):
- [protocols](doc/protocols.md)
- [ESP32 gateway](doc/esp32-gateway.md)
- [Home Assistant](doc/home-assistant.md)
- [hardware](doc/hardware.md)
- [library](doc/library.md)
- [architecture](doc/architecture.md)
- [tests](doc/testing.md)

## Status

| Part | State |
|------|-------|
| Sauter heaters (868 MHz) | Tested on real heaters: learn, receive, send with acknowledgement, Home Assistant climate |
| ESP32 gateway | Working: web page, MQTT, Home Assistant discovery, firmware update over WiFi |
| 433 MHz protocols | Unit tested against real captures, hardware tests in progress |
| RFXtrx433XL firmware | Builds, host tests pass, not yet run on the board |

Contributions are welcome: new protocols, captures of your devices, hardware reports. To add a protocol, see [Adding a protocol](doc/architecture.md#adding-a-protocol).

## License

MIT. See [LICENSE](LICENSE).

RFXCOM and RFXtrx are trademarks of RFXCOM. rf32 is an independent project, not affiliated with or endorsed by RFXCOM. It contains no RFXCOM code: the RFXtrx protocol support was written from the public behaviour of host software.
