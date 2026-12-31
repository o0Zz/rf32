# Hardware

The carrier board in `hardware/carrier/` holds an ESP32-C6 SuperMini, a CC1101 868 MHz module and a CC1101 433 MHz module on a shared SPI bus:

| Signal | ESP32-C6 | 868 MHz module | 433 MHz module (2x5 header pin) |
|--------|----------|----------------|----------------|
| SCK    | GPIO19   | SCK            | SCK (4)        |
| MOSI   | GPIO18   | MOSI           | SI (3)         |
| MISO   | GPIO20   | MISO           | SO (5)         |
| CSn 868 | GPIO1   | CSN            |                |
| CSn 433 | GPIO0   |                | CSN (7)        |
| GDO0 433 (TX data) | GPIO6 | | GDO0 (8)      |
| GDO2 433 (RX data) | GPIO7 | | GDO2 (6)      |
| 3V3 / GND | 3V3 / GND | VCC / GND  | VCC (1, 2) / GND (9, 10) |

The 433 MHz module is the blue "TI-CC1101" board with a 2x5 header. The first carrier (silkscreen "esp32 cc1101 v1") has a wrong 2x4 footprint for it: see `hardware/carrier/README.md`.

- Use a CC1101 module matched for its band: a 433 MHz module works badly at 868 MHz and the opposite.
- Both chips share MISO: drive both CSn high before initialising the first one (`cs.init(true)` on each CSn pin), the example does it.
- The 433 MHz radio listens on 433.67 MHz with an 812 kHz bandwidth, which covers 433.42 MHz (Somfy) and 433.92 MHz. Each transmission retunes to the protocol frequency.

### RFM69 modules

HopeRF RFM69 (Semtech SX1231) modules work in place of a CC1101, same SPI bus:
- `Rfm69PacketRadio`: FSK packets, registers computed from the protocol (`format()`, `frequencyHz()`), like the CC1101. Radio CRC and whitening are not supported (the SX1231 CRC is not the CC1101 one): such formats return `kNotSupported`.
- `Rfm69PulseRadio`: OOK in continuous mode. DIO2 is the data pin in both directions: wire it to one MCU pin and give `PulseIo` that pin as TX and RX (`esp32::PulseIo io(5, 5)`). It is an input while listening, an output while transmitting. Listens on 433.67 MHz with 250 kHz single side bandwidth (the widest of the chip), so 433.42 and 433.92 MHz are both in.
- `Rfm69(spi, &resetPin, highPower, dBm)`: RESET pin optional. `highPower` for the RFM69HW / HCW (up to +20 dBm, the boost is on during TX only), +13 dBm max for the RFM69W / CW.
- Use a module matched for its band (433 or 868 MHz), like the CC1101.
- Not tested on hardware yet.
