# Protocols

| Protocol | Band | Devices | RX | TX | Status |
|----------|------|---------|----|----|--------|
| `Sauter` | 868.38 MHz 2-FSK packets | Sauter electric heaters: remote commands and heater acknowledgements, sends as a learned duplicate of a remote | yes | yes | Frames checked against 10 captures of the original remote, remote and heater received on the ESP32 carrier |
| `SomfyRts` | 433.42 MHz OOK | Somfy RTS blinds, gates, garage doors | yes | yes | Written from the public protocol description, not tested on hardware yet |
| `ChaconDio` | 433.92 MHz OOK | Chacon DIO / HomeEasy plugs, switches | yes | yes | Ported from ozHardware `drv_chacon_dio` |
| `Seamaid` | 433.92 MHz OOK | Seamaid pool light | yes | yes | Ported from ozHardware `drv_light_seamaid` |
| `Nexus` | 433.92 MHz OOK | Nexus format sensors: temperature / humidity (Digoo DG-R8H, Nexus, FreeTec NC-7345, Sencor, TFA 30.3209), temperature with CRC (Rubicson, InFactory, TFA 30.3197) | yes | (tests) | Digoo R8H ported from ozHardware `drv_digoo_r8h`, CRC variant from rtl_433 `rubicson.c` |
| `Rs8706w` | 433.92 MHz OOK | RS8706W weather station sensor | yes | (tests) | Ported from ozHardware `drv_rs8706w_weatherlink` |
| `Pt2262` | 433.92 MHz OOK | PT2262 / EV1527 fixed code remotes, door contacts, motion detectors | yes | yes | Written from the public coding, not tested on hardware yet |
| `Arc` | 433.92 MHz OOK | Plugs with code wheels: older KlikAanKlikUit, Chacon / DI.O, Intertechno | yes | yes | Decodes a remote captured by RFXCOM, not tested on hardware yet |
| `Oregon` | 433.92 MHz OOK | Oregon Scientific sensors, versions 2.1 and 3.0: temperature, humidity, rain, wind, pressure (BTHR918, BTHR968, BTHGN129), UV (UVN800, UVR128 / UVN128); OWL CM119 / CM160 / CM180 energy monitors (power, total energy) | yes | no | Decodes published messages of real sensors; pressure and UV checked against the rtl_433 test captures values; OWL written from the rtl_433 field positions, no capture; not tested on hardware yet |
| `OregonV1` | 433.92 MHz OOK | Oregon Scientific version 1.0 thermometers (THN128, THR128, THR138, THC138) | yes | (tests) | Written from rtl_433 `oregon_scientific_v1.c`, decodes frames with the distorted timings it documents, not tested on hardware yet |
| `LaCrosseTx` | 433.92 MHz OOK | La Crosse TX2 / TX3 / TX4 / TX17 temperature and humidity sensors | yes | (tests) | Written from rtl_433 `lacrosse.c`, not tested on hardware yet |
| `FineOffsetWh2` | 433.92 MHz OOK | Fine Offset WH2 temperature / humidity and clones (Alecto, TFA 30.3157, Telldus) | yes | (tests) | Written from rtl_433 `fineoffset.c`, not tested on hardware yet |
| `HomeEasyEu` | 433.92 MHz OOK | HomeEasy EU remotes, switches, door and motion sensors (HE300EU, HE301, HE8xx) | yes | yes | Written from RFLink Plugin_015, decodes its examples, not tested on hardware yet |
| `X10` | 433.92 MHz OOK | X10 RF lighting remotes and modules | yes | yes | Written from rtl_433 `x10_rf.c`, not tested on hardware yet |
| `X10Security` | 433.92 MHz OOK | X10 security: DS10A / DS18 door sensors, MS10A / MS18 motion sensors, KR10A / KR15A / KR18 key fobs, SH624 | yes | no | Written from rtl_433 `x10_sec.c`, decodes the events of its test captures, not tested on hardware yet |
| `ByronSx` | 433.92 MHz OOK | Byron SX doorbells | yes | yes | Written from RFLink Plugin_072, decodes its capture, not tested on hardware yet |
| `ElroAb400d` | 433.92 MHz OOK | ELRO AB400D plugs with DIP switches: Flamingo, Sartano, Brennenstuhl, SilverCrest, Phenix | yes | yes | Written from rc-switch and pilight, RFXCOM switch tables, not tested on hardware yet |
| `Impuls` | 433.92 MHz OOK | IMPULS plugs with DIP switches (Action) | yes | yes | Written from pilight `impuls.c`, not tested on hardware yet |
| `ChaconEmw200` | 433.92 MHz OOK | Chacon EMW200 plugs (channel A..C, buttons 1..4) | yes | yes | Written from rfcontroljs, not tested on hardware yet |
| `RisingSun` | 433.92 MHz OOK | Rising Sun RSL366, Conrad, PROmax, COCO GDR2 / Chacon 54660, Maplin plugs (rc-switch "type B") | yes | yes | Written from rc-switch and rfcontroljs, not tested on hardware yet |
| `Energenie5` | 433.92 MHz OOK | Energenie 5-gang and Etekcity ZAP plugs | yes | yes | Layout from Etekcity codes captured by users, decodes them, not tested on hardware yet |
| `EnergenieEner002` | 433.92 MHz OOK | Energenie ENER002 / ENER010 sockets and remotes, MiHome legacy OOK sockets | yes | yes | Command bits and timings from pyenergenie (ENER314 board), not tested on hardware yet |
| `LightwaveRf` | 433.92 MHz OOK | LightwaveRF switches, dimmers, remotes and WiFi link | yes | yes | Written from the LightwaveRF 433 MHz protocol notes (R. Tidey), not tested on hardware yet |
| `Dooya` | 433.92 MHz OOK | Dooya one-way blind and tubular motors (DC90, DC305, DC1602, DC2700...), Brel, ESMO, YOODA, Rohrmotor24 | yes | yes | Written from ESPHome, rtl_433 and RFLink, decodes DC1602 captures, not tested on hardware yet |
| `Kambrook` | 433.92 MHz OOK | Kambrook remote power points (RF3399, RF3405, RF3672, RF3689, RF4471R, Australia) | yes | yes | Written from RFLink Plugin_008 and the BeyondLogic reverse engineering, decodes the raw RFLink capture, not tested on hardware yet |
| `Blyss` | 433.92 MHz OOK | Blyss remotes, switches, sockets, lamp holders (Castorama, Brico Depot) | yes | yes | Written from SkyWodd's reverse engineering and RFLink Plugin_006, decodes captures of real remotes, not tested on hardware yet |
| `Livolo` | 433.92 MHz OOK | Livolo wall switches and remotes | yes | yes | Written from the Livolo Arduino libraries, not tested on hardware yet |
| `SelectPlus` | 433.92 MHz OOK | SelectPlus doorbells (Action 200689101 / 200689103), Quhwa, 1 by One | yes | yes | Written from RFLink Plugin_070 and rtl_433 `quhwa.c`, decodes the RFLink capture, not tested on hardware yet |
| `Hideki` | 433.92 MHz OOK | Hideki sensors: Cresta, TFA, Hama, Bresser, Auriol thermo-hygrometers, rain gauges, anemometers | yes | (tests) | Written from rtl_433 `hideki.c`, decodes rtl_433 test captures, not tested on hardware yet |
| `LaCrosseTx141` | 433.92 MHz OOK | La Crosse TX141TH-Bv2, TX141-Bv2 / Bv3, TX141W, TX145wsdth, TFA 30.3221, ThermoPro | yes | (tests) | Written from rtl_433 `lacrosse_tx141x.c`, decodes rtl_433 test captures, not tested on hardware yet |
| `Wt450` | 433.92 MHz OOK | WT450 / WT450H / WT260H / WT405H / WT440H thermo-hygrometers (UPM, Esic, Unitec) | yes | (tests) | Written from rtl_433 `wt450.c`, decodes the example frames of its protocol description, not tested on hardware yet |
| `MaverickEt73x` | 433.92 MHz OOK | Maverick ET-732 / ET-733 BBQ thermometers (two probes) | yes | (tests) | Written from rtl_433 `maverick_et73x.c`, encoder checked against its raw preamble, no capture, not tested on hardware yet |
| `AmbientF007th` | 433.92 MHz OOK | Ambient Weather F007TH / F012TH, TFA 30.3208.02, SwitchDoc F016TH | yes | (tests) | Written from rtl_433 `ambient_weather.c`, decodes rtl_433 test captures, not tested on hardware yet |

The ozHardware drivers ran with plain 433 MHz modules on an Arduino. In rf32 they run on a CC1101 in OOK mode: the timings are the same, the receive ranges are wider, but none of the 433 MHz protocols has been tried on the CC1101 yet.

## Somfy RTS

- A virtual remote is a 24-bit address of your choice plus a rolling code that increases on every press. The motor ignores codes it has already seen, so the code must survive reboots: the `SomfyRts` protocol keeps it in the settings under `rts_<address>` (e.g. `rts_1A2B3C`), saved before each transmission. Every message with `rollingCode = 0` gets it: `SomfyRts::message()`, JSON from MQTT. A non-zero `rollingCode` is sent as is and the counter moves past it.
- Taking over the address of an existing remote: `somfy.setNextRollingCode(address, code)` with a code above the remote's last one.
- Send a press with `hub.send(SomfyRts::message(address, button))`. `SomfyButton`: `Up`, `Down`, `My` (stop), `Prog`, `Toggle` for one-button gates and garage doors (code `0xC`, open / stop / close in turn), and the other codes. Codes and byte order follow ESPSomfy-RTS (address bytes 4-6 most significant first).
- Not sure what your gate remote sends? Press it: the JSON shows `"command"` and `"raw"`. If it is not `0xC`, send that code: `static_cast<SomfyButton>(code)`.
- Pairing: hold PROG on a remote already paired with the motor until it jogs, then send `SomfyButton::Prog` within a few seconds.
- The real remotes are decoded too (address, button, rolling code), so their presses show up in Home Assistant.
- The checksum is a 4-bit XOR: it cannot detect every corruption. The hub only reports frames that decode completely; one wrong button is possible in a noisy place.

## Chacon DIO

`ChaconDio::message(senderId, unit, on)` is a press of a remote with that 26-bit id, `groupMessage(senderId, on)` switches all its units. Pairing: hold the plug button until it blinks, then send "on" for the unit. Use the id of your existing remote (read it from the JSON output) to control plugs already paired with it.

## PT2262 / EV1527 and ARC

- `Pt2262` reports any 24-bit fixed code: `address` is the first 20 bits, `raw` the last 4, `pulse_us` the pulse length of that remote. To copy a remote, press it, then send the same JSON back, or `Pt2262::message(0xABCDE2, pulseUs)`. Some receivers only accept a pulse length close to the one of their remote.
- `Arc::message('C', 3, on)` is the remote with the wheels on C and 3. No pairing.
- ARC remotes contain a PT2262: both protocols decode them. The first one added to the hub reports the frame, so add `Arc` before `Pt2262`. Without `Arc`, these remotes are reported as plain codes.
- The other plugs with a PT2262 give a meaning to the same codes. Add the most specific first: `RisingSun`, `ChaconEmw200`, `Energenie5`, `EnergenieEner002`, `Impuls`, `Arc`, `ElroAb400d`, then `Pt2262`. Some codes are valid in two formats (an EMW200 "off" is also a RisingSun "off"): the first one reports them.
- `ElroAb400d::message(system, device, on)` and `Impuls::message(...)`: the DIP switches, switch 1 / A = bit 4, 1 = switch on. The usual remotes have one device switch on: A = 16, B = 8, C = 4, D = 2, E = 1.
- `RisingSun::message(system 0..3, unit 1..4, on)`, `ChaconEmw200::message('A'..'C', 1..4, on)`, `Energenie5::message(jumpers, button 1..5, on)`.
- `EnergenieEner002::message(house address, socket 1..4 or 0 for all, on)`. The house address is 20 bits: copy it from a press of the remote, or pick one and pair the socket (hold its button until it flashes, then send "on"). Only codes with a short pulse of 170..250 us are taken; other EV1527 remotes stay `Pt2262`.

## LightwaveRF

- `address` is the transmitter id and sub id (the room of the WiFi link) as 6 hex digits, `unit` the device 1..16. The devices learn a transmitter: hold the pairing button, then send `LightwaveRf::message(address, unit, true)`. Any address of your choice works.
- On / Off, all off (`Command::Off`, group, unit 0), `LightwaveRf::level(address, unit, 0..31)`, dim down / up (`Command::Raw`, `kDimDown` / `kDimUp`), start a mood (`Command::Raw`, `kMood + n`, unit 16).
- No checksum: a message is reported once two copies agree (the devices also need two).

## Dooya

- `address` is the 28-bit id of the remote (the 24-bit id and the high nibble of the channel byte, constant on a remote), `unit` the channel 1..15. Channel 0 (all): group, unit 0.
- Commands Up, Down, Stop, Prog; the light key of some remotes is `Raw` `Dooya::kLight` (0x0F). Other codes are reported as `Raw`.
- Pairing a new id: press program twice on a remote already paired with the motor (2 beeps), then send Prog (5 beeps). Some motors also learn a few repeats of Prog alone; sending too many repeats can enter the limit setting.
- Sending: the press code only (0x11, 0x33...). The remotes add the release code (0x1E, 0x3C); the motors tested by the ESPHome users do not need it.
- The bidirectional Dooya motors (FSK, encrypted, RFXtrx Blinds2 DDxxxx) are not supported.

## Kambrook

- `address` is the house (A..D = 0..3) in bits 24-25 and the 24-bit address of the remote below: `0x1ABCDEF` is house B, address `ABCDEF`. `unit` is the button 1..5.
- On / off only: the remotes have no group command.
- No checksum (fixed preamble 0x55 and trailer 0xFF only): a frame is reported once received twice in a row.

## Blyss

- `address` is the global channel and the 16-bit address of the remote (`0x795F7`: global channel 7, address `95F7`), `unit` the channel 1..5. All channels: group, unit 0.
- Pairing: hold the button of the socket until its LED blinks, then send `Blyss::message(address, unit, true)` within a few seconds. Any address works. A receiver keeps up to 4 transmitters.
- Each press carries the next rolling code of the list (0x98, 0xDA, 0x1E, 0xE6, 0x67) and a token. The protocol fills both when the message has none. Sockets do not store them; RFXCOM says some motors follow the sequence, so a real remote used in parallel can desynchronise them (send the command again).
- Not known yet: how real remotes change the token, and whether their "all on / off" keys send status 2 / 3 (what rf32 sends) or channel 0 with status 0 / 1. Both are decoded.

## Livolo, SelectPlus

- `Livolo::message(remote, button)` toggles the switches paired with that button (1..10 of the full remote). All off: `Command::Off`. Scenes and the mini remote keys: `Command::Raw` with the key code. To pair, hold the switch button until it beeps, then send. Made-up remote ids work too (Livolo Arduino library).
- `SelectPlus::message(address)` rings a bell set to that address: copy it from a received push of its button.

## Weather sensors (Nexus, La Crosse, Fine Offset, Hideki, F007TH)

- Receive only in practice (encoders exist for the tests). `address` is the id of the sensor: it changes when the battery is replaced.
- La Crosse sends temperature and humidity in two messages, each with one value.
- Fine Offset sensors without humidity send 0xFF: the message has the temperature only.
- `Hideki` reports thermo-hygrometers, thermometers, rain gauges (mm) and anemometers (m/s). `unit` is the channel; rain gauges and anemometers use 4.
- `LaCrosseTx141`: the TX141TH and TX141W have a check value, one packet is enough. The TX141-Bv2 / Bv3 thermometers have none: they are reported when two packets match, and cannot be sent.
- `AmbientF007th` reports Celsius; the sensor sends Fahrenheit tenths, so the value is rounded to 0.1 C.
- `Nexus` covers one row format used by many brands. Its last byte is the humidity (Digoo DG-R8H, Nexus, FreeTec...) or a CRC on temperature only sensors (Rubicson, InFactory, TFA 30.3197): a row whose last byte is its CRC is reported without humidity. One humidity reading in 256 can look like a CRC and lose its humidity; the next reading has it again.

## HomeEasy EU, X10, Byron SX

- `HomeEasyEu::message(address, channel, on, group)`: put the receiver in learning mode, then send "on". Command words are those of RFLink, which it says both the HE3xx and HE8xx receivers accept.
- `X10::message('A', 1, on)`. All lights on / all units off: `group`. Dim / bright: `Command::Raw` with `X10::kDim` / `X10::kBright`.
- `ByronSx::message(address, sound)`: rings the doorbell with that sound.

## Oregon Scientific

- Receive only. `address` is the sensor type then the rolling code (`0x1D2085`: type `1D20`, code `85`). The code changes with the battery. `unit` is the channel as sent: sensors with a 3-position switch send 1, 2, 4.
- The known types are in the table at the top of `oregon.cpp`. A new model with the same data format is one more line.
- `rain_mm` is the running total counted by the sensor. Rain rate, forecast and comfort are not supported.
- Version 1.0 thermometers are the separate `OregonV1` protocol (other coding): `address` is the rolling id 0..15, `unit` the channel 1..3.
- RTGR328N: the temperature / humidity frames are decoded, the radio clock frames are not (no host shows them: the RFXtrx date / time packet is unknown to pyRFXtrx).
- `pressure` in hPa: BTHR918 (byte + 795), BTHR968 (byte + 856), BTHGN129 (byte x 2 + 600, the rtl_433 offset: adjust to your altitude). `uv`: UV index of the UVN800 and UVR128 / UVN128.
- OWL energy monitors use the same radio format. CM119 / CM160: `address` `0xC16000` + meter id, `power` = current x 230 V (the meter measures current only), `energy` from its total with the rtl_433 correction (x 1.12). CM180: `address` `0xC18xxxx0`, `power` in W, `energy` (kWh) only in the frames that carry the total (sequence 0), battery. CM180i (3 phases) is not supported.

## X10 security

- Receive only. `address` is the 16-bit id of the sensor, `rawCommand` the event byte without its battery bit (see `x10_security.h`), `battery_low` in every message.
- Door and motion sensors give `On` (open / motion) and `Off` (closed / no motion): a binary sensor in Home Assistant. Bit `0x40` of `rawCommand` is the tamper flag, bit `0x04` the "max" (no entry delay) switch of door sensors.
- Key fobs give `Raw` with the event: arm `0x06`, disarm `0x86`, panic `0x26` / `0x88` / `0x98`, lights `0x42` / `0xC2` / `0x46` / `0xC6`.

## Maverick ET-732 / ET-733

- Receive only in practice (the encoder emulates a transmitter for the tests). `temperature` is probe 1, `temperature_2` probe 2, whole degrees Celsius.
- No checksum: the digest hides a session id the transmitter draws at each reset or battery change. That id is the `address`, so the device changes in Home Assistant after a battery change. A reading is reported when two of the four messages agree.

## RFXCOM protocols not supported yet

No public description of the radio format was found for these; each one needs captures of a real remote (`dump on` in the console, or the raw pulse dump of the web page) before it can be written:

- Lighting5: Conrad RSL2, EMW100, BBSB, MDREMOTE, Aoke, TRC02 RGB, Livolo appliance, RGB432W, Eurodomest, Legrand CAD, Avantek, IT, Kangtai, ProMax.
- Blinds: the Blinds1 types other than BlindsT6 (RollerTrol, Hasta, A-OK, Raex, Media Mount, Forest...), Blinds2 DDxxxx (bidirectional Dooya).
- Oregon CM180i (three phase meter).

## Sauter protocol

Reverse engineered from the original remote: SPI sniffing between its MCU and its CC1101 (radio configuration), then radio captures (frames).

Radio: 868.38 MHz, 2-FSK, 28.5 kHz deviation, 9.6 kBaud, Manchester, sync word `0x5056`, 24 bytes preamble, variable packet length, no hardware CRC.

The frequency registers read from the remote give 868.25 MHz, but a real remote received on the ESP32 carrier decodes only from 868.34 to 868.44 MHz (`sweep` console command): at 868.25 MHz the signal is strong but at the edge of the 200 kHz receive filter, and no sync word is detected. rf32 uses 868.38 MHz.

Frame (25 bytes after the CC1101 length byte `0x19`):

| Index | Value | Meaning |
|-------|-------|---------|
| 0 | `00` | Unknown, always 0 |
| 1 | `20` | Start of frame |
| 2-4 | `5A B5 07` | Remote id |
| 5 | `52` | Block tag |
| 6 | mode | `00` off, `20` comfort, `18` eco, `28` boost |
| 7 | temperature | `(T - 12) * 2`, 0.5 °C steps, `00` when off |
| 8 | `00` | |
| 9-12 | `54 00 00 00` | Block tag + unknown |
| 13 | `62` | Block tag |
| 14-15 | `00 56` | **Unconfirmed**: looks like room temperature x 4, big endian (`0x0056` = 21.5 °C) |
| 16 | `02` | Unknown |
| 17-20 | `70 00 00 00` | Block tag + unknown |
| 21-22 | `0E 16` | Heater address (`08 0B` in the first captures, another heater) |
| 23 | checksum | XOR of bytes 1 to 22 |
| 24 | `77` | End of frame |

The heater answers each remote frame about 100 ms later. The remote repeats its frame (about every 0.7 s) until the acknowledgement shows the new mode; the first acknowledgement often still shows the old one.

Heater acknowledgement (21 bytes):

| Index | Value | Meaning |
|-------|-------|---------|
| 0 | `00` | |
| 1 | `20` | Start of frame |
| 2-3 | `0E 16` | Heater address |
| 4 | `08` | Unknown |
| 5 | `57` | Block tag |
| 6 | mode | Mode now applied, same codes as the remote |
| 7-8 | `00 00` | |
| 9-12 | `45 00 00 01` | Block tag + unknown |
| 13-16 | `76 01 00 09` | Block tag + unknown, the last byte was `09` then `0A` |
| 17-18 | `4A B5` | First 16 bits of the remote id |
| 19 | checksum | XOR of bytes 1 to 18 |
| 20 | `77` | End of frame |

A remote and its heater are paired: each names the other. rf32 sends as a duplicate of a real remote. `Sauter::learn()` records the heater address of the next remote frame heard (saved in the settings under `sauter_<remote>`), or `addRemote(remote, heater)` sets it by hand; `encode()` refuses a remote that is not learned. `Sauter::message(remoteId, mode, temperature)` then sends as that remote, and the heater acknowledgement arrives in the hub callback with `unit` 1 and the mode applied (remote frames have `unit` 0, with the setpoint and the room temperature). Acknowledgements are reported only for learned remotes: they hold only 16 bits of the remote id. The library keeps no heater state.

Sending works like the remote: `Hub::send()` sends one frame and waits up to 700 ms (the remote repeats every 0.7 to 1 s) for the heater to acknowledge the new mode, then sends again, 3 frames at most. It returns `kTimeout` when the heater never confirms. Any protocol whose devices answer can do the same with `PacketProtocol::ackTimeoutMs()` and `acknowledges()`.

### Open questions
- **Bytes 14-15.** The value rises during a boost (20.5 > 24.5 °C), so it is probably the room temperature measured by the remote. If the heater regulates on this value, it must stay true: call `message.setTemperature()` with a real sensor value before sending, or keep the original remote active. Without a value, the library sends 21.5 °C.
- **Boost duration.** The 15 min and 30 min boost frames look the same. The duration is probably set on the heater.
- **Keep-alive.** The original remote may resend its state periodically. If the heater falls back to its own program after a while, resend the state from the application (for example every 10 minutes).
- **Remote id.** The heater may only accept its paired remote. The example prints the id of every remote it hears.
