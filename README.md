# heater-lib

heater-lib is a platform-agnostic library that controls electric heaters through their radio remote protocol, using a TI CC1101 sub-GHz transceiver.

It follows the same design as [climate-uart](https://github.com/o0zz/climate-uart): one shared interface (`HeaterInterface`), one class per heater brand, and a small transport layer (SPI) per platform (ESP-IDF, Arduino).

## Supported heaters
- [X] Sauter (868 MHz RF remote)

## Wiring

| CC1101 | ESP32-C6 (example defaults: SuperMini and XIAO carrier) |
|--------|------------------------------------|
| VCC    | 3V3 (never 5 V)                    |
| GND    | GND                                |
| SCK    | GPIO19                             |
| MOSI   | GPIO18                             |
| MISO / GDO1 | GPIO20                        |
| CSn    | GPIO1                              |
| GDO0   | not used                           |

The carrier boards (`hardware/carrier/`) also have a slot for a 433 MHz CC1101 module (2x4 header) on the same SPI bus: CSn GPIO0, GDO0 GPIO6, GDO2 GPIO7 on the SuperMini. No 433 MHz protocol is in the library yet.

Change the pins with `idf.py menuconfig` > "Heater example". Use an 868 MHz CC1101 module: the 433 MHz modules have a matching network tuned for 433 MHz and work badly at 868 MHz.

## Example ESP32 (ESP-IDF)
```cpp
#include "heater_lib/protocols/sauter.h"
#include "heater_lib/transport/spi_transport_esp32.h"

using namespace heater_lib;

extern "C" void app_main() {
    static transport::SpiTransportESP32 spi(SPI2_HOST, /*sck=*/19, /*mosi=*/18, /*miso=*/20, /*cs=*/1);
    static radio::Cc1101 cc1101(spi);
    static protocols::Sauter sauter(cc1101);  // Default remote id 5A B5 07
    HeaterInterface &heater = sauter;

    if (heater.init() != kSuccess) {
        return;
    }

    HeaterSettings settings;
    settings.mode = HeaterMode::Comfort;
    settings.temperature = 21.0f;
    heater.setState(settings);

    while (true) {
        heater.poll();  // Picks up changes made with the original remote
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
```

### Feedback from the original remote
The CC1101 stays in RX between commands. When someone uses the original remote, `poll()` decodes its frame, updates `getState()` / `getRoomTemperature()` and calls the callback:
```cpp
void onRemoteFrame(const protocols::Sauter::Frame &frame, void *context) {
    // frame.mode, frame.temperature, frame.roomTemperatureRaw / 4.0f -> publish to Home Assistant
}

sauter.setRemoteFrameCallback(onRemoteFrame, /*context=*/nullptr);
```
- The CC1101 keeps one packet only: call `poll()` at least every 50 ms (a dedicated task is best).
- `Sauter::receive(frame)` reads one frame from any remote without changing the state (sniffing).
- The captures only contain remote frames: no reply from the heater is known yet. The state is "last command heard", not a confirmation from the heater. The example prints every frame it hears, so a heater reply would show up there.

A full project is in `examples/esp32`:
```
cd examples/esp32
idf.py set-target esp32c6
idf.py menuconfig   # pins, remote id
idf.py build flash monitor
```
It sends a comfort command on boot, then prints every Sauter frame it receives, from any remote.

## Example Arduino
```cpp
#include <HeaterLib.h>

heater_lib::transport::SpiTransportArduino spi(SPI, /*cs=*/10);
heater_lib::radio::Cc1101 cc1101(spi);
heater_lib::protocols::Sauter heater(cc1101);

void setup() {
    Serial.begin(115200);
    heater.init();

    heater_lib::HeaterSettings settings;
    settings.mode = heater_lib::HeaterMode::Comfort;
    settings.temperature = 21.0f;
    heater.setState(settings);
}

void loop() {
    heater.poll();
}
```

## Sauter protocol

Reverse engineered from the original remote: SPI sniffing between its MCU and its CC1101 (radio configuration), then radio captures (frames).

Radio: 868.25 MHz, 2-FSK, 28.5 kHz deviation, 9.6 kBaud, Manchester, sync word `0x5056`, 24 bytes preamble, variable packet length, no hardware CRC.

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
| 21-22 | `08 0B` | Unknown |
| 23 | checksum | XOR of bytes 1 to 22 |
| 24 | `77` | End of frame |

`test/` re-encodes the 10 captured frames byte for byte:
```
cmake -S test -B build-test && cmake --build build-test && build-test/Debug/test_sauter
```

### Open questions
- **Bytes 14-15.** The value rises during a boost (20.5 > 24.5 °C), so it is probably the room temperature measured by the remote. If the heater regulates on this value, it must stay true: call `Sauter::setRoomTemperature()` with a real sensor value, or keep the original remote active so `poll()` copies its value. Until a value is known, the library sends 21.5 °C.
- **Boost duration.** The 15 min and 30 min boost frames look the same. The duration is probably set on the heater.
- **Keep-alive.** The original remote may resend its state periodically. If the heater falls back to its own program after a while, resend the state from the application (for example every 10 minutes).
- **Remote id.** The heater may only accept its paired remote. The example prints the id of every remote it hears: set it with `idf.py menuconfig` or the `Sauter` constructor.
