# RFXCOMProXL1: rf32 on the RFXtrx433XL

Goal: replace the firmware of an RFXCOM RFXtrx433XL (the hardware that runs RFXCOM's "ProXL1" firmware) with a firmware built on rf32.

Status: research only. No code yet. The radio chip is probably a Melexis TH71221; its wiring to the PIC must be measured before a driver can be written.

## What is known

Pin map of the PIC on this board: [pinout.md](pinout.md).

Sources: photos of the user's board with notes in `C:\dev\rfxcom` (`readme.md`, `wiring.md`: pin tables to fill in while measuring), the RFXtrx User Guide (rfxcom.com/download/RFXtrx_User_Guide.pdf), the RFXCOM firmware notes and history pages, the TH71221 datasheet. "Probable" means inferred, not confirmed. Nothing has been measured on the board yet.

| Part | Value |
|---|---|
| Product | RFXtrx433XL, 433.92 MHz, released 2018, end of support. "ProXL1" / "ProXL2" are firmware names, not hardware. |
| PCB | User's board: `RFXtrx V5.1`, built in the second half of 2019 (chip date codes). V5.0 exists for batches 3618, 4018. |
| MCU | PIC24FJ128GA202 (marking read on the chip): 128 KB flash, 8 KB RAM, 32 MHz (16 MIPS), 2.0-3.6 V, 28-pin SOIC, peripheral pin select. |
| USB | FTDI FT230XQ USB-to-UART bridge (marking read), 38400 baud 8N1. Not native USB. JP2 (`+5`, `GND`, `T`, `R`) gives the same UART without USB. |
| Radio | Probable Melexis TH71221 (IC1, marking `71221.2`): ASK/FSK transceiver, 27-930 MHz, 8 MHz crystal. Configured through a 3-wire serial interface (FS0/SDEN, RE/SCLK, TE/SDTA, OPMODE register); without it, it runs in a fixed pin-selected mode. Not a CC1101. |
| Update | UART bootloader (Microchip AN1157 style), firmware files AES-encrypted. Only the application area is published, not the bootloader. |
| ICSP | Not found yet. The 6-pad header JP3 beside the PIC is probably not ICSP: its traces (photo, not measured) go to VDD (pin 13), RA0 (2), RB2 (6), RB4 (11) and R12, none to a PGEC/PGED pin. Fallback: wires soldered on the PIC pins MCLR (1), VSS (8), VDD (13), PGD1 (4), PGC1 (5). JP1 (`BOOT`, 2 pads) probably forces the RFXCOM bootloader. |

## Blocking points

1. **The original firmware cannot be restored.** Programming through ICSP erases the bootloader. RFXCOM publishes neither the bootloader nor an unencrypted image. Only RFXCOM support could reflash it.
2. **New radio.** The TH71221 needs a new rf32 driver: a 3-wire bit-banged configuration (not standard SPI), and OOK through its data pins, like `Cc1101PulseRadio`. Its datasheet register map and the PIC-to-radio wiring must be read first.
3. **C++ compiler.** XC16 is C only. MPLAB XC-DSC v4.00 (June 2026) adds C++ for PIC24, C++14 by default, through VS Code only. rf32 uses C++17: test `-std=c++17` or keep the library C++14 compatible.
4. **New platform.** `src/rf32/platform/pic24`: input-capture timestamps for receive, timer-driven pin for transmit, UART to the FT230X, flash storage for settings.
5. **Licence.** The RFXCOM licence forbids modifying, reverse engineering or decompiling RFXCOM software. A firmware written from scratch does not use their software, but opening the case and modifying the board voids the warranty.

## Steps before writing code

1. Done: board opened and photographed (`C:\dev\rfxcom`).
2. Power off. With a multimeter, map JP3 to the PIC pins and look for a pad or via on PIC pins 1, 4 and 5 (MCLR, PGD1, PGC1), following `C:\dev\rfxcom\wiring.md`. Map the TH71221 pins to the PIC (SDEN, SCLK, SDTA, data in and out, RSSI) and the FT230X TX/RX.
3. Connect an MPLAB Snap (about 11 EUR, 3.3 V only) or a PICkit 4/5 to ICSP; USBasp and JTAG probes cannot program this PIC. Read the device ID only (0x4C52 confirms the PIC24FJ128GA202), then the configuration and code-protection bits. Do not erase.
4. If code protection is off, read and save the full flash image. This is the only way to have a backup.
5. Optional: record the PIC-to-radio signals with a logic analyser while the stock firmware receives and transmits.
6. Then only: erase and flash, preferably on a second unit.

Alternative without these risks: the current RFXCOM RFX-433 (ESP32-S3 + RFM69HW), which RFXCOM says can run user-written software. It needs an RFM69 driver in rf32, and no new platform.
