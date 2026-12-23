#pragma once

#include "rf32/protocols/pulse_width_sensor.h"

namespace rf32 {
namespace protocols {

// La Crosse TX2 / TX3 / TX4 / TX17 temperature and humidity sensors (WS-23xx stations), 433.92 MHz.
// Pulse width coding, 44 bits (11 nibbles, MSB first):
//   0x0 | 0xA | type (0 temperature, E humidity) | id (7 bits) + parity (1) |
//   value: 3 BCD digits | integer part again: 2 BCD digits | checksum (sum of the nibbles before)
// Temperature: value / 10 - 50 C. Humidity: the 2 first digits, %.
// The parity bit makes the bits of the value and the parity bit even.
//
// Temperature and humidity come in separate messages: address = id (changes when the battery is
// replaced), temperature or humidity.
class LaCrosseTx : public PulseWidthSensor {
public:
    LaCrosseTx();
    ProtocolId id() const override { return ProtocolId::LaCrosseTx; }
    Capabilities capabilities() const override {
        return {0, 0x7F, 0, 0, commandBit(Command::None), field::kTemperature};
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
