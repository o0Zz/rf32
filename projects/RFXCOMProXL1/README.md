# RFXCOMProXL1: rf32 on the RFXtrx433XL

Goal: replace the firmware of an RFXCOM RFXtrx433XL (the hardware that runs RFXCOM's "ProXL1" firmware) with a firmware built on rf32.

Status: research only. No code yet. The radio chip must be identified before a driver can be written.

## What is known

Sources: the RFXtrx User Guide (rfxcom.com/download/RFXtrx_User_Guide.pdf), the RFXCOM firmware notes and history pages, the device table in RFXflash, the Microchip product pages. "Probable" means inferred, not confirmed.

| Part | Value |
|---|---|
| Product | RFXtrx433XL, 433.92 MHz, released 2018, end of support. "ProXL1" / "ProXL2" are firmware names, not hardware. |
| PCB | V5.0 (batches 3618, 4018), V5.1 (batch 4918 and later). Batch number on the label under the case. |
| MCU | Probable PIC24FJ128GA202: 128 KB flash, 8 KB RAM, 32 MHz (16 MIPS), 2.0-3.6 V, 28 pins. RFXflash lists device ID 0x4C52 for this board family and the ProXL1 firmware does not fit in 64 KB. |
| USB | FTDI FT230X USB-to-UART bridge, 38400 baud 8N1. Not native USB. |
| Radio | Unknown "analogue transceiver" (QFN chip next to a crystal). Reports RSSI. Not a CC1101. |
| Update | UART bootloader (Microchip AN1157 style), firmware files AES-encrypted. Only the application area is published, not the bootloader. |
| ICSP | Probable 5-pin header JP1 next to the MCU (MCLR, VDD, VSS, PGD, PGC). To check with a multimeter. |

## Blocking points

1. **The original firmware cannot be restored.** Programming through ICSP erases the bootloader. RFXCOM publishes neither the bootloader nor an unencrypted image. Only RFXCOM support could reflash it.
2. **Unknown radio.** It needs a new rf32 radio driver, and maybe a new radio class if the chip is not configured by SPI.
3. **C++ compiler.** XC16 is C only. MPLAB XC-DSC v4.00 (June 2026) adds C++ for PIC24, C++14 by default, through VS Code only. rf32 uses C++17: test `-std=c++17` or keep the library C++14 compatible.
4. **New platform.** `src/rf32/platform/pic24`: input-capture timestamps for receive, timer-driven pin for transmit, UART to the FT230X, flash storage for settings.
5. **Licence.** The RFXCOM licence forbids modifying, reverse engineering or decompiling RFXCOM software. A firmware written from scratch does not use their software, but opening the case and modifying the board voids the warranty.

## Steps before writing code

1. Open the case. Note the PCB revision and batch. Photograph the MCU and the radio chip under magnification to read their markings.
2. Power off. With a multimeter, map JP1 to the PIC pins (MCLR, VDD, VSS, PGD, PGC). Map the radio chip pins to the PIC (SPI, data, enable) and the FT230X TX/RX.
3. Connect a PICkit 4/5 or MPLAB Snap to ICSP. Read the device ID only (0x4C52 confirms the PIC24FJ128GA202), then the configuration and code-protection bits. Do not erase.
4. If code protection is off, read and save the full flash image. This is the only way to have a backup.
5. Optional: record the PIC-to-radio signals with a logic analyser while the stock firmware receives and transmits.
6. Then only: erase and flash, preferably on a second unit.

Alternative without these risks: the current RFXCOM RFX-433 (ESP32-S3 + RFM69HW), which RFXCOM says can run user-written software. It needs an RFM69 driver in rf32, and no new platform.
