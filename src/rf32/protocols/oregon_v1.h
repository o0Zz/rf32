#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Oregon Scientific version 1.0 thermometers (THN128, THR128, THR138, THC138...), 433.92 MHz OOK.
// Manchester with a 2930 us bit (a 1 is high then low, a 0 low then high). 12 preamble bits, a
// 4200 us gap, a 5780 us sync pulse, a 5200 us gap, then 32 bits, each byte least significant bit
// first. Sent twice. Nibbles:
//   0 rolling id   1 channel - 1 in bits 2-3   2-4 temperature, BCD tenths, units, tens
//   5 bit 3 battery low, bit 1 negative        6-7 checksum: sum of bytes 0-2, carry added back
//
// Message: address = rolling id 0..15 (changes with the batteries), unit = channel 1..3,
// temperature, battery. Sending: sensor emulation, for the tests.
class OregonV1 : public PulseProtocol {
public:
    ProtocolId id() const override { return ProtocolId::OregonV1; }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 2; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    enum class State : uint8_t { Idle, Sync, Bits };

    void addBit(bool bit);
    bool finish(Message &message) const;

    State state_{State::Idle};
    bool atMid_{false};  // The last edge was in the middle of a bit
    uint8_t count_{0};
    uint32_t bits_{0};   // First bit received in bit 0
};

}  // namespace protocols
}  // namespace rf32
