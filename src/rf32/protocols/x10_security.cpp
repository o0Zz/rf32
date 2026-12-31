#include "rf32/protocols/x10_security.h"

// Frame layout, checks and event codes from rtl_433 x10_sec.c. Pulse timings as X10 lighting
// (rtl_433 x10_rf.c), the same transmitters chip.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kBits = 41;
constexpr uint8_t kBatteryLow = 0x01;

}  // namespace

constexpr uint8_t X10Security::kTamper;
constexpr uint8_t X10Security::kNoDelay;

void X10Security::reset() {
    state_ = State::Idle;
    bits_ = 0;
    count_ = 0;
}

bool X10Security::isSensorEvent(uint8_t event, bool &motion) {
    switch (event & ~(kTamper | kNoDelay)) {
        case 0x00:  // Door open
        case 0x80:  // Door closed
            motion = false;
            return true;
        case 0x08:  // Motion (0x0C 0x4C with the delay bit)
        case 0x88:  // Ready, no motion (0x8C 0xCC)
            motion = true;
            return (event & kNoDelay) != 0;  // 0x08 / 0x48 / 0x88 / 0xC8 are remote codes (0x88 KR15 panic)
        default:
            return false;
    }
}

bool X10Security::decode(const Pulse &pulse, Message &message) {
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
    if (++count_ < kBits) {
        return false;
    }

    const uint64_t code = bits_;
    reset();
    uint8_t ones = 0;
    for (uint64_t v = code; v; v &= v - 1) {
        ++ones;
    }
    const uint8_t b0 = static_cast<uint8_t>(code >> 33);
    const uint8_t b1 = static_cast<uint8_t>(code >> 25);
    const uint8_t b2 = static_cast<uint8_t>(code >> 17);
    const uint8_t b3 = static_cast<uint8_t>(code >> 9);
    const uint8_t b4 = static_cast<uint8_t>(code >> 1);
    if ((b0 ^ b1) != 0x0F || (b2 ^ b3) != 0xFF || (ones & 1) != 0) {
        return false;
    }
    message = Message();
    message.protocol = ProtocolId::X10Security;
    message.address = static_cast<uint32_t>(b0) << 8 | b4;
    message.rawCommand = static_cast<uint8_t>(b2 & ~kBatteryLow);
    message.setBatteryLow(b2 & kBatteryLow);
    bool motion;
    if (isSensorEvent(message.rawCommand, motion)) {
        message.command = (message.rawCommand & 0x80) ? Command::Off : Command::On;
    } else {
        message.command = Command::Raw;
    }
    return true;
}

}  // namespace protocols
}  // namespace rf32
