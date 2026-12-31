# PIC24FJ128GA202 pinout on the RFXtrx V5.1 board

Reference for the RFXCOMProXL1 firmware: which PIC pin does what, on the chip and on this board.

- Pin functions: PIC24FJ128GA204 family data sheet, DS30010038C, pin diagram page 3 (28-pin SPDIP/SOIC/SSOP) and table 1-3. Checked pin by pin.
- Board connections: reported by the user from the board, or traced on the photos in `C:\dev\rfxcom`. Status column: **photo** = followed by eye, **measured** = continuity checked with a multimeter, **drawing** = deduced from an RFXCOM layout drawing of a sister board, not checked on this one, empty = unknown.

## As seen on the board

Component side, USB connector at the top left, same orientation as the photos. The pin 1 dot is at the bottom right, beside the `BOOT` label. Pins 1-14 face JP3 (count upward), pins 15-28 face the FT230X (count downward).

```
                       (USB side, R32, JP3 label)
                    +--------------------------+
 RB6  PGC3  R   15 -|                          |- 14  RB5  PGD3 ....... TH71221 IN_DTA
 RB7  INT0  T   16 -|                          |- 13  VDD .............. JP3 B (photo)
 RB8  TCK       17 -|                          |- 12  RA4  SOSCO
 RB9  TDO       18 -|                          |- 11  RB4  SOSCI ....... JP3 C (photo)
 VBAT           19 -|                          |- 10  RA3  OSCO
 VCAP           20 -|     PIC24FJ128GA202      |-  9  RA2  OSCI
 RB10 PGD2 TDI  21 -|                          |-  8  VSS
 RB11 PGC2 TMS  22 -|                          |-  7  RB3  AN5
 (21: TH71221 OUT_DTA, 22: FS1/LD, 24: TE/SDTA, 26: RE/SCLK)
 RB12 AN8       23 -|                          |-  6  RB2  AN4 ........ JP3 E (photo)
 RB13 AN7       24 -|                          |-  5  RB1  PGC1
 RB14 AN6       25 -|                          |-  4  RB0  PGD1
 RB15 AN9       26 -|                          |-  3  RA1  AN1
 VSS            27 -|                          |-  2  RA0  AN0 ........ JP3 F (photo)
 VDD            28 -|                        o |-  1  MCLR
                    +--------------------------+
                       (BOOT label, JP1, R31, crystal)
```

ICSP: use pair 1 (pins 4, 5). Pair 2 (21, 22) carries the radio receive data and lock detect, pair 3 (14, 15) the radio transmit data and the UART receive.

UART direction: the RFXCOM guide documents cutting the trace between `R` and the FT230X to feed an external serial link, so `R` is most likely the PIC input. Both lines idle high, so a voltmeter cannot tell them apart: confirm with a scope, or by swapping the two pins in the firmware if the console stays silent.

Counting: the left row goes from 15 at the **top** (beside R33) to 28 at the bottom.

JP3 pads, top to bottom: A (nearest the `JP3` label), B, C, D, E, F (octagonal pad, nearest `BOOT`). A runs to R12 (photo), D has no visible trace.

## All pins

`RPn` = remappable pin: UART, SPI, input capture, output compare, timers and external interrupts 1-4 can be routed to it by software (peripheral pin select). `RPIn` = remappable, input only. Pins without `RP` cannot carry those peripherals.

| Pin | Port | All functions (data sheet) | On this board | Status |
|---|---|---|---|---|
| 1 | - | MCLR | Reset. ICSP `MCLR`. | |
| 2 | RA0 | CVREF+/VREF+/AN0/C3INC/CTED1/CN2/RA0 | JP3 F, which is the `BOOT` pad: tied to GND at power-up it forces the bootloader | photo, role from drawing |
| 3 | RA1 | CVREF-/VREF-/AN1/C3IND/CTED2/CN3/RA1 | | |
| 4 | RB0 | PGD1/AN2/CTCMP/C2INB/RP0/CN4/RB0 | ICSP data, pair 1 | |
| 5 | RB1 | PGC1/AN3/C2INA/RP1/CTED12/CN5/RB1 | ICSP clock, pair 1 | |
| 6 | RB2 | AN4/C1INB/RP2/SDA2/T5CK/T4CK/CTED13/CN6/RB2 | JP3 E | photo |
| 7 | RB3 | AN5/C1INA/RP3/SCL2/CTED8/CN7/RB3 | LED1 through R32? (it is on the RFXtrx433) | drawing |
| 8 | - | VSS | Ground. TH71221 pin 13 `ASK/FSK` tied here: ASK (datasheet 4.1.3, 0 = ASK). | measured |
| 9 | RA2 | OSCI/CLKI/C1IND/CN30/RA2 | | |
| 10 | RA3 | OSCO/CLKO/C2IND/CN29/RA3 | | |
| 11 | RB4 | SOSCI/RPI4/CN1/RB4 | JP3 C | photo |
| 12 | RA4 | SOSCO/SCLKI/CN0/RA4 | | |
| 13 | - | VDD | 3.3 V, JP3 B | photo |
| 14 | RB5 | PGD3/RP5/ASDA1/CN27/RB5 | TH71221 pin 12 `IN_DTA`: data to transmit. Also ICSP data, pair 3. | measured |
| 15 | RB6 | PGC3/RP6/ASCL1/CN24/RB6 | JP2 `R`: UART receive of the PIC (FT230X TXD), probable direction. Also ICSP clock, pair 3. | measured |
| 16 | RB7 | RP7/CTED3/INT0/CN23/RB7 | JP2 `T`: UART transmit of the PIC (FT230X RXD), probable direction. | measured |
| 17 | RB8 | TCK/RP8/SCL1/CTED10/CN22/RB8 | | |
| 18 | RB9 | TDO/C1INC/C2INC/C3INC/RP9/SDA1/T1CK/CTED4/CN21/RB9 | | |
| 19 | - | VBAT | | |
| 20 | - | VCAP/VDDCORE | Core regulator capacitor | |
| 21 | RB10 | PGD2/TDI/RP10/CTED11/CN16/RB10 | TH71221 pin 8 `OUT_DTA`: received data. Also ICSP data, pair 2. | measured |
| 22 | RB11 | PGC2/TMS/REFI/RP11/CTED9/CN15/RB11 | TH71221 pin 19 `FS1/LD`: PLL lock detect output (programmable mode) or frequency select input. Also ICSP clock, pair 2. | measured |
| 23 | RB12 | AN8/HLVDIN/RP12/CN14/RB12 | | |
| 24 | RB13 | AN7/C1INC/REFO/RP13/CTPLS/CN13/RB13 | TH71221 pin 16 `TE/SDTA`: transmitter enable, or data of the 3-wire configuration bus. | measured (pin marked on a photo) |
| 25 | RB14 | CVREF/AN6/C3INB/RP14/RTCC/CTED5/CN12/RB14 | | |
| 26 | RB15 | AN9/C3INA/RP15/T3CK/T2CK/CTED6/CN11/RB15 | TH71221 pin 15 `RE/SCLK`: receiver enable, or clock of the 3-wire configuration bus. | measured |
| 27 | - | VSS | Ground | |
| 28 | - | VDD | 3.3 V | |

## Still to trace

| From | To | Why it matters |
|---|---|---|
| TH71221 pin 17 `FS0/SDEN` | PIC pin (no beep to any PIC pin: probably a resistor in series; find it in ohm mode, or by test from the firmware) | 3-wire configuration bus, or plain RX / TX enable |
| TH71221 pin 29 `GAIN_LNA` | Not GND, no continuity or resistance found; trace runs to C3 | LNA gain: 0 = high, 1 = low (datasheet 4.1.4). In the datasheet ASK reference circuit (fig. 16) pin 29 is grounded and a capacitor beside it couples OUT_LNA to IN_MIX (pin 30): the probe may have been one pin off. Not needed by the firmware. |
| TH71221 pin 7 `RSSI` | PIC `ANx` pin | Signal level |
| LED1, LED2 | PIC pins (try pin 7 for LED1) | Status LEDs |
| JP1, 5 pads | PIC pins 5, 4, VSS, VDD, 1 | Probable ICSP header, see below |
| JP3 A, D | ? | Header purpose |

## JP1: probable ICSP header

JP1 is a row of 5 pads, partly hidden under the PIC and reachable from the back of the board. On the RFXtrx433 and RFX LAN drawings the same header carries, in order:

| Pad | Signal | PIC pin |
|---|---|---|
| 1 | PGC1 | 5 |
| 2 | PGD1 | 4 |
| 3 | GND | 8 |
| 4 | VDD (3.3 V) | 13 |
| 5 | MCLR | 1 |

On the V5.1 only the GND of the middle pad is confirmed (recovery drawing of the user guide: BOOT is bridged to it). Check the four others with a multimeter, and which end is pad 1, before connecting a programmer.

## Other RFXCOM boards

Read by eye on the layout drawings published by RFXCOM. **Nothing here is measured, and no rf32 firmware exists for these boards: do not flash the RFXtrx433XL hex on them.** Sources: [RFXtrx User Guide 5.94](https://rfxcom.com/download/RFXtrx_User_Guide.pdf) (UG), [RFXtrxLAN manual 3.1](https://rfxcom.com/download/RFXtrxLAN_433-868.pdf) (LAN), [transceiver history](https://rfxcom.com/en/updates/rfxcom-433mhz-transceiver-history).

| Board | MCU | Radio | USB | Drawing or photo |
|---|---|---|---|---|
| RFXtrx433 | 64 KB, 28 pins, probably PIC24FJ64GA002 or GA102 | Analogue, part unknown | FT232R | LAN p. 6, UG p. 70 |
| RFXtrx433E | 64 KB, part unknown | Analogue, part unknown | FT232R | LAN p. 5 (USB side only), UG p. 70 |
| RFXtrx433XL V5.0 | 128 KB, same firmware files as the V5.1 | Analogue, same layout as the V5.1 | FT230XQ | Photo UG p. 65, UG p. 70 |
| RFXtrx868X (RFXtrxX V1.0) | Unknown | Unknown | FT232 or MCP2200 | UG p. 71 |
| RFXtrx868XL (RFXtrx V6.1) | Unknown | Unknown | FT230X | UG p. 71 |
| RFX433XL | 128 KB, part unknown | Digital, part unknown | CP2102N (USB version) | UG p. 36, 71 |
| RFX868XL | Unknown | Unknown | CP2102N | UG p. 36, 71 |
| RFX LAN | 28 pins, part unknown | 16-pad module, antenna and supply pads placed as on an RFM69HW | - | UG p. 72 |
| RFX-433, RFX-433EMC, RFX-868 | ESP32-S3, 8 MB flash | RFM69 (HW according to the 2025 user guide) | USB-C | None: the RFM69 GPIOs are unknown |

### RFXtrx433

| PIC pin | Goes to |
|---|---|
| 1 | JP1 pad 5 (MCLR) |
| 2 | BOOT pad |
| 3, 14, 21, 22, 23, 25 | Traces towards the radio, end not visible |
| 24 | Trace towards the radio, and R33 |
| 4, 5 | JP1 pads 2 and 1 (PGD1, PGC1) |
| 7 | R32, LED1 |
| 8, 27 | GND |
| 11 | Via, end not visible (LED2 also ends on a via) |
| 13, 28 | VDD |
| 15, 16 | UART receive, UART transmit (FT232R) |
| 19 | GND: `DISVREG` of the PIC24FJ64GA002 family, not the VBAT of the PIC24FJ128GA202 |
| 20 | Core regulator capacitor C35 |
| 6, 9, 10, 12, 17, 18, 26 | No trace on the top side |

The radio wiring is not the one of the V5.1, which uses pin 26 for `RE/SCLK`.

### RFX LAN

| PIC pin | Goes to |
|---|---|
| 1, 4, 5 | JP1 pads 5, 2, 1, as on the RFXtrx433 |
| 2 | BOOT pad |
| 3, 9, 10, 14, 21 to 26 | Radio module, signal names unknown |
| 15, 16 | Serial link |
| 17, 18 | IC5, 8 pins, with pull-ups R2 and R3: probably an I2C EEPROM |
| 20 | Core regulator capacitor C6 |

Missing for a port: the marking of the MCU and of the radio, and the radio end of each trace.
