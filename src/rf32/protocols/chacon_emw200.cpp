#include "rf32/protocols/chacon_emw200.h"

// From rfcontroljs switch26 (Chacon EMW200TC): symbols 0..2 = channel A..C, the selected one '0',
// the others 'F'; 3..6 = unit 1..4, same coding; 7..10 = FFFF; 11 = '1' on, '0' off.

namespace rf32 {
namespace protocols {

constexpr uint16_t ChaconEmw200::kPulseUs;

Message ChaconEmw200::message(char channel, uint8_t unit, bool on) {
    Message message;
    message.protocol = ProtocolId::ChaconEmw200;
    message.address = static_cast<uint32_t>(channel - 'A');
    message.unit = unit;
    message.command = on ? Command::On : Command::Off;
    return message;
}

bool ChaconEmw200::parse(uint32_t code, uint16_t, Message &message) const {
    const int channel = selectedSymbol(code, 0, 3);
    const int unit = selectedSymbol(code, 3, 4);
    const char last = symbolAt(code, 11);
    if (channel < 0 || unit < 0 || (last != '1' && last != '0')) {
        return false;
    }
    for (uint8_t i = 7; i < 11; ++i) {
        if (symbolAt(code, i) != 'F') {
            return false;
        }
    }
    message = ChaconEmw200::message(static_cast<char>('A' + channel), static_cast<uint8_t>(unit + 1), last == '1');
    return true;
}

Result ChaconEmw200::validate(const Message &message) const {
    if (message.address > 2 || message.unit < 1 || message.unit > 4 ||
        (message.command != Command::On && message.command != Command::Off)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void ChaconEmw200::encode(const Message &message, PulseSink &sink) const {
    uint32_t code = codeOf("FFFFFFFFFFF0");
    code = withSymbol(code, static_cast<uint8_t>(message.address), '0');
    code = withSymbol(code, static_cast<uint8_t>(3 + message.unit - 1), '0');
    code = withSymbol(code, 11, message.command == Command::On ? '1' : '0');
    sendCode(sink, code, kPulseUs, repeatCount(message));
}

}  // namespace protocols
}  // namespace rf32
