# Carrier boards: ESP32-C6 + CC1101 868 MHz

30 mm wide, 2-layer boards for an ESP32-C6 board and the green CC1101 868 MHz module (1x8 pins, 2.0 mm pitch). No SMD parts: you solder the two modules on pin headers.

| Variant | ESP32-C6 board | Size | Status |
|---------|----------------|------|--------|
| `supermini/` | ESP32-C6 SuperMini (2 x 10 pins) | 30 x 54 mm | Row spacing 15.24 mm **assumed**: measure your board before ordering |
| `xiao/` | Seeed XIAO ESP32C6 (2 x 7 pins) | 30 x 52 mm | Footprint from Seeed's official KiCad library |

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

SPI pins, CSn and GDO0 are the same on both boards, so the example defaults (SCK 19, MOSI 18, MISO 20, CSn 1) work on both.

GPIO16 and GPIO17 (TX / RX, D6 / D7 on the XIAO) stay free. They are UART0 (U0TXD / U0RXD): the ROM bootloader writes its log on GPIO16, and Arduino's `Serial` takes GPIO17 when "USB CDC On Boot" is disabled. The CC1101 drives GDO0 as soon as it is powered, so GDO0 on GPIO16 would fight the boot log.

## Before ordering / soldering
- **SuperMini**: measure the distance between the centres of two facing holes (left row to right row). The board uses 15.24 mm. If yours differs, change `ROW_HALF` in `generate.py` (half of the distance) and regenerate.
- **CC1101 pin order**: taken from the module drawing (VCC on the right when the module lies component side up, pins towards the ESP32). Check the labels printed on your module against the carrier labels. If they are mirrored, solder the module upside down (component side towards the carrier): there is no copper under the module.

## Regenerate
```
"%LOCALAPPDATA%\Programs\KiCad\10.0\bin\python.exe" generate.py            # both variants
"%LOCALAPPDATA%\Programs\KiCad\10.0\bin\python.exe" generate.py supermini  # one variant
kicad-cli pcb drc supermini/heater-carrier.kicad_pcb
```
`generate.py` writes the KiCad board and `mockup.png` (finished board with modules). The board files open in KiCad 10. There is no schematic: the wiring table above is the netlist.
