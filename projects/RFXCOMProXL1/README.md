# RFXCOMProXL1: rf32 on the RFXtrx433XL

Firmware for an RFXCOM RFXtrx433XL (the hardware that runs RFXCOM's "ProXL1" firmware), built on rf32: receives and sends the 433.92 MHz protocols of the library. On the USB serial port it speaks the RFXtrx protocol, so Home Assistant's RFXCOM integration, Domoticz and other RFXCOM hosts use it as before. A second build gives a text console for the bring-up.

<p align="center"><img src="../../doc/images/rfxtrx433xl.jpg" width="560" alt="RFXtrx433XL board (RFXtrx V5.1)"></p>

Status: builds, host tests pass, **never run on the board yet**. The TH71221 SDEN pin is not traced: the firmware looks for it at boot.

- Pin map: [pinout.md](pinout.md).
- Firmware: [main.cpp](main.cpp). Library parts: `src/rf32/radio/th71221.*` (radio driver), `src/rf32/platform/pic24/` (clock, pins, UART, pulse capture), `src/rf32/bridge/rfxtrx.*` (RFXtrx protocol).

## Build

Needs MPLAB XC-DSC v4.00 or later (the first one with C++ for PIC24) and the PIC24F-GA-GB device pack:

| Tool | Where | Default path |
|---|---|---|
| MPLAB XC-DSC v4.00 | microchip.com, "MPLAB XC-DSC Compiler" | `C:\Microchip\xc-dsc\v4.00` (`XC_DSC_DIR`) |
| PIC24F-GA-GB DFP 1.11.479 | packs.download.microchip.com, `.atpack` (a zip) | `C:\Microchip\packs\PIC24F-GA-GB_DFP\1.11.479\xc16` (`PIC24_DFP`) |

```
python build.py          # build/rf32-rfxtrx433xl.hex: RFXtrx protocol
python build.py console  # build/console/rf32-rfxtrx433xl-console.hex: text console
python build.py clean
```

C++17, no exceptions, no RTTI, no heap. Last build: 57 KB of the 128 KB flash (69 KB for the console build), 3.1 KB of the 8 KB RAM plus the stack. 6 KB more of flash are reserved for the settings.

## RFXtrx protocol (default build)

USB serial port, 38400 baud 8N1, binary RFXtrx packets only: no log, no text. In Home Assistant, add the RFXCOM RFXtrx integration on the serial port, as for the original firmware. What the host sees:

| rf32 protocol | RFXtrx | Receive | Send |
|---|---|---|---|
| Arc | Lighting1 ARC | yes | on / off |
| Chacon DIO | Lighting2 AC (unit 1..16) | yes | on / off, group on / off |
| PT2262 / EV1527 | Lighting4 | yes | yes |
| Somfy RTS | RFY (id + unit = the 24-bit rf32 address) | yes | every RFY command: buttons, combinations, sun on / off, long presses; list / erase remotes |
| X10 | Lighting1 X10 | yes | on / off, all on / off, dim / bright |
| HomeEasy EU | Lighting2 HomeEasy EU | yes | on / off, group on / off |
| X10 security sensors and key fobs | Security1 X10 door / motion / remote | yes | - |
| Byron SX | Chime Byron SX | yes | yes |
| SelectPlus doorbells | Chime SelectPlus | yes | yes |
| ELRO AB400D, IMPULS, Chacon EMW200, RisingSun, Energenie 5-gang | Lighting1 | yes | on / off (also COCO GDR2 and Waveman, sent as RisingSun and ARC) |
| Energenie ENER002 / ENER010 | Lighting1 ENER010 (houses A..P), Lighting4 for other remotes | yes | on / off, all on / off |
| LightwaveRF | Lighting5 LightwaveRF | yes | on / off, group off, set level, moods 1..5 |
| Livolo | Lighting5 Livolo | yes | all off, toggle 1..10, scenes |
| Oregon, Nexus (Digoo R8H, Rubicson...), La Crosse TX and TX141, Fine Offset, Hideki, Ambient F007TH, RS8706W, WT450 | temperature, humidity, temperature + humidity, rain, wind, temperature + humidity + pressure, UV | yes | - |
| Maverick ET-732 / ET-733 | BBQ | yes | - |
| Oregon OWL CM119 / CM160 / CM180 | Energy ELEC2 / ELEC3 (frames with the total) | yes | - |
| Seamaid | none | not reported | - |

Each command is answered with ACK after the transmission, or NAK (unsupported command, AC dimming...). Long presses (2 s and more) are answered before the transmission: the hosts give up after 5 s. The receiving modes (ARC and the other Lighting1 plugs, AC, HomeEasy EU, X10, Lighting4, Oregon, Rubicson, La Crosse, FineOffset, Hideki, Byron SX with SelectPlus) can be switched off by the host (RFXmngr, Home Assistant options, Domoticz); "save" stores them in flash and they come back at power on. The status reports firmware type "Pro XL", version 1. Details: `src/rf32/bridge/rfxtrx.h`.

### Settings

Stored in the program flash, 0x14400..0x153FF (`pic24::ProgramFlash`): the Somfy rolling codes (`rts_<address>`) and the RFXtrx receiving modes (`rfx_modes`). The console command `settings` lists them. Flashing the firmware with a programmer erases them: pair the Somfy remotes again after that.

### Somfy RTS from the host

- **New remote.** No "program" step is needed in rf32 before using an id: its rolling code starts at 1. Pair it with the motor as with a real remote: hold PROG on a remote already paired until the motor jogs, then send "program" for the new id.
- **List remotes** (RFY command 0x06): one interface message (type 0x01, subtype 0x03) per known remote, with its number, id and unit, then ACK.
- **Erase this remote / erase all** (0x0D / 0x0E): forget the rolling codes. The motor still knows them: unpair it first, or it will ignore the remote until the codes catch up.

## Console (console build)

USB serial port, 38400 baud 8N1. One command per line:

```
somfy 1A2B3C up|down|stop|prog|toggle
dio C33C12 0 on|off
arc C 3 on|off
pt2262 ABCDE2
scan        look for the TH71221 SDEN pin again
status      PLL lock, dropped pulses
{"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}
```

Received messages come out as one JSON line each.

## First run

Use the console build until the radio works, then the default build.

1. **SDEN.** At boot the firmware drives each free pin in turn as the TH71221 SDEN line and keeps the one that makes the PLL lock (FS1/LD high). The console prints `TH71221 SDEN found: ...`. Put that pin first in `kSdenCandidates` in `main.cpp`. The scan drives unknown pins for a few milliseconds; a pin tied to a supply would see a short current pulse.
2. **Receive.** Press a 433 MHz remote next to the board: its JSON line should appear. Nothing: try `invertRx = true` in the `pic24::PulseIo` constructor (the data slicer output polarity is not known).
3. **Transmit.** `arc C 3 on` or a PT2262 code copied from a remote.
4. **Home Assistant.** Flash the default build and add the RFXCOM integration on the serial port.

## Not done yet

- **Flash writes on the hardware.** `pic24::ProgramFlash` (word program 0x4003, page erase 0x4042) is built, never run on the board. Check `settings` in the console after a Somfy press, then after a power cycle.
- **RSSI.** The TH71221 RSSI pin is not traced.
- **LEDs.** Not traced.
- **RFXtrx details.** No undecoded / raw packets, no dimming, no transmit power setting. The RFY remote list layout after the unit byte is not known. Never tried with a real Home Assistant: written from pyRFXtrx (the library of the integration) and checked by host tests only.

## Hardware facts

Sources: photos of the board with notes in `C:\dev\rfxcom` (`readme.md`, `wiring.md`), the RFXtrx User Guide, the RFXCOM firmware notes, the TH71221 and PIC24FJ128GA204 family datasheets.

| Part | Value |
|---|---|
| Product | RFXtrx433XL, 433.92 MHz, released 2018, end of support. "ProXL1" / "ProXL2" are firmware names, not hardware. |
| PCB | `RFXtrx V5.1`, built in the second half of 2019 (chip date codes). V5.0 exists for batches 3618, 4018. |
| MCU | PIC24FJ128GA202 (marking read): 128 KB flash, 8 KB RAM, 32 MHz (16 MIPS), 28-pin SOIC. Clocked from its internal 8 MHz FRC with the 4x PLL. |
| USB | FTDI FT230XQ USB-to-UART bridge, 38400 baud 8N1, on PIC pins 15 (RX) and 16 (TX). |
| Radio | Melexis TH71221 (IC1, marking `71221.2`), 8 MHz crystal, wired like the datasheet ASK application circuit (fig. 16): ASK/FSK pin grounded, 3-wire bus and lock detect on the PIC. |
| Update | UART bootloader (Microchip AN1157 style), firmware files AES-encrypted. Only the application area is published, not the bootloader. |
| ICSP | No header found: JP3 goes to VDD, RA0, RB2, RB4 and R12. Use the PIC pins MCLR (1), VSS (8), VDD (13), PGD1 (4), PGC1 (5): the other two PGx pairs carry radio and UART lines. |

## Before flashing

**Flashing through ICSP erases the RFXCOM bootloader and firmware for good.** RFXCOM publishes neither the bootloader nor an unencrypted image; only RFXCOM support could restore it. Opening the case and modifying the board voids the warranty. The RFXCOM licence forbids modifying or reverse engineering their software; this firmware is written from scratch and does not use it.

1. Connect an MPLAB Snap (3.3 V only, about 11 EUR) or a PICkit 4/5 to the PIC pins above, board powered by USB. USBasp and JTAG probes cannot program this PIC.
2. Read the device ID only (0x4C52 confirms the PIC24FJ128GA202), then the configuration and code-protection bits. Do not erase.
3. If code protection is off, read and save the full flash: the only possible backup.
4. Then only: erase and program `build/rf32-rfxtrx433xl.hex` (MPLAB IPE), preferably on a second unit.

Alternative without these risks: the current RFXCOM RFX-433 (ESP32-S3 + RFM69HW), which RFXCOM says can run user-written software. It needs an RFM69 driver in rf32.
