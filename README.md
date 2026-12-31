# rf32

rf32 ("RF for ESP32") is a multi-protocol sub-GHz radio gateway library, in the spirit of an RFXCOM box: one or more TI CC1101 radios on an ESP32, a set of protocols registered on them, and a single `Message` type for everything received or sent. It targets ESP-IDF and Arduino, with ESPHome and MQTT / Home Assistant as the end goal.

## Protocols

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
| `Oregon` | 433.92 MHz OOK | Oregon Scientific sensors, versions 2.1 and 3.0: temperature, humidity, rain, wind | yes | no | Decodes published messages of real sensors, not tested on hardware yet |
| `LaCrosseTx` | 433.92 MHz OOK | La Crosse TX2 / TX3 / TX4 / TX17 temperature and humidity sensors | yes | (tests) | Written from rtl_433 `lacrosse.c`, not tested on hardware yet |
| `FineOffsetWh2` | 433.92 MHz OOK | Fine Offset WH2 temperature / humidity and clones (Alecto, TFA 30.3157, Telldus) | yes | (tests) | Written from rtl_433 `fineoffset.c`, not tested on hardware yet |
| `HomeEasyEu` | 433.92 MHz OOK | HomeEasy EU remotes, switches, door and motion sensors (HE300EU, HE301, HE8xx) | yes | yes | Written from RFLink Plugin_015, decodes its examples, not tested on hardware yet |
| `X10` | 433.92 MHz OOK | X10 RF lighting remotes and modules | yes | yes | Written from rtl_433 `x10_rf.c`, not tested on hardware yet |
| `ByronSx` | 433.92 MHz OOK | Byron SX doorbells | yes | yes | Written from RFLink Plugin_072, decodes its capture, not tested on hardware yet |
| `ElroAb400d` | 433.92 MHz OOK | ELRO AB400D plugs with DIP switches: Flamingo, Sartano, Brennenstuhl, SilverCrest, Phenix | yes | yes | Written from rc-switch and pilight, RFXCOM switch tables, not tested on hardware yet |
| `Impuls` | 433.92 MHz OOK | IMPULS plugs with DIP switches (Action) | yes | yes | Written from pilight `impuls.c`, not tested on hardware yet |
| `ChaconEmw200` | 433.92 MHz OOK | Chacon EMW200 plugs (channel A..C, buttons 1..4) | yes | yes | Written from rfcontroljs, not tested on hardware yet |
| `RisingSun` | 433.92 MHz OOK | Rising Sun RSL366, Conrad, PROmax, COCO GDR2 / Chacon 54660, Maplin plugs (rc-switch "type B") | yes | yes | Written from rc-switch and rfcontroljs, not tested on hardware yet |
| `Energenie5` | 433.92 MHz OOK | Energenie 5-gang and Etekcity ZAP plugs | yes | yes | Layout from Etekcity codes captured by users, decodes them, not tested on hardware yet |
| `Livolo` | 433.92 MHz OOK | Livolo wall switches and remotes | yes | yes | Written from the Livolo Arduino libraries, not tested on hardware yet |
| `SelectPlus` | 433.92 MHz OOK | SelectPlus doorbells (Action 200689101 / 200689103), Quhwa, 1 by One | yes | yes | Written from RFLink Plugin_070 and rtl_433 `quhwa.c`, decodes the RFLink capture, not tested on hardware yet |
| `Hideki` | 433.92 MHz OOK | Hideki sensors: Cresta, TFA, Hama, Bresser, Auriol thermo-hygrometers, rain gauges, anemometers | yes | (tests) | Written from rtl_433 `hideki.c`, decodes rtl_433 test captures, not tested on hardware yet |
| `LaCrosseTx141` | 433.92 MHz OOK | La Crosse TX141TH-Bv2, TX141-Bv2 / Bv3, TX141W, TX145wsdth, TFA 30.3221, ThermoPro | yes | (tests) | Written from rtl_433 `lacrosse_tx141x.c`, decodes rtl_433 test captures, not tested on hardware yet |
| `AmbientF007th` | 433.92 MHz OOK | Ambient Weather F007TH / F012TH, TFA 30.3208.02, SwitchDoc F016TH | yes | (tests) | Written from rtl_433 `ambient_weather.c`, decodes rtl_433 test captures, not tested on hardware yet |

The ozHardware drivers ran with plain 433 MHz modules on an Arduino. In rf32 they run on a CC1101 in OOK mode: the timings are the same, the receive ranges are wider, but none of the 433 MHz protocols has been tried on the CC1101 yet.

## Architecture

```
            Listener / callback  <--- Message --->  Hub::send(Message)
                                     |
                                    Hub              registers protocols on radios,
                                     |               filters repeats, dispatches
          +--------------------------+---------------------------+
          |                                                      |
   PulseProtocol (OOK)                                    PacketProtocol (FSK)
   SomfyRts ChaconDio Seamaid Nexus Rs8706w               Sauter
   Pt2262 Arc ElroAb400d Impuls ChaconEmw200
   RisingSun Energenie5 HomeEasyEu X10 Livolo
   ByronSx SelectPlus Oregon LaCrosseTx
   LaCrosseTx141 FineOffsetWh2 Hideki AmbientF007th
   decode(Pulse) / encode(PulseSink)                      decode(bytes) / encode(bytes)
          |                                                      |
   PulseRadio                                             PacketRadio
   Cc1101PulseRadio (CC1101 async OOK)                    Cc1101PacketRadio
   Rfm69PulseRadio (RFM69 continuous OOK)                 Rfm69PacketRadio
   GpioPulseRadio  (FS1000A / RXB6 modules)                      |
   Th71221PulseRadio (TH71221, RFXtrx433XL)                      |
          |                                                      |
   PulseIo (TX pin, RX edge interrupt)                    radio::Cc1101, radio::Rfm69 (chip drivers)
          |                                                      |
          |                                               SpiTransport
          +--------------------------+---------------------------+
                                     |
                                 platform/
   esp32/     esp32::PulseIo    esp32::SpiTransport    esp32::Pin    esp32::PartitionFlash  esp32::Uart, esp32::UsbSerial
   arduino/   arduino::PulseIo  arduino::SpiTransport  arduino::Pin  arduino::EepromFlash
   pic24/     pic24::PulseIo    pic24::Uart            pic24::Pin    pic24::ProgramFlash (RFXtrx433XL)
```

- **Protocols** only convert between on-air data and `Message`. No hardware, no timing: they run in the host tests.
- **Platform** (`platform/`): everything that depends on the target. The files at its root say what the library needs: `spi.h` (`SpiTransport`), `pulse_io.h` (`PulseIo`, TX pin + RX edges), `flash.h` (`FlashRegion`), `system.h` (time, logs, critical section), `gpio.h` (`OutputPin`, `InputPin`: SPI chip selects, bit-banged lines), `serial_port.h` (`SerialPort`: UART, USB, TCP link to a host). Each sub-folder implements them: `esp32/` (ESP-IDF), `arduino/` and `pic24/` (PIC24FJ GA2, MPLAB XC-DSC). A new target is a new sub-folder. Nothing else in the library touches the hardware.
- **Radios** hide the hardware. A new chip, or a plain 433 MHz receiver, is a new `PulseRadio` / `PacketRadio`.
- **Life cycle**: every module that holds hardware has `init()` (returns a `Result`) and `uninit()`. `uninit()` puts the chip in its low-power state and releases the pins, interrupts and drivers; `init()` again restarts it. `Hub::init()` / `Hub::uninit()` do it for every registered radio.
- **Hub** owns no memory and starts no task: call `poll()` from the application loop, `send()` to transmit from that loop. `send()` blocks for the transmission (up to ~1 s for Somfy RTS). From another task (an MQTT callback), call `queue()`: the next `poll()` sends the message.
- **Bridge** (`bridge/`): host protocols on top of the hub. `bridge::Rfxtrx` speaks the RFXtrx protocol of the RFXCOM transceivers, so Home Assistant, Domoticz... drive rf32 through their RFXCOM integration (see [RFXtrx bridge](#rfxtrx-bridge-home-assistant-rfxcom-integration)).
- **Sending**: each protocol builds its own messages, e.g. `hub.send(SomfyRts::message(address, SomfyButton::Up))`. A `Message` filled by hand or by `fromJson()` (MQTT) does the same.

### Source layout

Each `.cpp` sits next to its header. Includes keep the `rf32/` prefix (`"rf32/platform/spi.h"`), so they never clash with system headers such as Arduino's `SPI.h`.
```
src/RF32.h              Arduino entry point: includes everything
src/rf32/hub.*          registers protocols on radios, send / poll / queue
src/rf32/core/          Message, JSON, Settings, Pulse, Result
src/rf32/protocols/     one file pair per protocol
src/rf32/radio/         CC1101, RFM69 and TH71221 drivers, pulse and packet radios
src/rf32/bridge/        host protocols: RFXtrx (RFXCOM)
src/rf32/platform/      hardware interfaces, implemented in esp32/, arduino/ and pic24/
```

### Message

```cpp
struct Message {
    ProtocolId protocol;   // SomfyRts, ChaconDio, ...
    uint32_t address;      // remote, sender or sensor id
    uint8_t unit;          // unit, channel or button
    Command command;       // None (sensor), On, Off, Up, Down, Stop, Prog, Toggle, Raw, SetHeater
    uint8_t rawCommand;    // code as sent on air
    bool group;            // Chacon DIO group command
    uint16_t rollingCode;  // Somfy RTS
    HeaterMode heaterMode; // Sauter
    uint32_t fields;       // which values are set: field::kTemperature, kHumidity, kGroup, kRollingCode, ...
    float temperature, humidity, rainMm, setpoint;
    float windSpeed, windGust;  // m/s
    uint16_t windDirection;     // degrees
    uint16_t pulseUs;      // PT2262 short pulse length
    bool batteryLow;
    int16_t rssiDbm;
    uint8_t repeat;        // TX: number of frames, 0 = protocol default
};
```

`toJson(message, buffer, size)` gives one line ready for MQTT:
```json
{"protocol":"somfy_rts","address":"0x1A2B3C","unit":0,"command":"up","raw":2,"rolling_code":42}
{"protocol":"nexus","address":"0x5A","unit":1,"temperature":21.5,"humidity":48,"battery_low":false}
{"protocol":"pt2262","address":"0xABCDE","unit":0,"command":"raw","raw":2,"pulse_us":350}
{"protocol":"arc","address":"0x2","unit":3,"command":"on","raw":1}
```

`fromJson(text, message)` reads the same keys back, so a command received on MQTT goes straight to `hub.queue()` (MQTT callbacks run in their own task):
```json
{"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}
{"protocol":"chacon_dio","address":"0xC33C12","unit":3,"command":"on"}
{"protocol":"sauter","address":"0x4AB507","mode":"comfort","setpoint":21}
```

Remotes and sensors send each frame several times: the hub reports identical messages once within 600 ms (`setRepeatFilter()`).

## Hardware

The carrier board in `hardware/carrier/` holds an ESP32-C6 SuperMini, a CC1101 868 MHz module and a CC1101 433 MHz module on a shared SPI bus:

| Signal | ESP32-C6 | 868 MHz module | 433 MHz module (2x5 header pin) |
|--------|----------|----------------|----------------|
| SCK    | GPIO19   | SCK            | SCK (4)        |
| MOSI   | GPIO18   | MOSI           | SI (3)         |
| MISO   | GPIO20   | MISO           | SO (5)         |
| CSn 868 | GPIO1   | CSN            |                |
| CSn 433 | GPIO0   |                | CSN (7)        |
| GDO0 433 (TX data) | GPIO6 | | GDO0 (8)      |
| GDO2 433 (RX data) | GPIO7 | | GDO2 (6)      |
| 3V3 / GND | 3V3 / GND | VCC / GND  | VCC (1, 2) / GND (9, 10) |

The 433 MHz module is the blue "TI-CC1101" board with a 2x5 header. The first carrier (silkscreen "esp32 cc1101 v1") has a wrong 2x4 footprint for it: see `hardware/carrier/README.md`.

- Use a CC1101 module matched for its band: a 433 MHz module works badly at 868 MHz and the opposite.
- Both chips share MISO: drive both CSn high before initialising the first one (`cs.init(true)` on each CSn pin), the example does it.
- The 433 MHz radio listens on 433.67 MHz with an 812 kHz bandwidth, which covers 433.42 MHz (Somfy) and 433.92 MHz. Each transmission retunes to the protocol frequency.

### RFM69 modules

HopeRF RFM69 (Semtech SX1231) modules work in place of a CC1101, same SPI bus:
- `Rfm69PacketRadio`: FSK packets, registers computed from the protocol (`format()`, `frequencyHz()`), like the CC1101. Radio CRC and whitening are not supported (the SX1231 CRC is not the CC1101 one): such formats return `kNotSupported`.
- `Rfm69PulseRadio`: OOK in continuous mode. DIO2 is the data pin in both directions: wire it to one MCU pin and give `PulseIo` that pin as TX and RX (`esp32::PulseIo io(5, 5)`). It is an input while listening, an output while transmitting. Listens on 433.67 MHz with 250 kHz single side bandwidth (the widest of the chip), so 433.42 and 433.92 MHz are both in.
- `Rfm69(spi, &resetPin, highPower, dBm)`: RESET pin optional. `highPower` for the RFM69HW / HCW (up to +20 dBm, the boost is on during TX only), +13 dBm max for the RFM69W / CW.
- Use a module matched for its band (433 or 868 MHz), like the CC1101.
- Not tested on hardware yet.

## Example ESP32 (ESP-IDF)

```cpp
#include "rf32/core/settings.h"
#include "rf32/hub.h"
#include "rf32/platform/esp32/partition_flash.h"
#include "rf32/platform/esp32/pins.h"
#include "rf32/platform/esp32/pulse_io.h"
#include "rf32/platform/esp32/spi.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/radio/cc1101_radios.h"

using namespace rf32;

static esp32::Pin cs868(1), cs433(0);  // CSn pins
static esp32::SpiTransport spi868(SPI2_HOST, /*sck=*/19, /*mosi=*/18, /*miso=*/20, cs868);
static esp32::SpiTransport spi433(SPI2_HOST, 19, 18, 20, cs433);
static radio::Cc1101 cc868(spi868), cc433(spi433);
static radio::Cc1101PacketRadio radio868(cc868);
static esp32::PulseIo pins433(/*gdo0=*/6, /*gdo2=*/7);
static radio::Cc1101PulseRadio radio433(cc433, pins433);

static esp32::PartitionFlash settingsFlash("rf32");  // partition in partitions.csv
static FlashSettings settings(settingsFlash);

static protocols::Sauter sauter(&settings);   // learned remotes kept in the settings
static protocols::SomfyRts somfy(&settings);  // rolling codes kept in the settings
static protocols::ChaconDio dio;
static Hub hub;

static void onMessage(const Message &message, void *) {
    char json[256];
    toJson(message, json, sizeof(json));
    printf("%s\n", json);  // or publish to MQTT
}

extern "C" void app_main() {
    settingsFlash.init();
    settings.load();
    cs868.init(true);  // Both CSn high before the first radio starts (shared MISO)
    cs433.init(true);

    hub.add(sauter, radio868);
    hub.add(somfy, radio433);
    hub.add(dio, radio433);
    hub.setCallback(onMessage);
    hub.init();

    // One-button gate: open / stop / close
    hub.send(protocols::SomfyRts::message(0x1A2B3C, protocols::SomfyButton::Toggle));
    // Plug 0 on
    hub.send(protocols::ChaconDio::message(0xC33C12, 0, true));

    while (true) {
        hub.poll();  // every 10-20 ms
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
```

A full project is in `projects/esp32`: every protocol, a web page, MQTT, JSON output, and commands typed on the USB console.
```
cd projects/esp32
idf.py set-target esp32c6
idf.py menuconfig   # "rf32 example": pins, RFXtrx link
idf.py build flash monitor
```
The first flash after an update of `partitions.csv` must be a full `idf.py flash`: the partition table moves the `rf32` settings, they start empty.

Web page "rf32 Gateway" (port 80), one tab each:
- **Status**: cards for the gateway (version, uptime, last restart cause), network, MQTT, radios (state, messages received, raw dump) and system (chip, flash, firmware slot, memory). Refreshed every 5 s.
- **WiFi**, **MQTT**, **RFXCOM** (TCP port of the RFXCOM emulation): settings, saved in the `rf32` partition, applied by a restart.
- **Protocols**: the protocols to support. Only the enabled ones are registered in the hub (received, sent, reported to MQTT and the RFXCOM link), like the receiver modes of an RFXCOM; a radio starts only when one of its protocols is enabled. Protocols that command a device (remotes, plugs, Somfy, Sauter heaters, doorbells; not the sensors) have a **Test** form: address, unit, heater mode and setpoint, raw code, and one button per command, all built from the protocol's `capabilities()`. The **Somfy RTS remotes** card lists the virtual remotes (name, address, next rolling code) with up / my / down / prog buttons, and adds or removes remotes. The **Sauter remotes** card learns a remote (press Learn, then a button on the remote), lists the learned remotes with their heater and the mode the heater last confirmed, sends a mode and setpoint as that remote, names and removes remotes.
- **Console**: the last 32 KB of logs, a command line (same commands as the USB console) and raw dump buttons.
- **System**: firmware update with progress (`build/rf32-esp32.bin`, two app slots in `partitions.csv`), restart, reset of the web settings (Somfy rolling codes are kept).

With no WiFi network configured, or none joined 30 s after boot, the gateway opens the open access point `rf32-setup`: join it and open http://192.168.4.1. The page has no password: keep the gateway on a trusted network. The whole page is `main/web_page.h`, its endpoints are listed in `main/web.h`, and a new setting is one line of `kWebFields` in `main/web.cpp` (its group is its tab).

Status LED (WS2812, GPIO8 on the SuperMini): red = a radio failed to start, blinking blue = setup access point, blue = joining WiFi or MQTT, green = running, a short dark blink for each message received.

MQTT (broker set on the web page): every received message as JSON on `<topic>/rx`, commands on `<topic>/tx` (a JSON message or a console line), `online`/`offline` on `<topic>/status`, and Home Assistant discovery (next section, on by default, MQTT tab of the web page).

Console commands: `somfy 1A2B3C up|down|stop|prog|toggle`, `dio C33C12 0 on|off`, `seamaid on|off|21`, `arc C 3 on|off`, `pt2262 ABCDE2`, `sauter 4AB507 comfort 21`, `sauter learn [seconds]`, `sauter remove 4AB507`, `sauter name 4AB507 living room`, `status` (version, uptime, WiFi, IP, MQTT, radios, memory: the Status tab), `settings`, `set <key> [value]` (any setting, e.g. `set wifi_ssid My network` and `set wifi_password ...` to join WiFi from the USB console), `restart`, `dump on|off`, or a JSON message such as `{"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}`. The example uses a custom partition table (`partitions.csv`) with an 8 KB `rf32` partition for the settings.

`tools/rf32_console.py` drives the console from a PC over USB (pyserial; the board is found by its Espressif USB id, `--port` otherwise):
```sh
python tools/rf32_console.py monitor                     # live log, type commands
python tools/rf32_console.py run -s 60 "sauter learn 60" # send commands, print the log live (--grep, --reset)
python tools/rf32_console.py wifi                        # asks the network and password, joins, prints the web page link
python tools/rf32_console.py ip                          # restarts the board, prints the web page link
python tools/rf32_console.py status                      # version, uptime, WiFi, IP, MQTT, radios, memory
python tools/rf32_console.py set <key> [value]           # any setting; settings lists them
```

`dump on [gap us] [min pulses]` prints every burst the 433 MHz radio hears, as raw durations, to work out the format of an unknown remote. Decoding keeps running. One line per burst: `RAW 50 pulses, gap 10850 us: +350 -1050 +1050 -350 ...`, where `+` is carrier on, `-` carrier off, in microseconds. A burst ends at a silence of at least `gap` (default 5000 us), and bursts shorter than `min pulses` (default 16) are dropped as noise. It also prints every packet the 868 MHz radio receives, decoded or not, in hex: `PKT sauter 25 bytes, rssi -62 dBm, lqi 12: 00 20 5A ...`. The hub API behind it is `Hub::setPulseCallback` and `Hub::setPacketCallback`.

`rssi [seconds]` prints the 868 MHz signal strength once a second (min / max in dBm) and the CC1101 state (0x0D = RX): press a remote next to the board and the max should rise well above the noise floor (about -80 dBm). Receiving keeps running, the console waits until the end.

`sweep [range kHz] [step kHz] [seconds per step] [center kHz]` (default 150, 25, 3, 0) shifts the 868 MHz receive frequency step by step from center - range to center + range around the protocol frequency while you press a remote, and prints the strongest signal and the packets heard at each step, with the carrier offset the CC1101 measured (FREQEST). It finds a crystal offset between the module and the remote. Both commands also count the sync words the radio detected (rising edges on its GDO0, GPIO2 on the carrier), even when the packet is then dropped.

"RFXtrx link" in menuconfig makes the gateway speak the RFXtrx protocol, so Home Assistant adds it with the RFXCOM RFXtrx integration:
- **WiFi, TCP server** (default; port on the web page, 10001 by default, 0 = off): add it as a network device, with the gateway IP and the port. The console keeps working for Sauter and Seamaid, which have no RFXtrx equivalent.
- **USB port**: the USB-C port of the SuperMini becomes the RFXCOM serial port (`/dev/ttyACM0`). The console and the logs move to UART0 (GPIO16 / GPIO17): build with `idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.usb.defaults" build`.
- **UART pins**: UART1 at 38400 8N1 on two GPIOs (22 / 23 by default), for a USB-UART adapter.

`projects/RFXCOMProXL1` is a firmware for the RFXCOM RFXtrx433XL board (PIC24FJ128GA202 + TH71221 radio), built with MPLAB XC-DSC: `python build.py`. It speaks the RFXtrx protocol on its USB port, like the original firmware. See its README before flashing: it erases the RFXCOM firmware for good.

## Example Arduino (ESP32 core)

```cpp
#include <RF32.h>
using namespace rf32;

arduino::Pin cs433(0);
arduino::SpiTransport spi433(SPI, /*sck=*/19, /*mosi=*/18, /*miso=*/20, cs433);
radio::Cc1101 cc433(spi433);
arduino::PulseIo pins433(/*tx=*/6, /*rx=*/7);
radio::Cc1101PulseRadio radio433(cc433, pins433);
protocols::ChaconDio dio;
protocols::Nexus nexus;
Hub hub;

void onMessage(const Message &message, void *) {
    char json[256];
    toJson(message, json, sizeof(json));
    Serial.println(json);
}

void setup() {
    Serial.begin(115200);
    hub.add(dio, radio433);
    hub.add(nexus, radio433);
    hub.setCallback(onMessage);
    hub.init();
}

void loop() {
    hub.poll();
}
```

## Home Assistant (MQTT discovery)

`rf32/bridge/home_assistant.h` puts the devices the gateway hears in Home Assistant, with the MQTT integration (a broker such as the Mosquitto add-on). Only the protocols enabled on the Protocols tab are registered, so only their devices appear. A device appears the first time one of its messages is received; the entity comes from the message:

| Received | Entity | State | From Home Assistant |
|----------|--------|-------|---------------------|
| Heater command (`set_heater`) of a remote the gateway can send as (a learned Sauter remote) | `climate`: modes off / heat, presets comfort / eco / boost, setpoint, room temperature | the remote's frames (mode, setpoint, room temperature) and the heater acknowledgements (mode applied) | mode, preset and setpoint sent as the remote; the heater acknowledgement confirms them |
| On / Off from a remote, for a protocol that sends On and Off (DIO, ARC, HomeEasy, plugs...) | `switch` | the real remote's presses | On / Off sent, state assumed |
| Sensor reading | one `sensor` per value: temperature, humidity, rain, wind speed / gust / direction, battery (`binary_sensor`), signal (diagnostic, disabled by default) | each reading | |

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
| ByronSx | 0x16 Chime Byron SX, id = address, sound = unit |
| SelectPlus | 0x16 Chime SelectPlus, id1 / id2 = 13-bit address (rf32's choice: RFXCOM does not document it), sound ignored |
| ElroAb400d, Impuls | 0x10 Lighting1 AB400D / IMPULS, house and unit from the DIP switches as in the RFXCOM user guide |
| ChaconEmw200, RisingSun, Energenie5 | 0x10 Lighting1 EMW200 / RisingSun / Energenie5. Sent from the host: COCO GDR2 as RisingSun, Waveman as ARC |
| Livolo | 0x14 Lighting5 Livolo 1-10: all off, toggle 1..10, scenes 1..4 (key codes assumed: RFXCOM does not document them) |
| Nexus | receiving mode Rubicson; 0x52 subtype Rubicson, 0x50 subtype RUBiCSON for the CRC variant, as an RFXCOM reports a Digoo R8H |
| SomfyRts | 0x1A RFY, id = address >> 4, unit = address & 0xF. Every RFY command: buttons and combinations, sun on / off, long presses (program > 2 s / > 7 s...) |
| Oregon, Nexus, Rs8706w, LaCrosseTx, LaCrosseTx141, FineOffsetWh2, Hideki, AmbientF007th | 0x50 temperature, 0x51 humidity, 0x52 temperature + humidity, 0x4F temperature + rain, 0x55 rain, 0x56 wind |

The HomeEasy EU unit and the Byron SX id / sound split are rf32's choice: a device paired through a real RFXCOM may need a different number.

Sauter and Seamaid have no RFXtrx equivalent and are not reported. The packet layouts come from the public behaviour of the hosts (pyRFXtrx, the library of the Home Assistant integration); no RFXCOM code or header is used.

## Somfy RTS

- A virtual remote is a 24-bit address of your choice plus a rolling code that increases on every press. The motor ignores codes it has already seen, so the code must survive reboots: the `SomfyRts` protocol keeps it in the settings under `rts_<address>` (e.g. `rts_1A2B3C`), saved before each transmission. Every message with `rollingCode = 0` gets it: `SomfyRts::message()`, JSON from MQTT. A non-zero `rollingCode` is sent as is and the counter moves past it.
- Taking over the address of an existing remote: `somfy.setNextRollingCode(address, code)` with a code above the remote's last one.
- Send a press with `hub.send(SomfyRts::message(address, button))`. `SomfyButton`: `Up`, `Down`, `My` (stop), `Prog`, `Toggle` for one-button gates and garage doors (code `0xC`, open / stop / close in turn), and the other codes. Codes and byte order follow ESPSomfy-RTS (address bytes 4-6 most significant first).
- Not sure what your gate remote sends? Press it: the JSON shows `"command"` and `"raw"`. If it is not `0xC`, send that code: `static_cast<SomfyButton>(code)`.
- Pairing: hold PROG on a remote already paired with the motor until it jogs, then send `SomfyButton::Prog` within a few seconds.
- The real remotes are decoded too (address, button, rolling code), so their presses show up in Home Assistant.
- The checksum is a 4-bit XOR: it cannot detect every corruption. The hub only reports frames that decode completely; one wrong button is possible in a noisy place.

## Settings

`Settings` is a key / value store with string values: `set(key, value)`, `get(key, buffer, size)`, `getInt32()`, `setInt32()`, `remove()`, `clear()`, `forEach()`. Keys up to 31 characters, values up to 127. The library uses it for the Somfy rolling codes; the application can store its own configuration in it (MQTT broker, device names, ...).

`FlashSettings` stores it on two flash pages, any `FlashRegion`:

| Backend | Where | Size |
|---|---|---|
| `esp32::PartitionFlash` | ESP32 data partition, ESP-IDF **and Arduino on ESP32** (the Arduino core is built on ESP-IDF; put a `partitions.csv` next to the sketch) | 2 x 4 KB |
| `arduino::EepromFlash` | EEPROM library of the core: AVR, megaAVR, ESP8266, ESP32, RP2040 (arduino-pico), STM32, Renesas | 2 x 512 bytes by default (whole Uno EEPROM) |

`platform/esp32/` is the chip, `platform/arduino/` the framework: Arduino on ESP32 can use both.

```cpp
arduino::EepromFlash eeprom;               // EEPROM bytes 0..1023
FlashSettings settings(eeprom);
protocols::SomfyRts somfy(&settings);

void setup() {
    eeprom.init();                         // EEPROM.begin(size) on ESP8266 / ESP32 / RP2040
    settings.load();
}
```

How it works:
- Each `set()` appends a record (key, value, CRC-16) after the previous one: no erase, so little wear. Writing an unchanged value writes nothing.
- When the page is full, the current values are copied to the other page with the new value, and that page is committed last by writing its header (higher sequence number). Then the old page is no longer used.
- A power cut never loses data: a half-written record fails its CRC and is ignored, a half-done copy leaves the old page active. The tests cut the power after every possible byte and check that each key keeps its old or new value.
- On EEPROM, `ByteMemoryFlash` applies the flash rules (erase = 0xFF, a write only clears bits) so the power-cut safety is the same, and only writes the bytes that change. A Uno EEPROM (100 000 writes per byte) holds about twenty rolling codes; with the log spread over 1 KB, that is far more presses than a remote ever gets.
- Other backends (ESPHome preferences, another EEPROM) only need a `FlashRegion`, a `ByteMemoryFlash` (byte read / write) or a `Settings` implementation.

## Chacon DIO

`ChaconDio::message(senderId, unit, on)` is a press of a remote with that 26-bit id, `groupMessage(senderId, on)` switches all its units. Pairing: hold the plug button until it blinks, then send "on" for the unit. Use the id of your existing remote (read it from the JSON output) to control plugs already paired with it.

## PT2262 / EV1527 and ARC

- `Pt2262` reports any 24-bit fixed code: `address` is the first 20 bits, `raw` the last 4, `pulse_us` the pulse length of that remote. To copy a remote, press it, then send the same JSON back, or `Pt2262::message(0xABCDE2, pulseUs)`. Some receivers only accept a pulse length close to the one of their remote.
- `Arc::message('C', 3, on)` is the remote with the wheels on C and 3. No pairing.
- ARC remotes contain a PT2262: both protocols decode them. The first one added to the hub reports the frame, so add `Arc` before `Pt2262`. Without `Arc`, these remotes are reported as plain codes.
- The other plugs with a PT2262 give a meaning to the same codes. Add the most specific first: `RisingSun`, `ChaconEmw200`, `Energenie5`, `Impuls`, `Arc`, `ElroAb400d`, then `Pt2262`. Some codes are valid in two formats (an EMW200 "off" is also a RisingSun "off"): the first one reports them.
- `ElroAb400d::message(system, device, on)` and `Impuls::message(...)`: the DIP switches, switch 1 / A = bit 4, 1 = switch on. The usual remotes have one device switch on: A = 16, B = 8, C = 4, D = 2, E = 1.
- `RisingSun::message(system 0..3, unit 1..4, on)`, `ChaconEmw200::message('A'..'C', 1..4, on)`, `Energenie5::message(jumpers, button 1..5, on)`.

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
- `rain_mm` is the running total counted by the sensor. Pressure, UV, rain rate and version 1.0 sensors are not supported.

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

## Adding a protocol

1. Add an id to `ProtocolId` (`src/rf32/core/message.h`) and its name to `protocolName()`.
2. Derive from `protocols::PulseProtocol` (OOK: `decode(Pulse)`, `encode(PulseSink)`, `validate()`) or `protocols::PacketProtocol` (FSK: `decode(bytes)`, `encode(bytes)`). Both must define `id()` and `frequencyHz()`: the radio tunes to it. A packet protocol also describes its on-air format in `format()` (modulation, baud rate, deviation, sync word, preamble, CRC...) in physical units: the radio computes the chip registers. The protocol file therefore holds the whole protocol, and no chip register. A protocol that commands a device also describes what it sends in `capabilities()` (address and unit ranges, commands): user interfaces build their forms from it, and `test/test_capabilities.cpp` checks it against `validate()`.
3. Add a loopback case in `test/test_protocols.cpp`: encode, distort, add noise, decode.
4. Register it: `hub.add(myProtocol, radio433)`. When two protocols decode the same frame, the first one added reports it.

Decoders receive every pulse the radio hears, noise included, and must reset themselves on anything unexpected. Several decoders see the same pulses in parallel.

## Tests

The protocols, the frame codecs and the hub run on a PC (no hardware):
```
cmake -S test -B build-test && cmake --build build-test && ctest --test-dir build-test -C Debug --output-on-failure
```
They cover:
- Sauter: the 10 captured frames decode and re-encode byte for byte, bad checksum, clamping; learning a remote from a real frame, the duplicate frame equal to the remote's, heater acknowledgements (off, comfort, boost) of a learned remote, unknown remotes neither sent nor reported, learning timeout, remotes added and forgotten.
- Every 433 MHz protocol: encode then decode with ±110 µs pulse distortion and noise around the frame; Somfy up / down / my / prog / toggle / raw codes, frame codec, address byte order, corruption; DIO with the standard HomeEasy timings; Digoo single row not reported; PT2262 pulse lengths from 250 to 500 us; validation errors.
- Real transmissions: an ARC remote captured by RFXCOM, Oregon THGR122NX and WGR800 messages from their public documentation, the HomeEasy EU command words of RFLink's examples, a Byron SX capture.
- Nexus (humidity and CRC variants, old Digoo driver timings), La Crosse, Fine Offset, HomeEasy EU, X10, Byron SX: loopback, parity / CRC / complement errors rejected, single frames of protocols without checksum not reported, CRC-8 check value.
- Hideki, La Crosse TX141 (TH, Bv2, W), F007TH: captures from the rtl_433_tests repository decode to rtl_433's values; Hideki encodes the Cresta document example bit for bit. Livolo and the short pulse PT2262 plugs (Impuls) are tested with ±40 µs distortion, TX141 with ±60 µs.
- PT2262 plugs: rc-switch symbols, Etekcity captures, which protocol reports each code in the hub order. SelectPlus: the RFLink capture.
- Cross-talk: each protocol's transmission fed into every other decoder decodes nothing.
- Hub: registration rules, repeat filter and its time window, validation before transmit, Somfy rolling code from the protocol (`SomfyRts::message()` and raw messages), Sauter target and room temperature, Sauter send waiting for the heater acknowledgement (sent once when acknowledged, again while the heater shows the old mode, timeout when it does not answer), listener removal, unsupported protocols, transmit queue (including 200 messages queued from a second thread).
- JSON: `fromJson()` commands, errors, `toJson()` -> `fromJson()` round trips, numbers without `%f`.
- Home Assistant bridge: climate discovery (name escaped, setpoint range), states from the remote and the heater acknowledgement, mode / preset / setpoint commands sent as the remote and confirmed, setpoint kept while off, unknown remotes and invalid commands ignored; switch discovery, state from the remote, command; group commands ignored; sensors added value by value; protocols not enabled ignored; learned remote announced and forgotten; everything announced again on reconnection.
- RFXtrx bridge: every packet type both ways, a host session (reset, status, start receiver, command and ACK, received frame reported, set mode, NAK, wrong command, frequency select), packets split across reads, receiving modes saved and loaded, RFY list / erase remotes, long press acknowledged before the transmission.
- CC1101 driver on a fake chip: packet finishing during a poll, pending packet kept across a send, PA table restored after sleep.
- RFM69 driver on a fake SX1231: bandwidth, power and frequency calculations, Sauter registers, packet sent with its length byte, boost only during TX, packet and RSSI read, OOK pulse radio on one shared data pin.
- Capabilities: for every protocol that commands a device, each command it lists is accepted at both ends of its address and unit ranges, and an address past the range is rejected; sensors list no command.
- Edge capture: glitch filter, timer wrap-around, overflow. GPIO radio: TX timing, own frame decoded, split pulses merged.
- Settings: set / get / overwrite / remove / clear / reload, 2000 updates through compaction, power cut after every byte.

The library also compiles without warnings for an Arduino Uno (avr-gcc, `-Wall -Wextra`) and in the ESP-IDF example.

## Next steps
- ESPHome external component: a `rf32` hub component, with Home Assistant entities (cover for Somfy, switch for DIO, light for Seamaid, sensors for Nexus / RS8706W / Oregon, climate for Sauter).
- Or an MQTT gateway publishing `toJson()` and sending what `fromJson()` reads from a command topic.
- Until then, Home Assistant reaches the 433 MHz protocols through its RFXCOM integration (RFXtrx bridge).
