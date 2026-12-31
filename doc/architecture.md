# Architecture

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
   RisingSun Energenie5 EnergenieEner002 HomeEasyEu
   X10 X10Security Livolo LightwaveRf Blyss Kambrook Dooya ByronSx
   SelectPlus Oregon OregonV1 LaCrosseTx LaCrosseTx141
   FineOffsetWh2
   Hideki AmbientF007th Wt450 MaverickEt73x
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
- **Bridge** (`bridge/`): host protocols on top of the hub. `bridge::Rfxtrx` speaks the RFXtrx protocol of the RFXCOM transceivers, so Home Assistant, Domoticz... drive rf32 through their RFXCOM integration (see [RFXtrx bridge](home-assistant.md#rfxtrx-bridge-home-assistant-rfxcom-integration)).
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

## Adding a protocol

1. Add an id to `ProtocolId` (`src/rf32/core/message.h`) and its name to `protocolName()`.
2. Derive from `protocols::PulseProtocol` (OOK: `decode(Pulse)`, `encode(PulseSink)`, `validate()`) or `protocols::PacketProtocol` (FSK: `decode(bytes)`, `encode(bytes)`). Both must define `id()` and `frequencyHz()`: the radio tunes to it. A packet protocol also describes its on-air format in `format()` (modulation, baud rate, deviation, sync word, preamble, CRC...) in physical units: the radio computes the chip registers. The protocol file therefore holds the whole protocol, and no chip register. A protocol that commands a device also describes what it sends in `capabilities()` (address and unit ranges, commands): user interfaces build their forms from it, and `test/test_capabilities.cpp` checks it against `validate()`.
3. Add a loopback case in `test/test_protocols.cpp`: encode, distort, add noise, decode.
4. Register it: `hub.add(myProtocol, radio433)`. When two protocols decode the same frame, the first one added reports it.

Decoders receive every pulse the radio hears, noise included, and must reset themselves on anything unexpected. Several decoders see the same pulses in parallel.
