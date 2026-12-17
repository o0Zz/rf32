#include "rf32/protocols/arc.h"

// The 24 bits are 12 PT2262 inputs of two bits, 00 (tied low) or 01 (floating, "F"):
//   4 x house, least significant bit first, F = 1
//   4 x unit - 1, same coding
//   0 F F, then F = on, 0 = off

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kFixedMask = 0xAAAAFE;  // First bit of each input, and the whole 0 F F
constexpr uint32_t kFixed = 0x000014;

// Four inputs in one byte <-> 4-bit value
uint8_t inputsFor(uint8_t value) {
    uint8_t inputs = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        inputs |= static_cast<uint8_t>(((value >> i) & 1u) << (6 - 2 * i));
    }
    return inputs;
}

uint8_t valueOf(uint8_t inputs) {
    uint8_t value = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        value |= static_cast<uint8_t>(((inputs >> (6 - 2 * i)) & 1u) << i);
    }
    return value;
}

}  // namespace

constexpr uint16_t Arc::kPulseUs;

Message Arc::message(char house, uint8_t unit, bool on) {
    Message message;
    message.protocol = ProtocolId::Arc;
    message.address = static_cast<uint32_t>(house - 'A');
    message.unit = unit;
    message.command = on ? Command::On : Command::Off;
    return message;
}

bool Arc::parse(uint32_t code, uint16_t, Message &message) const {
    if ((code & kFixedMask) != kFixed) {
        return false;
    }
    const bool on = code & 1u;
    message = Message();
    message.protocol = ProtocolId::Arc;
    message.address = valueOf(static_cast<uint8_t>(code >> 16));
    message.unit = static_cast<uint8_t>(valueOf(static_cast<uint8_t>(code >> 8)) + 1);
    message.command = on ? Command::On : Command::Off;
    message.rawCommand = on ? 1 : 0;
    return true;
}

Result Arc::validate(const Message &message) const {
    if (message.address > 15 || message.unit < 1 || message.unit > 16 ||
        (message.command != Command::On && message.command != Command::Off)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Arc::encode(const Message &message, PulseSink &sink) const {
    const uint32_t code = (static_cast<uint32_t>(inputsFor(static_cast<uint8_t>(message.address))) << 16) |
                          (static_cast<uint32_t>(inputsFor(static_cast<uint8_t>(message.unit - 1))) << 8) | kFixed |
                          (message.command == Command::On ? 1u : 0u);
    sendCode(sink, code, kPulseUs, repeatCount(message));
}

}  // namespace protocols
}  // namespace rf32
