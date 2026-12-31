#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// WT450 / WT450H / WT260H / WT405H / WT440H thermo-hygrometers (also sold as UPM, Esic, Unitec),
// 433.92 MHz OOK. Differential Manchester: a level change at every bit boundary, bit time 1952 us,
// a 1 has a change in the middle (two 976 us halves), a 0 has none. 36 bits, sent 3 times:
//   1100 | house code (4) | channel - 1 (2) | 11 | battery low | humidity (7) |
//   temperature + 50 (8, integer part) | sixteenths (4) | sequence (2) | parity (2)
// The parity: XOR of the bytes, folded to 2 bits, is 0. The sequence counts the copies.
//
// Message: address = house code 0..15, unit = channel 1..4, temperature, humidity, battery.
// A reading is reported when two copies agree (2 parity bits are a weak check).
// Sending: sensor emulation, for the tests.
class Wt450 : public PulseProtocol {
public:
    ProtocolId id() const override { return ProtocolId::Wt450; }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 3; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    bool addBit(bool bit);
    bool finish(Message &message);

    bool ready_{false};    // Silence seen: the next pulse starts a frame
    bool halfBit_{false};  // First half of a 1 received
    uint8_t count_{0};
    uint64_t bits_{0};
    uint32_t previous_{0};  // Last frame without its sequence and parity
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
