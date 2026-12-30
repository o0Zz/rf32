# Carrier board: ESP32-C6 SuperMini + CC1101 433 MHz + CC1101 868 MHz

36 x 61.5 mm, 2-layer board: fits a box with a 66 x 36.6 mm inside. Two mounting holes in the top corners (none at the bottom: the two modules fill the width). No SMD parts: you solder the modules on pin headers.

- The radio modules (433 MHz 17.3 mm wide, 868 MHz 17 mm, both measured) sit 0.35 mm and 0.5 mm from the side edges, with a 0.85 mm gap between them.
- **ESP32-C6 SuperMini** at the top, USB-C on the top edge.
- **433 MHz slot (U3, bottom left)**: blue "TI-CC1101" 433 MHz module with SMA (32 x 17.3 mm), 2x5 header, 2.54 mm pitch. Somfy RTS, DIO/Chacon. Mounted upright, component side up, header at the top, SMA and antenna past the bottom edge.
- **868 MHz slot (U2, bottom right)**: green CC1101 868 MHz module, 1x8 pins, 2.0 mm pitch. Sauter heaters. Spring antenna past the bottom edge.

Fit one slot or both: the two modules share the SPI bus (SCK, MOSI, MISO) and each has its own CSn. MISO is shared safely because a CC1101 puts SO in high impedance while its CSn is high (IOCFG1 default).

![Mockup](supermini/mockup.png)

## Order (JLCPCB or similar)
1. Upload `supermini/heater-carrier-supermini-jlcpcb.zip` on the PCB order page.
2. Keep the defaults: 2 layers, 1.6 mm, any finish, any colour. No assembly needed.

## Wiring
| Signal | ESP32-C6 GPIO | 868 MHz module | 433 MHz module (header pin) |
|--------|---------------|----------------|-----------------------------|
| VCC | 3V3 | VCC | VCC (1, 2) |
| GND | GND | GND | GND (9, 10) |
| MOSI | 18 | MOSI | SI (3) |
| SCK | 19 | SCK | SCK (4) |
| MISO | 20 | MISO | SO (5) |
| CSN 868 | 1 | CSN | - |
| GDO0 868 | 2 | GDO0 (not used yet) | - |
| GDO2 868 | 3 | GDO2 (not used yet) | - |
| CSN 433 | 0 | - | CSN (7) |
| GDO0 433 | 6 | - | GDO0 (8) |
| GDO2 433 | 7 | - | GDO2 (6) |

433 MHz header seen from above, module component side up, as printed on the board next to the slot:

| | | | | |
|---|---|---|---|---|
| 9 GND | 7 CSN | 5 SO | 3 SI | **1 VCC** (square pad) |
| 10 GND | 8 GDO0 | 6 GDO2 | 4 SCK | 2 VCC |

The top row is on the module edge. Each pad also has its name printed next to it.

The ESP-IDF example (`projects/esp32`) uses these pins by default and drives both modules.

The 433 MHz protocols (Somfy RTS, Chacon DIO, Seamaid, Nexus / Digoo R8H and RS8706W sensors) send and receive OOK in the CC1101 asynchronous serial mode: GDO0 is the transmit data input, GDO2 the receive data output.

GPIO16 and GPIO17 (TX / RX) stay free. They are UART0 (U0TXD / U0RXD): the ROM bootloader writes its log on GPIO16, and Arduino's `Serial` takes GPIO17 when "USB CDC On Boot" is disabled. A CC1101 drives GDO0 as soon as it is powered, so GDO0 on GPIO16 would fight the boot log. The other pins used are free on the SuperMini: no strapping pin (4, 5, 8, 9, 15), no on-board LED or button (8, 15, 9).

## Before ordering / soldering
- **SuperMini**: measure the distance between the centres of two facing holes (left row to right row). The board uses 15.24 mm. If yours differs, change `ROW_HALF` in `generate.py` (half of the distance) and regenerate.
- **CC1101 433 MHz**: compare the names printed on your module with the table printed next to the slot. Mount it component side up, header at the top: VCC (pin 1, square pad) top right, GND on the left. Before you power it, check with a meter that 3V3 does not beep against GND.
- **v1 boards** (silkscreen "esp32 cc1101 v1") have a 2x4 footprint for another 433 MHz module: the TI-CC1101 module does not fit and must not be plugged in (MISO lands on GND, VCC on SCK). Wire it with 8 wires to the v1 pads instead: GND to pad 1, VCC 2, GDO0 3, CSN 4, SCK 5, SI 6, SO 7, GDO2 8, or build the perfboard adapter in [v1-433-adapter](v1-433-adapter/README.md).
- **CC1101 868 MHz**: pin order taken from the module drawing (VCC on the right when the module lies component side up, pins at the top). Check the labels printed on your module against the carrier labels. If they are mirrored, solder the module upside down (component side towards the carrier): there is no copper under the module.

## Regenerate
```
"%LOCALAPPDATA%\Programs\KiCad\10.0\bin\python.exe" generate.py
kicad-cli pcb drc supermini/heater-carrier.kicad_pcb
```
`generate.py` writes the KiCad board and `mockup.png` (finished board with modules). The board file opens in KiCad 10. Gerbers, drill files and the JLCPCB zip:
```
kicad-cli pcb export gerbers --layers F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,Edge.Cuts -o supermini/gerbers/ supermini/heater-carrier.kicad_pcb
kicad-cli pcb export drill --format excellon --excellon-separate-th -o supermini/gerbers/ supermini/heater-carrier.kicad_pcb
kicad-cli pcb render --side top -o supermini/render-top.png supermini/heater-carrier.kicad_pcb
```
Then zip the content of `supermini/gerbers/` into `supermini/heater-carrier-supermini-jlcpcb.zip`. There is no schematic: the wiring table above is the netlist.
