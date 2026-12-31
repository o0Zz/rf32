#include "rf32/protocols/energenie_ener002.h"

// Command bits and timings from the Energenie ENER314 documentation as used by pyenergenie
// (encoder.py): 4800 bit/s chips, a bit is 4 chips (1000 or 1110), sync 1 chip high + 31 low.

namespace rf32 {
namespace protocols {

namespace {

// Command bits of socket 1..4 and all (index 0), off then on
constexpr uint8_t kCodes[5][2] = {{0xC, 0xD}, {0xE, 0xF}, {0x6, 0x7}, {0xA, 0xB}, {0x2, 0x3}};

}  // namespace

constexpr uint16_t EnergenieEner002::kPulseUs;
constexpr uint32_t EnergenieEner002::kHouseBase;

Message EnergenieEner002::message(uint32_t address, uint8_t socket, bool on) {
    Message message;
    message.protocol = ProtocolId::EnergenieEner002;
    message.address = address;
    message.unit = socket;
    message.command = on ? Command::On : Command::Off;
    if (socket == 0) {
        message.setGroup(true);
    }
    return message;
}

uint8_t EnergenieEner002::commandCode(const Message &message) {
    if (message.command != Command::On && message.command != Command::Off) {
        return 0xFF;
    }
    const bool group = message.has(field::kGroup) && message.group;
    const uint8_t socket = group ? 0 : message.unit;
    if ((!group && socket < 1) || socket > 4) {
        return 0xFF;
    }
    return kCodes[socket][message.command == Command::On ? 1 : 0];
}

bool EnergenieEner002::parse(uint32_t code, uint16_t pulseUs, Message &message) const {
    if (!within(pulseUs, 170, 250)) {
        return false;  // Leave the other EV1527 remotes to Pt2262
    }
    const uint8_t command = static_cast<uint8_t>(code & 0x0F);
    for (uint8_t socket = 0; socket < 5; ++socket) {
        for (uint8_t on = 0; on < 2; ++on) {
            if (kCodes[socket][on] == command) {
                message = EnergenieEner002::message(code >> 4, socket, on != 0);
                return true;
            }
        }
    }
    return false;
}

Result EnergenieEner002::validate(const Message &message) const {
    return message.address <= 0xFFFFF && commandCode(message) != 0xFF ? kSuccess : kInvalidParameters;
}

void EnergenieEner002::encode(const Message &message, PulseSink &sink) const {
    sendCode(sink, message.address << 4 | commandCode(message), kPulseUs, repeatCount(message));
}

}  // namespace protocols
}  // namespace rf32
