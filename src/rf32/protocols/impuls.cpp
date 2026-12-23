#include "rf32/protocols/impuls.h"

// From pilight impuls.c and rfcontroljs switch6: symbols 0..4 = system code, '1' when set,
// 5..9 = program code, '0' when set, 'F' otherwise. Symbols 10, 11: "F0" = on, "0F" = off.

namespace rf32 {
namespace protocols {

constexpr uint16_t Impuls::kPulseUs;

Message Impuls::message(uint8_t system, uint8_t device, bool on) {
    Message message;
    message.protocol = ProtocolId::Impuls;
    message.address = system;
    message.unit = device;
    message.command = on ? Command::On : Command::Off;
    return message;
}

bool Impuls::parse(uint32_t code, uint16_t, Message &message) const {
    uint8_t system = 0;
    uint8_t device = 0;
    for (uint8_t i = 0; i < 5; ++i) {
        const char s = symbolAt(code, i);
        const char d = symbolAt(code, static_cast<uint8_t>(5 + i));
        if ((s != '1' && s != 'F') || (d != '0' && d != 'F')) {
            return false;
        }
        system = static_cast<uint8_t>(system << 1 | (s == '1' ? 1u : 0u));
        device = static_cast<uint8_t>(device << 1 | (d == '0' ? 1u : 0u));
    }
    const char a = symbolAt(code, 10);
    const char b = symbolAt(code, 11);
    const bool on = a == 'F' && b == '0';
    if (system == 0 || (!on && !(a == '0' && b == 'F'))) {
        return false;
    }
    message = Impuls::message(system, device, on);
    return true;
}

Result Impuls::validate(const Message &message) const {
    if (message.address < 1 || message.address > 31 || message.unit > 31 ||
        (message.command != Command::On && message.command != Command::Off)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Impuls::encode(const Message &message, PulseSink &sink) const {
    uint32_t code = 0;
    for (uint8_t i = 0; i < 5; ++i) {
        code = withSymbol(code, i, (message.address >> (4 - i)) & 1u ? '1' : 'F');
        code = withSymbol(code, static_cast<uint8_t>(5 + i), (message.unit >> (4 - i)) & 1u ? '0' : 'F');
    }
    const bool on = message.command == Command::On;
    code = withSymbol(code, 10, on ? 'F' : '0');
    code = withSymbol(code, 11, on ? '0' : 'F');
    sendCode(sink, code, kPulseUs, repeatCount(message));
}

}  // namespace protocols
}  // namespace rf32
