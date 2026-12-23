#pragma once

#include "rf32/protocols/pt2262.h"

namespace rf32 {
namespace protocols {

// Energenie 5-gang and Etekcity ZAP 5LX plugs and remotes, 433.92 MHz OOK, short pulse 190 us.
// The remote has 5 address jumpers and 5 buttons.
//
// Message mapping:
//   address  jumpers 1..5, jumper 1 = bit 4, 1 = jumper open (as RFXCOM counts them)
//   unit     button 1..5
//   command  On / Off
// Layout taken from Etekcity codes captured by users, not tested on hardware yet.
class Energenie5 : public Pt2262 {
public:
    static constexpr uint16_t kPulseUs = 190;

    static Message message(uint8_t jumpers, uint8_t button, bool on);

    ProtocolId id() const override { return ProtocolId::Energenie5; }
    Capabilities capabilities() const override {
        return {0, 31, 1, 5, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    bool parse(uint32_t code, uint16_t pulseUs, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
