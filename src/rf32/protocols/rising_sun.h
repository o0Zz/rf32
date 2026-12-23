#pragma once

#include "rf32/protocols/pt2262.h"

namespace rf32 {
namespace protocols {

// Rising Sun RSL366 / Conrad / PROmax plugs and remotes, 433.92 MHz OOK, short pulse 440 us.
// Same codes as COCO GDR2 / Chacon 54660 / Maplin sets and rc-switch "type B": two rotary
// switches or buttons, system I..IV and unit 1..4.
//
// Message mapping:
//   address  system 0..3 = I..IV (RFXCOM house A..D)      unit  1..4
//   command  On / Off
class RisingSun : public Pt2262 {
public:
    static constexpr uint16_t kPulseUs = 440;

    static Message message(uint8_t system, uint8_t unit, bool on);  // 0..3, 1..4

    ProtocolId id() const override { return ProtocolId::RisingSun; }
    Capabilities capabilities() const override {
        return {0, 3, 1, 4, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    bool parse(uint32_t code, uint16_t pulseUs, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
