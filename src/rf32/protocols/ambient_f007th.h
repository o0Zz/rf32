#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Ambient Weather F007TH / F012TH thermo-hygrometers, 433.92 MHz OOK, also TFA 30.3208.02 and
// SwitchDoc F016TH. Manchester, half bit 488 us (1 = carrier on then off). Three repeats back to
// back: eleven 1 bits, 0, 1, 48 data bits, four 0 bits.
//
//   byte 0   0x45 (model)
//   byte 1   id, random at power up
//   byte 2   battery low (1) | channel - 1 (3) | temperature high bits (4)
//   byte 3   temperature low bits: Fahrenheit * 10 + 400
//   byte 4   humidity
//   byte 5   LFSR digest of bytes 0..4 (generator 0x98, key 0x3E) xor 0x64
//
// Message: address = id, unit = channel 1..8, temperature (Celsius), humidity, battery.
class AmbientF007th : public PulseProtocol {
public:
    ProtocolId id() const override { return ProtocolId::AmbientF007th; }
    Capabilities capabilities() const override {
        return {0, 0xFF, 1, 8, commandBit(Command::None), field::kTemperature | field::kHumidity};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 3; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    bool half(bool level, Message &message);

    uint8_t preamble_{0};  // Single half bits in a row
    bool inFrame_{false};
    bool haveFirst_{false};
    bool first_{false};  // First half of the current bit
    uint8_t count_{0};
    uint8_t bytes_[7]{};
};

}  // namespace protocols
}  // namespace rf32
