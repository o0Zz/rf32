#pragma once

#include "rf32/protocols/pt2262.h"

namespace rf32 {
namespace protocols {

// ARC: plugs and remotes with code wheels, 433.92 MHz OOK (older KlikAanKlikUit, Chacon / DI.O,
// Intertechno, HomeEasy). The remotes hold a PT2262 chip: same coding, the 24 bits get a meaning.
//
// Message mapping:
//   address  house code, 0..15 = wheel A..P      unit  1..16, as on the wheel
//   command  On / Off
// No pairing: set the wheels of the plug to the same house and unit.
//
// Pt2262 decodes these frames too: add Arc to the hub before Pt2262, the first one reports them.
class Arc : public Pt2262 {
public:
    static constexpr uint16_t kPulseUs = 375;

    static Message message(char house, uint8_t unit, bool on);  // 'A'..'P', 1..16

    ProtocolId id() const override { return ProtocolId::Arc; }
    Capabilities capabilities() const override {
        return {0, 15, 1, 16, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    bool parse(uint32_t code, uint16_t pulseUs, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
