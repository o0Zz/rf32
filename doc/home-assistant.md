# Home Assistant

## Home Assistant (MQTT discovery)

`rf32/bridge/home_assistant.h` puts the devices the gateway hears in Home Assistant, with the MQTT integration (a broker such as the Mosquitto add-on). Only the protocols enabled on the Protocols tab are registered, so only their devices appear. A device appears the first time one of its messages is received; the entity comes from the message:

| Received | Entity | State | From Home Assistant |
|----------|--------|-------|---------------------|
| Heater command (`set_heater`) of a remote the gateway can send as (a learned Sauter remote) | `climate`: modes off / heat, presets comfort / eco / boost, setpoint, room temperature | the remote's frames (mode, setpoint, room temperature) and the heater acknowledgements (mode applied) | mode, preset and setpoint sent as the remote; the heater acknowledgement confirms them |
| On / Off from a remote, for a protocol that sends On and Off (DIO, ARC, HomeEasy, plugs...) | `switch` | the real remote's presses | On / Off sent, state assumed |
| On / off from a receive-only protocol (X10 door and motion sensors) | `binary_sensor` | each message | |
| Sensor reading | one `sensor` per value: temperature, second temperature, humidity, pressure, UV index, rain, wind speed / gust / direction, power, energy (total increasing), battery (`binary_sensor`), signal (diagnostic, disabled by default) | each reading | |

Learned Sauter remotes are announced on each connection, with the name of the web page, even before a frame is heard; removing one removes it from Home Assistant. The gateway itself is a device ("rf32 Gateway <topic>", connectivity sensor on `<topic>/status`) the others are attached to.

Topics, with `<topic>` the MQTT topic of the web page and `<device>` = `<protocol>_<address hex>[_<unit>]`:
- `homeassistant/<component>/<topic>_<device>[_<value>]/config`: discovery, retained (prefix on the web page);
- `<topic>/<device>/state`: state, retained: `{"mode":"heat","preset":"comfort","setpoint":21.5,"temperature":22.3}`, `ON` / `OFF`, or the sensor values as JSON;
- `<topic>/<device>/mode/set`, `preset/set`, `temperature/set` (climate), `power/set` (switch): commands;
- `<topic>/status`: availability.

The bridge is generic (no protocol name in it, `Hub::canSend()` and `Protocol::setpointRange()`), has no heap (48 devices), and runs on host tests (`test/test_home_assistant.cpp`).

## RFXtrx bridge (Home Assistant RFXCOM integration)

`bridge::Rfxtrx` makes rf32 look like an RFXCOM RFXtrx433 transceiver. Give it the port of the host, any `SerialPort` (`platform/serial_port.h`): `esp32::Uart`, `esp32::UsbSerial`, `pic24::Uart`, or your own (the ESP32 example has a TCP server):
```cpp
static esp32::UsbSerial usb;
static bridge::Rfxtrx rfxtrx(hub, usb);

rfxtrx.init();  // starts the port, registers the bridge on the hub
// loop, same thread as hub.poll():
rfxtrx.poll();  // reads the host
```
Without a `SerialPort`: `Rfxtrx(hub, write, context)` sends each packet to `write()`, the host bytes go to `rfxtrx.receive()`.
It answers reset / status / set mode / save / start receiver like the RFXCOM firmware, transmits the device commands and answers ACK or NAK, and reports what the radios receive. Two optional links:
```cpp
rfxtrx.setSettings(settings);  // "save" stores the receiving modes, loaded again at start
rfxtrx.setSomfy(somfy);        // RFY list remotes / erase this remote / erase all
```
The configuration tools of the hosts (RFXmngr, the Home Assistant options, Domoticz) then work as with an RFXCOM: protocol check boxes, save, Somfy remotes.

| rf32 | RFXtrx packet |
|---|---|
| Arc | 0x10 Lighting1 ARC |
| X10 | 0x10 Lighting1 X10: on, off, dim, bright, all off, all on |
| ChaconDio | 0x11 Lighting2 AC, unit 1..16 = rf32 unit + 1 |
| HomeEasyEu | 0x11 Lighting2 HomeEasy EU, 32-bit address, unit = channel as sent (0..63) |
| Pt2262 | 0x13 Lighting4 |
| X10Security | 0x20 Security1 X10 door / motion / remote, id2 / id3 = 16-bit id (id1 0, rf32's choice), status normal / alarm (delayed or not), motion / no motion, arm, disarm, panic, lights, tamper |
| ByronSx | 0x16 Chime Byron SX, id = address, sound = unit |
| SelectPlus | 0x16 Chime SelectPlus, id1 / id2 = 13-bit address (rf32's choice: RFXCOM does not document it), sound ignored |
| ElroAb400d, Impuls | 0x10 Lighting1 AB400D / IMPULS, house and unit from the DIP switches as in the RFXCOM user guide |
| EnergenieEner002 | 0x10 Lighting1 ENER010 for the houses A..P = addresses 0x6C6C0..0x6C6CF (rf32's choice, 0x6C6C6 = G is the pyenergenie default), sockets 1..4, group on / off; other remote addresses as 0x13 Lighting4 (208 us) |
| ChaconEmw200, RisingSun, Energenie5 | 0x10 Lighting1 EMW200 / RisingSun / Energenie5. Sent from the host: COCO GDR2 as RisingSun, Waveman as ARC |
| LightwaveRf | 0x14 Lighting5 LightwaveRF, id = address, unit 1..16: on, off, group off, set level 0..31, moods 1..5 (dim up / down: no RFXtrx command) |
| Dooya | 0x19 Blinds1 BlindsT6, id1..id3 and the high nibble of byte 7 = 28-bit id, low nibble = unit (0 = all), open / close / stop / confirm / light. Intermediate position not supported (on-air code unknown). Field layout from Domoticz and node-rfxcom, mapping to the radio frame is rf32's reading |
| Kambrook | 0x11 Lighting2 Kambrook, id1 = house 0..3 (A..D), id2..id4 = address, unit 1..5, on / off |
| Blyss | 0x15 Lighting6 Blyss, id1 / id2 = address, group code A..P = global channel, unit 0..5, on / off / group on / group off. Command sequence = index of the rolling code, seqnbr2 = token (rf32's reading: RFXCOM does not document them) |
| Livolo | 0x14 Lighting5 Livolo 1-10: all off, toggle 1..10, scenes 1..4 (key codes assumed: RFXCOM does not document them) |
| Nexus | receiving mode Rubicson; 0x52 subtype Rubicson, 0x50 subtype RUBiCSON for the CRC variant, as an RFXCOM reports a Digoo R8H |
| SomfyRts | 0x1A RFY, id = address >> 4, unit = address & 0xF. Every RFY command: buttons and combinations, sun on / off, long presses (program > 2 s / > 7 s...) |
| Oregon, OregonV1, Nexus, Rs8706w, LaCrosseTx, LaCrosseTx141, FineOffsetWh2, Hideki, AmbientF007th, Wt450 | 0x50 temperature, 0x51 humidity, 0x52 temperature + humidity, 0x4F temperature + rain, 0x55 rain, 0x56 wind, 0x54 temperature + humidity + pressure, 0x57 UV |
| MaverickEt73x (any message with two temperatures) | 0x4E BBQ subtype Maverick ET-732, id = session id, whole degrees |
| Oregon OWL CM119 / CM160 / CM180 | 0x5A energy (ELEC2, ELEC3), frames with the total only |

WT450 uses the 0x52 subtype of its RFXCOM label (WT260 / WT450), which Rs8706w also uses: two such sensors only clash if their ids match.

The HomeEasy EU unit and the Byron SX id / sound split are rf32's choice: a device paired through a real RFXCOM may need a different number.

Sauter and Seamaid have no RFXtrx equivalent and are not reported. The packet layouts come from the public behaviour of the hosts (pyRFXtrx, the library of the Home Assistant integration); no RFXCOM code or header is used.
