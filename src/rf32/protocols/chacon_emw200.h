#pragma once

#include "rf32/protocols/pt2262.h"

namespace rf32 {
namespace protocols {

// Chacon EMW200 plugs and remotes (EMW200TC), 433.92 MHz OOK, short pulse 480 us. Channel
// switch A..C on the remote, buttons 1..4.
//
// Message mapping:
//   address  channel 0..2 = A..C       unit  1..4
//   command  On / Off
// An Off code with unit 2..4 is also a valid RisingSun code: the first one added to the hub
// reports it. On codes are only EMW200.
class ChaconEmw200 : public Pt2262 {
public:
    static constexpr uint16_t kPulseUs = 480;

    static Message message(char channel, uint8_t unit, bool on);  // 'A'..'C', 1..4

    ProtocolId id() const override { return ProtocolId::ChaconEmw200; }
    Capabilities capabilities() const override {
        return {0, 2, 1, 4, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    bool parse(uint32_t code, uint16_t pulseUs, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
