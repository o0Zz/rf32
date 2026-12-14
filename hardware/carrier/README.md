# Carrier boards: ESP32-C6 + CC1101 868 MHz + CC1101 433 MHz

30 mm wide, 2-layer boards for an ESP32-C6 board and two CC1101 radio slots. No SMD parts: you solder the modules on pin headers.

- **868 MHz slot (U2)**: green CC1101 868 MHz module, 1x8 pins, 2.0 mm pitch. Sauter heaters.
- **433 MHz slot (U3)**: CC1101 433 MHz module with a 2x4 header, 2.54 mm pitch (blue "V2.0" board with SMA, Ebyte E07-M1101D). Somfy RTS, DIO/Chacon. The SMA connector overhangs the right edge.

Fit one slot or both: the two modules share the SPI bus (SCK, MOSI, MISO) and each has its own CSn. MISO is shared safely because a CC1101 puts SO in high impedance while its CSn is high (IOCFG1 default).

| Variant | ESP32-C6 board | Size | Status |
|---------|----------------|------|--------|
| `supermini/` | ESP32-C6 SuperMini (2 x 10 pins) | 30 x 71 mm | Row spacing 15.24 mm **assumed**: measure your board before ordering |
| `xiao/` | Seeed XIAO ESP32C6 (2 x 7 pins) | 30 x 68 mm | Footprint from Seeed's official KiCad library |

![SuperMini mockup](supermini/mockup.png)

## Order (JLCPCB or similar)
1. Upload `<variant>/heater-carrier-<variant>-jlcpcb.zip` on the PCB order page.
2. Keep the defaults: 2 layers, 1.6 mm, HASL, any colour. No assembly needed.

## Wiring
| CC1101 | SuperMini | XIAO | ESP32-C6 GPIO |
|--------|-----------|------|---------------|
| VCC | 3V3 | 3V3 | - |
| GND | GND | GND | - |
| MOSI (SI) | 18 | D10 | 18 / 18 |
| SCK | 19 | D8 | 19 / 19 |
| MISO (SO / GDO1) | 20 | D9 | 20 / 20 |
| CSN | 1 | D1 | 1 / 1 |
| GDO0 | 2 | D2 | 2 / 2 (not used yet) |
| GDO2 | 3 | D5 | 3 / 23 (not used yet) |

433 MHz slot (VCC, GND, SCK, MOSI, MISO shared with the 868 MHz slot):

| CC1101 433 MHz (header pin) | SuperMini | XIAO | ESP32-C6 GPIO |
|-----------------------------|-----------|------|---------------|
| CSN (4) | 0 | D0 | 0 / 0 |
| GDO0 (3) | 6 | D3 | 6 / 21 |
| GDO2 (8) | 7 | D4 | 7 / 22 |

SPI pins, both CSn and the 868 MHz GDO0 are the same on both boards, so the example defaults (SCK 19, MOSI 18, MISO 20, CSn 1) work on both.

The 433 MHz protocols (Somfy RTS, DIO) send and receive OOK in the CC1101 asynchronous serial mode: GDO0 is the transmit data input, GDO2 the receive data output.

GPIO16 and GPIO17 (TX / RX, D6 / D7 on the XIAO) stay free. They are UART0 (U0TXD / U0RXD): the ROM bootloader writes its log on GPIO16, and Arduino's `Serial` takes GPIO17 when "USB CDC On Boot" is disabled. The CC1101 drives GDO0 as soon as it is powered, so GDO0 on GPIO16 would fight the boot log.

## Before ordering / soldering
- **SuperMini**: measure the distance between the centres of two facing holes (left row to right row). The board uses 15.24 mm. If yours differs, change `ROW_HALF` in `generate.py` (half of the distance) and regenerate.
- **CC1101 433 MHz pin order**: the header is 1 GND, 2 VCC, 3 GDO0, 4 CSN, 5 SCK, 6 MOSI, 7 MISO, 8 GDO2 (square pad = pin 1, top left). Odd pins are on the column next to the board edge, and the module body extends to the right. This column order is **assumed**: compare it with the labels on your module before soldering. If GND and VCC are on the other column, swap `CC433_COL_X` in `generate.py` and regenerate, or GND and VCC end up swapped.
- **CC1101 868 MHz pin order**: taken from the module drawing (VCC on the right when the module lies component side up, pins towards the ESP32). Check the labels printed on your module against the carrier labels. If they are mirrored, solder the module upside down (component side towards the carrier): there is no copper under the module.

## Regenerate
```
"%LOCALAPPDATA%\Programs\KiCad\10.0\bin\python.exe" generate.py            # both variants
"%LOCALAPPDATA%\Programs\KiCad\10.0\bin\python.exe" generate.py supermini  # one variant
kicad-cli pcb drc supermini/heater-carrier.kicad_pcb
```
`generate.py` writes the KiCad board and `mockup.png` (finished board with modules). The board files open in KiCad 10. There is no schematic: the wiring table above is the netlist.
