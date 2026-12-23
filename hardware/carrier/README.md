# Carrier board: ESP32-C6 SuperMini + CC1101 433 MHz + CC1101 868 MHz

36 x 61.5 mm, 2-layer board: fits a box with a 66 x 36.6 mm inside. Two mounting holes in the top corners (none at the bottom: the two modules fill the width). No SMD parts: you solder the modules on pin headers.

- The radio modules (433 MHz 17.3 mm wide, 868 MHz 17 mm, both measured) sit 0.35 mm and 0.5 mm from the side edges, with a 0.85 mm gap between them.
- **ESP32-C6 SuperMini** at the top, USB-C on the top edge.
- **433 MHz slot (U3, bottom left)**: blue CC1101 433 MHz "V2.0" module with SMA (32 x 17.3 mm), 2x4 header, 2.54 mm pitch. Somfy RTS, DIO/Chacon. Mounted upright, header at the top, SMA and antenna past the bottom edge.
- **868 MHz slot (U2, bottom right)**: green CC1101 868 MHz module, 1x8 pins, 2.0 mm pitch. Sauter heaters. Spring antenna past the bottom edge.

Fit one slot or both: the two modules share the SPI bus (SCK, MOSI, MISO) and each has its own CSn. MISO is shared safely because a CC1101 puts SO in high impedance while its CSn is high (IOCFG1 default).

![Mockup](supermini/mockup.png)

## Order (JLCPCB or similar)
1. Upload `supermini/heater-carrier-supermini-jlcpcb.zip` on the PCB order page.
2. Keep the defaults: 2 layers, 1.6 mm, any finish, any colour. No assembly needed.

## Wiring
| Signal | ESP32-C6 GPIO | 868 MHz module | 433 MHz module (header pin) |
|--------|---------------|----------------|-----------------------------|
| VCC | 3V3 | VCC | VCC (2) |
| GND | GND | GND | GND (1) |
| MOSI | 18 | MOSI | MOSI (6) |
| SCK | 19 | SCK | SCK (5) |
| MISO | 20 | MISO | MISO (7) |
| CSN 868 | 1 | CSN | - |
| GDO0 868 | 2 | GDO0 (not used yet) | - |
| GDO2 868 | 3 | GDO2 (not used yet) | - |
| CSN 433 | 0 | - | CSN (4) |
| GDO0 433 | 6 | - | GDO0 (3) |
| GDO2 433 | 7 | - | GDO2 (8) |

The ESP-IDF example (`projects/esp32`) uses these pins by default and drives both modules.

The 433 MHz protocols (Somfy RTS, Chacon DIO, Seamaid, Nexus / Digoo R8H and RS8706W sensors) send and receive OOK in the CC1101 asynchronous serial mode: GDO0 is the transmit data input, GDO2 the receive data output.

GPIO16 and GPIO17 (TX / RX) stay free. They are UART0 (U0TXD / U0RXD): the ROM bootloader writes its log on GPIO16, and Arduino's `Serial` takes GPIO17 when "USB CDC On Boot" is disabled. A CC1101 drives GDO0 as soon as it is powered, so GDO0 on GPIO16 would fight the boot log. The other pins used are free on the SuperMini: no strapping pin (4, 5, 8, 9, 15), no on-board LED or button (8, 15, 9).

## Before ordering / soldering
- **SuperMini**: measure the distance between the centres of two facing holes (left row to right row). The board uses 15.24 mm. If yours differs, change `ROW_HALF` in `generate.py` (half of the distance) and regenerate.
- **CC1101 433 MHz**: the module labels its pins 1 to 8, with 1 and 2 next to each other on the edge. Mount it component side up, header at the top: pin 1 (square pad) is top right, the odd pins form the top row. Check that GND and VCC on your module match the carrier before you power it.
- **CC1101 868 MHz**: pin order taken from the module drawing (VCC on the right when the module lies component side up, pins at the top). Check the labels printed on your module against the carrier labels. If they are mirrored, solder the module upside down (component side towards the carrier): there is no copper under the module.

## Regenerate
```
"%LOCALAPPDATA%\Programs\KiCad\10.0\bin\python.exe" generate.py
kicad-cli pcb drc supermini/heater-carrier.kicad_pcb
```
`generate.py` writes the KiCad board and `mockup.png` (finished board with modules). The board file opens in KiCad 10. There is no schematic: the wiring table above is the netlist.
