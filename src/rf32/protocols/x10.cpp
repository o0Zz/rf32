#include "rf32/protocols/x10.h"

// From rtl_433 x10_rf.c: bit order, house code bits, unit bits, constant bits; the gap of a 1 is
// the long one (pulse position decoder of rtl_433). Each message is sent 5 times, 40 ms apart.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kHeaderPulse = 9000;
constexpr uint32_t kHeaderGap = 4500;
constexpr uint32_t kPulse = 562;
constexpr uint32_t kZeroGap = 562;
constexpr uint32_t kOneGap = 1687;
constexpr uint32_t kMessageGap = 40000;

constexpr uint8_t kAllOff = 0x80;
constexpr uint8_t kAllOn = 0x90;

// House code bits (byte 1, bits 7..4) of A..P
constexpr uint8_t kHouseBits[16] = {0x6, 0x7, 0x4, 0x5, 0x8, 0x9, 0xA, 0xB, 0xE, 0xF, 0xC, 0xD, 0x0, 0x1, 0x2, 0x3};

uint8_t houseFor(uint8_t bits) {
    for (uint8_t i = 0; i < 16; ++i) {
        if (kHouseBits[i] == bits) {
            return i;
        }
    }
    return 0;  // Not reached: the table holds every 4-bit value
}

}  // namespace

constexpr uint8_t X10::kBright;
constexpr uint8_t X10::kDim;

Message X10::message(char house, uint8_t unit, bool on) {
    Message message;
    message.protocol = ProtocolId::X10;
    message.address = static_cast<uint32_t>(house - 'A');
    message.unit = unit;
    message.command = on ? Command::On : Command::Off;
    return message;
}

void X10::reset() {
    state_ = State::Idle;
    bits_ = 0;
    count_ = 0;
}

bool X10::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level && within(us, 7000, 11000)) {
        state_ = State::Header;
        return false;
    }
    switch (state_) {
    case State::Idle:
        return false;
    case State::Header:
        if (pulse.level || !within(us, 3500, 5500)) {
            reset();
            return false;
        }
        state_ = State::Gap;  // Next: a bit pulse
        bits_ = 0;
        count_ = 0;
        return false;
    case State::Gap:
        if (!pulse.level || !within(us, 300, 900)) {
            reset();
            return false;
        }
        state_ = State::Bits;  // Next: the gap of the bit
        return false;
    case State::Bits:
        break;
    }
    if (pulse.level) {
        reset();
        return false;
    }
    if (within(us, 200, 1000)) {
        bits_ <<= 1;
    } else if (within(us, 1300, 2200)) {
        bits_ = bits_ << 1 | 1u;
    } else {
        reset();
        return false;
    }
    state_ = State::Gap;
    if (++count_ < 32) {
        return false;
    }

    const uint32_t code = bits_;
    reset();
    const uint8_t b0 = static_cast<uint8_t>(code >> 24);
    const uint8_t b1 = static_cast<uint8_t>(code >> 16);
    const uint8_t b2 = static_cast<uint8_t>(code >> 8);
    const uint8_t b3 = static_cast<uint8_t>(code);
    if ((b0 ^ b1) != 0xFF || (b2 ^ b3) != 0xFF || (b0 & 0x0B) != 0 || (b2 & 0x07) != 0) {
        return false;
    }
    message = Message();
    message.protocol = ProtocolId::X10;
    message.address = houseFor(b0 >> 4);
    if (b2 & 0x80) {
        switch (b2) {
        case kAllOff: message.command = Command::Off; message.setGroup(true); break;
        case kAllOn: message.command = Command::On; message.setGroup(true); break;
        case kBright:
        case kDim:
            message.command = Command::Raw;
            message.rawCommand = b2;
            break;
        default: return false;
        }
        return true;
    }
    message.unit = static_cast<uint8_t>(((b0 & 0x04) << 1 | (b2 & 0x40) >> 4 | (b2 & 0x08) >> 2 | (b2 & 0x10) >> 4) + 1);
    message.command = (b2 & 0x20) ? Command::Off : Command::On;
    return true;
}

Result X10::validate(const Message &message) const {
    if (message.address > 15) {
        return kInvalidParameters;
    }
    if (message.command == Command::Raw) {
        return message.rawCommand == kBright || message.rawCommand == kDim ? kSuccess : kInvalidParameters;
    }
    const bool group = message.has(field::kGroup) && message.group;
    if ((message.command != Command::On && message.command != Command::Off) ||
        (!group && (message.unit < 1 || message.unit > 16))) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void X10::encode(const Message &message, PulseSink &sink) const {
    uint8_t b0 = static_cast<uint8_t>(kHouseBits[message.address & 0x0F] << 4);
    uint8_t b2;
    if (message.command == Command::Raw) {
        b2 = message.rawCommand;
    } else if (message.has(field::kGroup) && message.group) {
        b2 = message.command == Command::On ? kAllOn : kAllOff;
    } else {
        const uint8_t unit = static_cast<uint8_t>(message.unit - 1);
        b0 = static_cast<uint8_t>(b0 | (unit & 0x08) >> 1);
        b2 = static_cast<uint8_t>((unit & 0x04) << 4 | (unit & 0x01) << 4 | (unit & 0x02) << 2 |
                                  (message.command == Command::Off ? 0x20 : 0x00));
    }
    const uint32_t code = static_cast<uint32_t>(b0) << 24 | static_cast<uint32_t>(b0 ^ 0xFF) << 16 |
                          static_cast<uint32_t>(b2) << 8 | (b2 ^ 0xFFu);
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kHeaderPulse);
        sink.pulse(false, kHeaderGap);
        for (int i = 31; i >= 0; --i) {
            sink.pulse(true, kPulse);
            sink.pulse(false, ((code >> i) & 1u) ? kOneGap : kZeroGap);
        }
        sink.pulse(true, kPulse);
        sink.pulse(false, kMessageGap);
    }
}

}  // namespace protocols
}  // namespace rf32
