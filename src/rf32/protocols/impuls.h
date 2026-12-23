#pragma once

#include "rf32/protocols/pt2262.h"

namespace rf32 {
namespace protocols {

// IMPULS plugs and remotes (Action, Netherlands), 433.92 MHz OOK, short pulse 150 us. Ten DIP
// switches like ELRO, but the system switches send '1' when on, and on / off are swapped:
// "F0" = on, "0F" = off.
//
// Message mapping (same as ElroAb400d):
//   address  system DIP switches 1..5, switch 1 = bit 4, 1 = switch on. At least one switch on:
//            all off sends the same symbols as an ELRO remote.
//   unit     device DIP switches A..E, A = bit 4
//   command  On / Off
class Impuls : public Pt2262 {
public:
    static constexpr uint16_t kPulseUs = 150;

    static Message message(uint8_t system, uint8_t device, bool on);

    ProtocolId id() const override { return ProtocolId::Impuls; }
    Capabilities capabilities() const override {
        return {1, 31, 0, 31, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    bool parse(uint32_t code, uint16_t pulseUs, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
