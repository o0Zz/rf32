#pragma once

#include "rf32/protocols/pt2262.h"

namespace rf32 {
namespace protocols {

// ELRO AB400D plugs and remotes, 433.92 MHz OOK, also sold as Flamingo, Sartano, Brennenstuhl,
// SilverCrest, Phenix. Ten DIP switches in the plug and the remote: 1..5 (system code) and
// A..E (device). A PT2262 sends them: switch on = '0', off = 'F', then 0F = on, F0 = off.
//
// Message mapping:
//   address  system DIP switches 1..5, switch 1 = bit 4 ... switch 5 = bit 0, 1 = switch on
//   unit     device DIP switches A..E, A = bit 4 ... E = bit 0 (one switch on: A = 16, B = 8,
//            C = 4, D = 2, E = 1)
//   command  On / Off
// The codes of some other remotes also fit this format: add the protocols with fixed symbols
// (RisingSun, ChaconEmw200, Energenie5, Impuls, Arc) to the hub before ElroAb400d, and Pt2262 last.
class ElroAb400d : public Pt2262 {
public:
    static constexpr uint16_t kPulseUs = 350;

    static Message message(uint8_t system, uint8_t device, bool on);

    ProtocolId id() const override { return ProtocolId::ElroAb400d; }
    Capabilities capabilities() const override {
        return {0, 31, 0, 31, commandBit(Command::On) | commandBit(Command::Off), 0};
    }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    bool parse(uint32_t code, uint16_t pulseUs, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
