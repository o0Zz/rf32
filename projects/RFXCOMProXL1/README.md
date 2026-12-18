# RFXCOMProXL1: rf32 on the RFXtrx433XL

Firmware for an RFXCOM RFXtrx433XL (the hardware that runs RFXCOM's "ProXL1" firmware), built on rf32: receives and sends the 433.92 MHz protocols of the library, prints each message as JSON on the USB serial port.

Status: builds, host tests pass, **never run on the board yet**. The TH71221 SDEN pin is not traced: the firmware looks for it at boot.

- Pin map: [pinout.md](pinout.md).
- Firmware: [main.cpp](main.cpp). Library parts: `src/rf32/radio/th71221.*` (radio driver), `src/rf32/platform/pic24/` (clock, pins, UART, pulse capture).

## Build

Needs MPLAB XC-DSC v4.00 or later (the first one with C++ for PIC24) and the PIC24F-GA-GB device pack:

| Tool | Where | Default path |
|---|---|---|
| MPLAB XC-DSC v4.00 | microchip.com, "MPLAB XC-DSC Compiler" | `C:\Microchip\xc-dsc\v4.00` (`XC_DSC_DIR`) |
| PIC24F-GA-GB DFP 1.11.479 | packs.download.microchip.com, `.atpack` (a zip) | `C:\Microchip\packs\PIC24F-GA-GB_DFP\1.11.479\xc16` (`PIC24_DFP`) |

```
python build.py          # build/rf32-rfxtrx433xl.hex
python build.py clean
```

C++17, no exceptions, no RTTI, no heap. Last build: 66 KB of the 128 KB flash, 3.3 KB of the 8 KB RAM plus the stack.

## Console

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

1. **SDEN.** At boot the firmware drives each free pin in turn as the TH71221 SDEN line and keeps the one that makes the PLL lock (FS1/LD high). The console prints `TH71221 SDEN found: ...`. Put that pin first in `kSdenCandidates` in `main.cpp`. The scan drives unknown pins for a few milliseconds; a pin tied to a supply would see a short current pulse.
2. **Receive.** Press a 433 MHz remote next to the board: its JSON line should appear. Nothing: try `invertRx = true` in the `pic24::PulseIo` constructor (the data slicer output polarity is not known).
3. **Transmit.** `arc C 3 on` or a PT2262 code copied from a remote.

## Not done yet

- **Settings in flash.** Somfy RTS rolling codes are kept in RAM only: after a reset a Somfy receiver ignores this transmitter until it is paired again. Needs a `FlashRegion` on the PIC24 program flash.
- **RSSI.** The TH71221 RSSI pin is not traced.
- **LEDs.** Not traced.
- **RFXCOM protocol.** The console speaks rf32 JSON, not the RFXtrx binary protocol: Home Assistant's RFXCOM integration will not see it.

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
