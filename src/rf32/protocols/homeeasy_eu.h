#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// HomeEasy EU (HE300EU remotes, HE301 / HE8xx switches, door and motion sensors), 433.92 MHz.
// Not the HomeEasy UK / KlikAanKlikUit protocol: that one is ChaconDio.
// 57 bits, each a 275 us pulse then a 275 us (0) or 1375 us (1) gap, then a 275 us stop pulse:
//   preamble 11000111100 | address (32) | command word (14): type (4), command (4), channel (6)
//
// Message: address = 32-bit address, unit = channel 0..63, command On / Off, group (all the
// channels of the address). No pairing code: put the receiver in learning mode, then send "on".
class HomeEasyEu : public PulseProtocol {
public:
    static constexpr uint8_t kDefaultRepeat = 6;

    static Message message(uint32_t address, uint8_t channel, bool on, bool group = false);

    ProtocolId id() const override { return ProtocolId::HomeEasyEu; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFFFFF, 0, 63, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    uint64_t bits_{0};
    uint8_t count_{0};
    uint64_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
