#include "rf32/protocols/rising_sun.h"

// From rc-switch (getCodeWordB) and rfcontroljs switch32: symbols 0..3 = system 1..4, the
// selected one '0', the others 'F'; 4..7 = unit 1..4, same coding; 8..10 = FFF; 11 = 'F' on,
// '0' off.

namespace rf32 {
namespace protocols {

constexpr uint16_t RisingSun::kPulseUs;

Message RisingSun::message(uint8_t system, uint8_t unit, bool on) {
    Message message;
    message.protocol = ProtocolId::RisingSun;
    message.address = system;
    message.unit = unit;
    message.command = on ? Command::On : Command::Off;
    return message;
}

bool RisingSun::parse(uint32_t code, uint16_t, Message &message) const {
    const int system = selectedSymbol(code, 0, 4);
    const int unit = selectedSymbol(code, 4, 4);
    const char last = symbolAt(code, 11);
    if (system < 0 || unit < 0 || symbolAt(code, 8) != 'F' || symbolAt(code, 9) != 'F' ||
        symbolAt(code, 10) != 'F' || (last != 'F' && last != '0')) {
        return false;
    }
    message = RisingSun::message(static_cast<uint8_t>(system), static_cast<uint8_t>(unit + 1), last == 'F');
    return true;
}

Result RisingSun::validate(const Message &message) const {
    if (message.address > 3 || message.unit < 1 || message.unit > 4 ||
        (message.command != Command::On && message.command != Command::Off)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void RisingSun::encode(const Message &message, PulseSink &sink) const {
    uint32_t code = codeOf("FFFFFFFFFFFF");
    code = withSymbol(code, static_cast<uint8_t>(message.address), '0');
    code = withSymbol(code, static_cast<uint8_t>(4 + message.unit - 1), '0');
    code = withSymbol(code, 11, message.command == Command::On ? 'F' : '0');
    sendCode(sink, code, kPulseUs, repeatCount(message));
}

}  // namespace protocols
}  // namespace rf32
