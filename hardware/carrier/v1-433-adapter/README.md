# v1 433 MHz adapter (perfboard)

The v1 carrier (silkscreen "esp32 cc1101 v1") has a 2x4 footprint with a pinout that does not match
the blue TI-CC1101 433 MHz module (2x5 header). This small perfboard piece plugs into the v1 2x4
slot and takes the module in a 2x5 socket; 8 wires underneath swap the pins. The v2 carrier does not
need it.

| Component side (top) | Solder side (bottom, flipped left-right) |
|---|---|
| ![top](top.png) | ![bottom](bottom.png) |

## Parts
- Perfboard (2.54 mm pitch, pads on one side), cut to 5 x 4 holes (about 14 x 12 mm).
- 2x4 male pin header (into the v1 slot), 2x5 female socket (for the module).
- 8 short insulated wires (wire-wrap or thin hook-up wire).

## Build
1. Female 2x5 socket on the component side, rows 1-2 (towards the ESP32), all 5 columns.
2. Male 2x4 header from the solder side, plastic under the board, rows 3-4, the 4 left columns
   seen from the top (the right column of rows 3-4 stays empty).
3. On the solder side: bridge module pins 9-10 (GND) and 1-2 (VCC) with solder.
4. Solder the 8 wires (solder side):

| v1 pad (2x4 pin) | Module pin (2x5 socket) |
|---|---|
| 1 GND | 9 GND |
| 2 VCC | 2 VCC |
| 3 GDO0 | 8 GDO0 |
| 4 CSN | 7 CSN |
| 5 SCK | 4 SCK |
| 6 MOSI | 3 SI |
| 7 MISO | 5 SO |
| 8 GDO2 | 6 GDO2 |

## Check before plugging
With a meter in continuity mode, on the finished adapter:
- each line of the table beeps, pin to pin;
- 2x4 pin 1 (GND) does not beep with pin 2 (VCC);
- no 2x4 pin beeps with its neighbours.

Then plug the adapter into the v1 slot (pin 1 square pad: top right, as before) and the module into
the socket, component side up, its VCC pins on the right.

## Fit
The module sits 5.08 mm closer to the ESP32 and 1.27 mm closer to the 868 MHz slot than on v1: the
2x5 socket cannot share holes with the 2x4 pins on a 2.54 mm grid. It also sits about 12 mm higher
(pins + perfboard + socket), so it passes over the edge of the 868 MHz module and the bottom of the
SuperMini. Check the height of your box.

`python draw.py` redraws both pictures from the pin tables in the script.
