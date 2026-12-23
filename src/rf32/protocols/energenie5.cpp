#include "rf32/protocols/energenie5.h"

// Symbols 0..4 = jumpers 1..5, 'F' open, '0' closed. Symbols 5..9 = buttons 5..1: the pressed
// button sends '1', the others their idle symbol (F F F 0 0). Symbols 10, 11: "01" = on,
// "10" = off. Button 1 on = jumpers, "FFF01", "01".

namespace rf32 {
namespace protocols {

namespace {

constexpr char kIdle[5] = {'F', 'F', 'F', '0', '0'};  // Symbols 5..9 when their button is not pressed

}  // namespace

constexpr uint16_t Energenie5::kPulseUs;

Message Energenie5::message(uint8_t jumpers, uint8_t button, bool on) {
    Message message;
    message.protocol = ProtocolId::Energenie5;
    message.address = jumpers;
    message.unit = button;
    message.command = on ? Command::On : Command::Off;
    return message;
}

bool Energenie5::parse(uint32_t code, uint16_t, Message &message) const {
    uint8_t jumpers = 0;
    for (uint8_t i = 0; i < 5; ++i) {
        const char symbol = symbolAt(code, i);
        if (symbol != '0' && symbol != 'F') {
            return false;
        }
        jumpers = static_cast<uint8_t>(jumpers << 1 | (symbol == 'F' ? 1u : 0u));
    }
    uint8_t button = 0;
    for (uint8_t i = 0; i < 5; ++i) {
        const char symbol = symbolAt(code, static_cast<uint8_t>(5 + i));
        if (symbol == '1' && button == 0) {
            button = static_cast<uint8_t>(5 - i);
        } else if (symbol != kIdle[i]) {
            return false;
        }
    }
    const char a = symbolAt(code, 10);
    const char b = symbolAt(code, 11);
    const bool on = a == '0' && b == '1';
    if (button == 0 || (!on && !(a == '1' && b == '0'))) {
        return false;
    }
    message = Energenie5::message(jumpers, button, on);
    return true;
}

Result Energenie5::validate(const Message &message) const {
    if (message.address > 31 || message.unit < 1 || message.unit > 5 ||
        (message.command != Command::On && message.command != Command::Off)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Energenie5::encode(const Message &message, PulseSink &sink) const {
    uint32_t code = 0;
    for (uint8_t i = 0; i < 5; ++i) {
        code = withSymbol(code, i, (message.address >> (4 - i)) & 1u ? 'F' : '0');
        code = withSymbol(code, static_cast<uint8_t>(5 + i), kIdle[i]);
    }
    code = withSymbol(code, static_cast<uint8_t>(5 + 5 - message.unit), '1');
    const bool on = message.command == Command::On;
    code = withSymbol(code, 10, on ? '0' : '1');
    code = withSymbol(code, 11, on ? '1' : '0');
    sendCode(sink, code, kPulseUs, repeatCount(message));
}

}  // namespace protocols
}  // namespace rf32
