# RFXCOMProXL1: rf32 on the RFXtrx433XL

> [!CAUTION]
> ## 🛑 NO WAY BACK TO THE ORIGINAL RFXCOM FIRMWARE
>
> **Flashing rf32 on an RFXtrx433XL permanently erases the RFXCOM firmware, its bootloader and its decryption key.**
>
> - **You cannot make a backup first**: the PIC is read-protected.
> - **You cannot reinstall the RFXCOM firmware afterwards**: the files RFXCOM publishes are encrypted, and only the erased bootloader can load them. RFXflash will no longer work.
> - **Only the original PIC keeps the RFXCOM firmware.** To be able to go back, use a second unit, or replace the PIC with a new PIC24FJ128GA202 and keep the original one untouched.
> - **This firmware has not run on a real board yet**: the radio may not work.
>
> **Do not flash your only working RFXCOM.**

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

USB serial port, 38400 baud 8N1, binary RFXtrx packets only: no log, no text. In Home Assistant, add the RFXCOM RFXtrx integration on the serial port, as for the original firmware. Every device type of the original firmware, and what rf32 does with it:

| RFXtrx type | Devices | rf32 protocol | Receive | Send |
|---|---|---|---|---|
| 0x10 Lighting1 | X10 lighting | X10 | yes | on / off, all on / off, dim / bright |
| 0x10 Lighting1 | ARC (KlikAanKlikUit, Chacon, Intertechno with code wheels) | Arc | yes | on / off |
| 0x10 Lighting1 | ELRO AB400D (Flamingo, Sartano, Brennenstuhl) | ElroAb400d | yes | on / off |
| 0x10 Lighting1 | Waveman | Arc (same codes) | as ARC | on / off |
| 0x10 Lighting1 | Chacon EMW200 | ChaconEmw200 | yes | on / off |
| 0x10 Lighting1 | IMPULS | Impuls | yes | on / off |
| 0x10 Lighting1 | RisingSun (RSL366, Conrad, PROmax) | RisingSun | yes | on / off |
| 0x10 Lighting1 | COCO GDR2 | RisingSun (same codes) | as RisingSun | on / off |
| 0x10 Lighting1 | Energenie ENER010 / ENER002 | EnergenieEner002 | yes (houses A..P; other remotes as Lighting4) | on / off, all on / off |
| 0x10 Lighting1 | Energenie 5-gang, Etekcity ZAP | Energenie5 | yes | on / off |
| 0x10 Lighting1 | Philips SBC | - | not supported | not supported |
| 0x10 Lighting1 | HQ COCO-20 | - | not supported | not supported |
| 0x11 Lighting2 | AC (Chacon DIO, KlikAanKlikUit, HomeEasy UK) | ChaconDio | yes | on / off, group on / off (no dimming) |
| 0x11 Lighting2 | HomeEasy EU | HomeEasyEu | yes | on / off, group on / off |
| 0x11 Lighting2 | ANSLUT | - | not supported | not supported |
| 0x11 Lighting2 | Kambrook RF3672 | Kambrook | yes | on / off |
| 0x12 Lighting3 | Ikea Koppla | - | not supported | not supported |
| 0x13 Lighting4 | PT2262 / EV1527 fixed codes (remotes, door contacts, motion detectors) | Pt2262 | yes | yes |
| 0x14 Lighting5 | LightwaveRF, Siemens | LightwaveRf | yes | on / off, group off, set level, moods 1..5 (no lock / unlock, no relay open / close / stop) |
| 0x14 Lighting5 | Livolo (1-10) | Livolo | yes | all off, toggle 1..10, scenes |
| 0x14 Lighting5 | EMW100 | - | not supported | not supported |
| 0x14 Lighting5 | BBSB | - | not supported | not supported |
| 0x14 Lighting5 | MDREMOTE (106, 107, 108) | - | not supported | not supported |
| 0x14 Lighting5 | Conrad RSL2 | - | not supported | not supported |
| 0x14 Lighting5 | TRC02 RGB, TRC02_2 | - | not supported | not supported |
| 0x14 Lighting5 | Aoke | - | not supported | not supported |
| 0x14 Lighting5 | Eurodomest | - | not supported | not supported |
| 0x14 Lighting5 | Livolo appliance | - | not supported | not supported |
| 0x14 Lighting5 | RGB432W | - | not supported | not supported |
| 0x14 Lighting5 | Legrand CAD | - | not supported | not supported |
| 0x14 Lighting5 | Avantek | - | not supported | not supported |
| 0x14 Lighting5 | IT (Intertek) | - | not supported | not supported |
| 0x14 Lighting5 | Kangtai, Cotech | - | not supported | not supported |
| 0x15 Lighting6 | Blyss (Castorama, Brico Depot) | Blyss | yes | on / off, group on / off |
| 0x16 Chime | Byron SX | ByronSx | yes | yes |
| 0x16 Chime | SelectPlus (Action, Quhwa, 1 by One) | SelectPlus | yes | yes |
| 0x16 Chime | Byron MP001 | - | not supported | not supported |
| 0x16 Chime | SelectPlus3 | - | not supported | not supported |
| 0x16 Chime | Envivo | - | not supported | not supported |
| 0x17 Fan | Siemens SF01, Itho, Lucci Air, SEAV, Westinghouse, Casafan, Falmec... | - | not supported | not supported |
| 0x18 Curtain1 | Harrison | - | not supported | not supported |
| 0x19 Blinds1 BlindsT6 | Dooya (DC305, DC1602, DC2700...), Brel, ESMO, YOODA, Rohrmotor24 | Dooya | yes | open / close / stop / confirm / light |
| 0x19 Blinds1 | RollerTrol, Hasta, A-OK, Raex, Media Mount, Forest, Chamberlain, Sunpery, Dolat, ASP, Screenline, Zemismart... | - | not supported | not supported |
| 0x1A RFY | Somfy RTS | SomfyRts | yes | every RFY command: buttons, combinations, sun on / off, long presses; list / erase remotes |
| 0x1A RFY | ASA | - | not supported | not supported |
| 0x1B Home Confort | TEL-010 | - | not supported | not supported |
| 0x20 Security1 | X10 security door / motion sensors, key fobs | X10Security | yes | not supported |
| 0x20 Security1 | KD101, SA30 / SA33 smoke detectors, Meiantech / Atlantic, RM174RF | - | not supported | not supported |
| 0x21 Security2 | KeeLoq | - | not supported | not supported |
| 0x28 Camera1 | X10 Ninja / Robocam | - | not supported | not supported |
| 0x30 Remote | ATI Remote Wonder, Medion, PC remote | - | not supported | not supported |
| 0x31 Blinds2 | Brel, Dooya bidirectional (DDxxxx) | - | not supported | not supported |
| 0x40-0x43 Thermostat1-4 | Digimax, HE105, RTS10, Mertik G6R | - | not supported | not supported |
| 0x48 Radiator1 | Smartwares radiator valve | - | not supported | not supported |
| 0x4E BBQ | Maverick ET-732 / ET-733 | MaverickEt73x | yes | not supported |
| 0x4F Temp + rain | Alecto WS1200 and similar | Rs8706w (RS8706W, a rf32 addition) | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | Oregon Scientific (v2.1, v3.0) | Oregon | yes | not supported |
| 0x50 Temperature | Oregon v1.0 (THN128, THR128, THR138, THC138) | OregonV1 | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | La Crosse TX2 / TX3 / TX4 / TX17, WS2300 (rf32: TX141) | LaCrosseTx, LaCrosseTx141 | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | Rubicson, Digoo R8H, Nexus, TFA 30.3197 | Nexus | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | Viking, Alecto (Fine Offset WH2) | FineOffsetWh2 | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | TFA, Cresta, Hideki | Hideki | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | WT260 / WT440 / WT450 | Wt450 | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | Ambient F007TH, TFA 30.3208 (rf32 addition, under the TFA 30.3133 / EW109 labels) | AmbientF007th | yes | not supported |
| 0x50-0x52 Temp / Hum / Temp + Hum | Other brands (Imagintronix, Opus XT300, Alecto WS4500...) | - | not supported | not supported |
| 0x53 Barometric | Oregon pressure alone | - | not supported | not supported |
| 0x54 Temp + Hum + Baro | Oregon BTHR918, BTHR968 (also BTHGN129) | Oregon | yes (no forecast) | not supported |
| 0x55 Rain | Oregon, La Crosse, Hideki... | Oregon, Hideki, LaCrosseTx141... | yes | not supported |
| 0x56 Wind | Oregon WGR800 / WGR968, La Crosse, Hideki... | Oregon, Hideki, LaCrosseTx141 | yes | not supported |
| 0x57 UV | Oregon UVN800, UVN128 / UVR128 | Oregon | yes | not supported |
| 0x57 UV | TFA UV (with temperature) | - | not supported | not supported |
| 0x58 Date / time | Oregon RTGR328N | - | not supported | not supported |
| 0x59 Current | OWL CM113, Electrisave | - | not supported | not supported |
| 0x5A Energy | OWL CM119 / CM160 (ELEC2), CM180 (ELEC3) | Oregon | yes (frames with the total) | not supported |
| 0x5B Current + energy | OWL CM180i | - | not supported | not supported |
| 0x5C Power | Revolt | - | not supported | not supported |
| 0x5D Weight | Oregon BWR101 / BWR102, GR101 | - | not supported | not supported |
| 0x5E Gas, 0x5F Water | RFXmeter gas / water | - | not supported | not supported |
| 0x60 Cartelectronic | TIC, encoder | - | not supported | not supported |
| 0x70 RFXSensor, 0x71 RFXMeter | RFXCOM sensors and meters | - | not supported | not supported |
| - | Seamaid pool light (rf32 addition) | Seamaid | not reported (no RFXtrx type) | not supported |

"Not supported" types are ignored on receive and answered with NAK when the host sends them. Most of them need captures of a real remote first: see "RFXCOM protocols not supported yet" in [doc/protocols.md](../../doc/protocols.md). The device list follows the packet types of the RFXtrx SDK; RFXCOM adds models to some types over time.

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
| ICSP | JP1, 5 pads partly under the PIC, is probably the header (see [pinout.md](pinout.md), not measured). JP3 is not: it goes to VDD, RA0, RB2, RB4 and R12. Otherwise use the PIC pins MCLR (1), VSS (8), VDD (13), PGD1 (4), PGC1 (5): the other two PGx pairs carry radio and UART lines. |

## Before flashing

**Flashing through ICSP erases the RFXCOM bootloader and firmware for good.** RFXCOM publishes neither the bootloader nor an unencrypted image; only RFXCOM support could restore it. Opening the case and modifying the board voids the warranty. The RFXCOM licence forbids modifying or reverse engineering their software; this firmware is written from scratch and does not use it.

1. Connect an MPLAB Snap (3.3 V only, about 11 EUR) or a PICkit 4/5 to the PIC pins above, board powered by USB. USBasp and JTAG probes cannot program this PIC.
2. Read the device ID only (0x4C52 confirms the PIC24FJ128GA202), then the configuration and code-protection bits. Do not erase.
3. If code protection is off, read and save the full flash: the only possible backup.
4. Then only: erase and program `build/rf32-rfxtrx433xl.hex` (MPLAB IPE), preferably on a second unit.

Alternative without these risks: the current RFXCOM RFX-433 (ESP32-S3 + RFM69HW), which RFXCOM says can run user-written software. rf32 has an RFM69 driver, not tested on hardware; an ESP32-S3 build and the GPIOs wired to the RFM69 are missing. Other RFXCOM boards: see [pinout.md](pinout.md#other-rfxcom-boards).
