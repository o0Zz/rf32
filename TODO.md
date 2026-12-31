# TODO

## Capture RFXCOM protocols with the ESP32 dump mode

The RFXtrx433XL still runs the original RFXCOM firmware. It can transmit protocols whose on-air
format is not public. Capture them with the ESP32 before the RFXCOM PIC is ever flashed with rf32
(flashing erases the RFXCOM firmware for good).

### Setup

1. Put the ESP32 (433 MHz CC1101 fitted) near the RFXCOM, both on USB.
2. Open the ESP32 console and type `dump on` (`dump on <gap us> <min pulses>` if the noise cuts bursts).
3. Before each command, type a label line starting with `#`, for example `# philips A1 on`.
   The console prints it, so each label sits above its `RAW` lines.
4. Send the command once from RFXmngr. The RFXCOM repeats the frame by itself: several `RAW` lines per press.
5. Save the console output and give it to the next session.

Each list changes one field at a time (on/off, unit, house, id): that shows which bits carry which field.

### Missing protocols (not implemented: no public on-air spec)

| Protocol | RFXtrx packet | RFXmngr | Commands to capture |
|---|---|---|---|
| Philips SBC | Lighting1 0x10, subtype 0x07 | Lighting1, Philips | A1 on, A1 off, A2 on, A3 on, B1 on, P8 on, All on, All off |
| Energenie ENER010 | Lighting1 0x10, subtype 0x08 | Lighting1, Energenie | A1 on, A1 off, A2 on, A3 on, B1 on, P4 on |
| HQ COCO-20 | Lighting1 0x10, subtype 0x0B | Lighting1, HQ | A1 on, A1 off, A2 on, A3 on, B1 on, P4 on |
| Byron MP001 | Chime 0x16, subtype 0x01 | Chime, Byron MP001 | 3 different ids, the lowest id, the highest id |
| Envivo | Chime 0x16, subtype 0x04 | Chime, Envivo | 3 different ids, the lowest id, the highest id |

### Guessed RFXtrx mappings (implemented, to confirm)

| Protocol | RFXmngr | Commands to capture | What is guessed |
|---|---|---|---|
| Impuls | Lighting1, IMPULS | A1 on, A1 off, A2 on, B1 on | House/unit to DIP switch layout (assumed the same as ELRO AB400D) |
| Livolo | Lighting5, Livolo | id 1 button 1, button 2, button 10, all off; id 2 button 1 | RFXtrx command to Livolo key code table |
| SelectPlus | Chime, SelectPlus | id 1, id 2, id 0x1234 | How the 13-bit address is packed in id1/id2 |
| Energenie5 | Lighting1, Energenie5 | A1 on, A1 off, A2 on, B1 on | Jumper/button layout |

## Later

- ESP32 web UI: test on the board (status, WiFi, MQTT, RFXCOM, protocols with test forms and Somfy
  remotes, console, system, LED). Next: password on the page.
- Home Assistant: test with a broker and Home Assistant; Somfy covers (virtual remotes); doorbells and
  PT2262 sensors as events / binary sensors; approve new sensors on the web page before announcing them
  (neighbours' stations); ESPHome integration.
- Medium-effort protocols: Dooya / Blinds T, Blyss, LightwaveRF, OWL, UPM, KeeLoq, Meiantech, WH1080.
- La Crosse IT+ (868 MHz FSK, fixed-length packets): needs a second 868 MHz packet protocol.
- Hardware tests: the Lighting1 plugs, Hideki, TX141, F007TH, Livolo, SelectPlus and the dump mode are not tested on air yet.
