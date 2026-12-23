#include "rf32/protocols/elro_ab400d.h"

// From rc-switch (getCodeWordA) and pilight elro_800_switch: symbols 0..4 = DIP 1..5,
// 5..9 = DIP A..E, a switch on sends '0', off 'F'. Symbols 10, 11: "0F" = on, "F0" = off.

namespace rf32 {
namespace protocols {

constexpr uint16_t ElroAb400d::kPulseUs;

Message ElroAb400d::message(uint8_t system, uint8_t device, bool on) {
    Message message;
    message.protocol = ProtocolId::ElroAb400d;
    message.address = system;
    message.unit = device;
    message.command = on ? Command::On : Command::Off;
    return message;
}

bool ElroAb400d::parse(uint32_t code, uint16_t, Message &message) const {
    uint8_t switches[2] = {0, 0};
    for (uint8_t i = 0; i < 10; ++i) {
        const char symbol = symbolAt(code, i);
        if (symbol != '0' && symbol != 'F') {
            return false;
        }
        switches[i / 5] = static_cast<uint8_t>(switches[i / 5] << 1 | (symbol == '0' ? 1u : 0u));
    }
    const char a = symbolAt(code, 10);
    const char b = symbolAt(code, 11);
    const bool on = a == '0' && b == 'F';
    if (!on && !(a == 'F' && b == '0')) {
        return false;
    }
    message = ElroAb400d::message(switches[0], switches[1], on);
    return true;
}

Result ElroAb400d::validate(const Message &message) const {
    if (message.address > 31 || message.unit > 31 ||
        (message.command != Command::On && message.command != Command::Off)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void ElroAb400d::encode(const Message &message, PulseSink &sink) const {
    uint32_t code = 0;
    for (uint8_t i = 0; i < 5; ++i) {
        code = withSymbol(code, i, (message.address >> (4 - i)) & 1u ? '0' : 'F');
        code = withSymbol(code, static_cast<uint8_t>(5 + i), (message.unit >> (4 - i)) & 1u ? '0' : 'F');
    }
    const bool on = message.command == Command::On;
    code = withSymbol(code, 10, on ? '0' : 'F');
    code = withSymbol(code, 11, on ? 'F' : '0');
    sendCode(sink, code, kPulseUs, repeatCount(message));
}

}  // namespace protocols
}  // namespace rf32
