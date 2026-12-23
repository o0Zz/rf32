#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Livolo wall switches and remotes, 433.92 MHz OOK. A start pulse (500 us), then 23 bits where the
// level changes after every segment: 0 = two short segments (150 us), 1 = one long segment
// (300 us). Bits: remote id (16) | key code (7), most significant first. No checksum: a frame is
// reported once received twice. The remote sends it about 150 times.
//
// Each key toggles the switches paired with it. Pairing: hold the switch until it beeps, then
// send the key.
//
// Message mapping:
//   address  remote id 0..65535
//   Toggle   unit = button 1..10 of the full remote (key codes 0, 96, 120, 24, 80, 48, 108, 12, 72, 40)
//   Off      all off (key code 106)
//   Raw      any other key code in rawCommand: scenes 90, 114, 10, 18, mini remote 8, 16, 56, 42
class Livolo : public PulseProtocol {
public:
    static constexpr uint8_t kAllOff = 106;

    static Message message(uint16_t remote, uint8_t button);  // Toggle button 1..10

    ProtocolId id() const override { return ProtocolId::Livolo; }
    Capabilities capabilities() const override {
        return {0, 0xFFFF, 1, 10, commandBit(Command::Toggle) | commandBit(Command::Off) | commandBit(Command::Raw), 0};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 150; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    bool started_{false};
    bool halfZero_{false};  // First short segment of a 0
    uint8_t count_{0};
    uint32_t bits_{0};
    uint32_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
