# Tests

The protocols, the frame codecs and the hub run on a PC (no hardware):
```
cmake -S test -B build-test && cmake --build build-test && ctest --test-dir build-test -C Debug --output-on-failure
```
They cover:
- Sauter: the 10 captured frames decode and re-encode byte for byte, bad checksum, clamping; learning a remote from a real frame, the duplicate frame equal to the remote's, heater acknowledgements (off, comfort, boost) of a learned remote, unknown remotes neither sent nor reported, learning timeout, remotes added and forgotten.
- Every 433 MHz protocol: encode then decode with ±110 µs pulse distortion and noise around the frame; Somfy up / down / my / prog / toggle / raw codes, frame codec, address byte order, corruption; DIO with the standard HomeEasy timings; Digoo single row not reported; PT2262 pulse lengths from 250 to 500 us; validation errors.
- Oregon pressure (BTHR918, BTHR968, BTHGN129), UV (UVN800, UVR128) with the values of the rtl_433 test captures, OWL CM160 and CM180 frames built from the rtl_433 field positions (power, total, sequence, CM180 sync nibble).
- Real transmissions: an ARC remote captured by RFXCOM, Oregon THGR122NX and WGR800 messages from their public documentation, the HomeEasy EU command words of RFLink's examples, a Byron SX capture.
- Nexus (humidity and CRC variants, old Digoo driver timings), La Crosse, Fine Offset, HomeEasy EU, X10, Byron SX: loopback, parity / CRC / complement errors rejected, single frames of protocols without checksum not reported, CRC-8 check value.
- Hideki, La Crosse TX141 (TH, Bv2, W), F007TH: captures from the rtl_433_tests repository decode to rtl_433's values; Hideki encodes the Cresta document example bit for bit. Livolo and the short pulse PT2262 plugs (Impuls) are tested with ±40 µs distortion, TX141 with ±60 µs.
- WT450: loopback with the values of the rtl_433 test captures, the example frames of the protocol description (reported once two copies agree, sequence ignored), parity and preamble errors.
- Maverick ET-73x: loopback with ±90 µs distortion, raw preamble 0x55666A on air, session id the same whatever the probes, single message not reported.
- Energenie ENER002: loopback, pyenergenie command bits, 350 us remotes and unknown command bits left to Pt2262, hub order with the other PT2262 plugs, RFXtrx ENER010 both ways.
- LightwaveRF: loopback of on, off, all off, level, dim, mood; 72 pulses and about 61 ms per message as in the protocol notes; parameters of other controllers (on with level, off 100), set all levels and mood definitions not reported, single copy not reported; RFXtrx Lighting5 both ways.
- Dooya: loopback, DC1602 captures (open burst 0x11 then 0x1E, close on channel 9, stop on all channels), the ESPHome example, bad check, single copy, RFXtrx BlindsT6 both ways (openHAB example).
- Kambrook: loopback, the raw RFLink32 capture (A1 on), houses B / D and button 10 of the BeyondLogic table, bad preamble / trailer / button / house, RFXtrx Lighting2 subtype 3 both ways.
- Blyss: loopback, the frames of a real remote captured by SkyWodd, his sniffer example, the RFLink Plugin_006 raw capture (decoded from the gaps), bad footprint / rolling code / channel / status, rolling code list and token when sending, RFXtrx Lighting6 both ways (node-rfxcom example).
- Oregon v1: loopback with ±300 µs distortion, frames with the stretched pulses and short gaps of real sensors, first bit 0 inside the sync gap, negative temperature, checksum and BCD errors.
- X10 security: the events of the rtl_433 test captures (door open / closed, delay, battery low), motion, key fob, parity / id / complement errors, no cross-talk with X10 lighting.
- PT2262 plugs: rc-switch symbols, Etekcity captures, which protocol reports each code in the hub order. SelectPlus: the RFLink capture.
- Cross-talk: each protocol's transmission fed into every other decoder decodes nothing.
- Hub: registration rules, repeat filter and its time window, validation before transmit, Somfy rolling code from the protocol (`SomfyRts::message()` and raw messages), Sauter target and room temperature, Sauter send waiting for the heater acknowledgement (sent once when acknowledged, again while the heater shows the old mode, timeout when it does not answer), listener removal, unsupported protocols, transmit queue (including 200 messages queued from a second thread).
- JSON: `fromJson()` commands, errors, `toJson()` -> `fromJson()` round trips, numbers without `%f`.
- Home Assistant bridge: climate discovery (name escaped, setpoint range), states from the remote and the heater acknowledgement, mode / preset / setpoint commands sent as the remote and confirmed, setpoint kept while off, unknown remotes and invalid commands ignored; switch discovery, state from the remote, command; binary sensor for a receive-only protocol; group commands ignored; sensors added value by value; protocols not enabled ignored; learned remote announced and forgotten; everything announced again on reconnection.
- RFXtrx bridge: every packet type both ways, a host session (reset, status, start receiver, command and ACK, received frame reported, set mode, NAK, wrong command, frequency select), packets split across reads, receiving modes saved and loaded, RFY list / erase remotes, long press acknowledged before the transmission.
- CC1101 driver on a fake chip: packet finishing during a poll, pending packet kept across a send, PA table restored after sleep.
- RFM69 driver on a fake SX1231: bandwidth, power and frequency calculations, Sauter registers, packet sent with its length byte, boost only during TX, packet and RSSI read, OOK pulse radio on one shared data pin.
- Capabilities: for every protocol that commands a device, each command it lists is accepted at both ends of its address and unit ranges, and an address past the range is rejected; sensors list no command.
- Edge capture: glitch filter, timer wrap-around, overflow. GPIO radio: TX timing, own frame decoded, split pulses merged.
- Settings: set / get / overwrite / remove / clear / reload, 2000 updates through compaction, power cut after every byte.

The library also compiles without warnings for an Arduino Uno (avr-gcc, `-Wall -Wextra`) and in the ESP-IDF example.
