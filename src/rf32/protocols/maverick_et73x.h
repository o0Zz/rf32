#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Maverick ET-732 / ET-733 wireless BBQ thermometers (two probes), 433.92 MHz OOK.
// 4 identical messages every 12 s, each after 8 carrier pulses (230 us, 5 ms apart).
// A message is 104 Manchester bits at 2000 bit/s (250 us halves; a 1 is high then low, a 0 low
// then high), which are pairs again: 01 = 1, 10 = 0, giving 52 bits:
//   preamble 0xFA8 (12) | state (4: 2 normal, 7 init) | probe 1 + 532 (10) | probe 2 + 532 (10) |
//   digest (16)
// The digest is an LFSR digest of state and probes (generator 0x8810, key 0xDD38) XOR a session id
// the transmitter draws at each reset: no check is possible, the session id is the address.
//
// Message: address = session id, temperature = probe 1, temperature2 = probe 2 (Celsius, whole
// degrees), rawCommand = state. Reported when two messages agree.
// Sending: transmitter emulation, for the tests.
class MaverickEt73x : public PulseProtocol {
public:
    ProtocolId id() const override { return ProtocolId::MaverickEt73x; }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 4; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    void addBit(bool bit);
    bool finish(Message &message);

    bool active_{false};   // First rising edge seen after a silence
    bool atMid_{false};    // The last edge was in the middle of a bit
    bool havePending_{false};
    bool pending_{false};  // First bit of a pair
    bool broken_{false};
    uint8_t count_{0};     // Decoded bits (pairs)
    uint64_t bits_{0};
    uint64_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
