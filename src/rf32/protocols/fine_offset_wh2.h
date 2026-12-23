#pragma once

#include "rf32/protocols/pulse_width_sensor.h"

namespace rf32 {
namespace protocols {

// Fine Offset WH2 temperature / humidity sensors, 433.92 MHz, and their clones (Alecto WS-1700
// family, Agimex Rosenborg, ClimeMET, TFA 30.3157, Telldus). Pulse width coding, 48 bits:
//   0xFF | 4 (type) | id (8) | temperature x10, sign + 11 bits (12) | humidity (8) | CRC-8 (8)
// CRC: polynomial 0x31, init 0, over the 4 bytes after 0xFF. Humidity 0xFF: temperature only sensor.
//
// Message: address = id (changes when the battery is replaced), temperature, humidity.
class FineOffsetWh2 : public PulseWidthSensor {
public:
    FineOffsetWh2();
    ProtocolId id() const override { return ProtocolId::FineOffsetWh2; }
    Capabilities capabilities() const override {
        return {0, 0xFF, 0, 0, commandBit(Command::None), field::kTemperature | field::kHumidity};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 2; }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;  // Sensor emulation, for tests

protected:
    bool parse(uint64_t row, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
