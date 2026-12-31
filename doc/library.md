# Using the library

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
