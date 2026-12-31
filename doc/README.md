# rf32 documentation

rf32 ("RF for ESP32") is a multi-protocol sub-GHz radio gateway library, in the spirit of an RFXCOM box: one or more TI CC1101 radios on an ESP32, a set of protocols registered on them, and a single `Message` type for everything received or sent. It targets ESP-IDF, Arduino and the PIC24 of the RFXtrx433XL, with MQTT / Home Assistant and the RFXtrx protocol as host links.

| Document | Content |
|----------|---------|
| [protocols.md](protocols.md) | Supported protocols and their status, notes per protocol (Somfy RTS, Chacon DIO, PT2262, Oregon, Sauter frame layout...) |
| [esp32-gateway.md](esp32-gateway.md) | The ready-made ESP32 gateway (`projects/esp32`): web page, MQTT, USB console, `tools/rf32_console.py`, RFXtrx link |
| [home-assistant.md](home-assistant.md) | Home Assistant: MQTT discovery bridge, RFXtrx bridge for the RFXCOM integration |
| [hardware.md](hardware.md) | Carrier board, wiring, CC1101 and RFM69 modules |
| [library.md](library.md) | Using the library in your own firmware: ESP-IDF and Arduino examples, settings store |
| [architecture.md](architecture.md) | Hub, radios, protocols, bridges, source layout, `Message`, adding a protocol |
| [testing.md](testing.md) | Host tests and what they cover |

Other documents:
- RFXtrx433XL firmware: [projects/RFXCOMProXL1/README.md](../projects/RFXCOMProXL1/README.md) and its [pin map](../projects/RFXCOMProXL1/pinout.md). It speaks the RFXtrx protocol on its USB port, like the original firmware. Read it before flashing: flashing erases the RFXCOM firmware for good (the PIC is code protected, it cannot be backed up).
- Carrier board: [hardware/carrier/README.md](../hardware/carrier/README.md), CC1101 868 MHz notes: [hardware/cc1101-868mhz.md](../hardware/cc1101-868mhz.md).
- Work in progress and ideas: [TODO.md](../TODO.md). Next big item: an ESPHome external component (a `rf32` hub component with Home Assistant entities).
