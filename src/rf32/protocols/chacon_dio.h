#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Chacon DIO / HomeEasy "advanced" protocol, 433.92 MHz OOK (plugs, switches, door bells).
// 32 bits, each sent as a bit and its inverse: 26-bit sender id, group flag, on/off, 4-bit unit.
//
// Message mapping:
//   address  sender id (26 bits)     unit  0..15
//   command  On / Off                group true = all units of the sender
// Pairing: put the receiver in learn mode and send On from the sender id to register.
class ChaconDio : public PulseProtocol {
public:
    static constexpr uint8_t kDefaultRepeat = 4;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    static Message message(uint32_t senderId, uint8_t unit, bool on);
    static Message groupMessage(uint32_t senderId, bool on);  // All units of the sender

    ProtocolId id() const override { return ProtocolId::ChaconDio; }
    Capabilities capabilities() const override {
        return {0, 0x3FFFFFF, 0, 15, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    enum class State : uint8_t { WaitLatch, High, Low };

    bool finish(Message &message);

    State state_{State::WaitLatch};
    uint8_t count_{0};   // Physical bits received (64 per frame)
    uint64_t bits_{0};   // Physical bits, first received in the highest position
};

}  // namespace protocols
}  // namespace rf32
