#include "rf32/protocols/select_plus.h"

// From RFLink Plugin_070 (Select Plus) and rtl_433 quhwa.c. Captures show T = 225..364 us and
// 500..600 us: a bit is 1 when its gap is longer than its pulse, whatever the speed.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kT = 364;
constexpr uint8_t kBits = 17;
constexpr uint32_t kPartMin = 150;
constexpr uint32_t kPartMax = 2500;
constexpr uint32_t kFrameGapMin = 3000;
constexpr uint32_t kFrameGapMax = 15000;

}  // namespace

Message SelectPlus::message(uint16_t address) {
    Message message;
    message.protocol = ProtocolId::SelectPlus;
    message.address = address;
    message.command = Command::On;
    return message;
}

void SelectPlus::reset() {
    state_ = State::Idle;
    count_ = 0;
    bits_ = 0;
    havePrevious_ = false;
}

bool SelectPlus::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    const bool frameGap = !pulse.level && within(us, kFrameGapMin, kFrameGapMax);

    if (state_ == State::End && frameGap) {
        const uint32_t row = bits_;
        state_ = State::Sync;  // This gap also starts the next frame
        count_ = 0;
        bits_ = 0;
        const bool valid = (row & 0x0F) == 0 && (row >> 4) != 0;
        const bool confirmed = valid && havePrevious_ && previous_ == row;
        previous_ = row;
        havePrevious_ = valid && !confirmed;
        if (confirmed) {
            message = SelectPlus::message(static_cast<uint16_t>(row >> 4));
            return true;
        }
        return false;
    }
    if (frameGap || (!pulse.level && us > kFrameGapMax)) {
        if (state_ != State::Idle || us > kFrameGapMax) {
            havePrevious_ = false;  // Broken frame or silence: do not compare across it
        }
        state_ = State::Sync;
        count_ = 0;
        bits_ = 0;
        return false;
    }

    switch (state_) {
    case State::Sync:  // Long sync pulse
        state_ = pulse.level && within(us, 600, kPartMax) ? State::Gap : State::Idle;
        break;
    case State::Gap:
        if (!pulse.level && within(us, kPartMin, kPartMax)) {
            gapUs_ = us;
            state_ = State::Pulse;
        } else {
            state_ = State::Idle;
        }
        break;
    case State::Pulse: {
        const uint32_t shorter = us < gapUs_ ? us : gapUs_;
        const uint32_t longer = us < gapUs_ ? gapUs_ : us;
        if (pulse.level && within(us, kPartMin, kPartMax) && longer >= 2 * shorter) {
            bits_ = bits_ << 1 | (gapUs_ > us ? 1u : 0u);
            state_ = ++count_ < kBits ? State::Gap : State::End;
        } else {
            state_ = State::Idle;
        }
        break;
    }
    case State::Idle:
    case State::End:  // Not followed by a frame gap
        state_ = State::Idle;
        break;
    }
    if (state_ == State::Idle) {
        havePrevious_ = false;
    }
    return false;
}

Result SelectPlus::validate(const Message &message) const {
    if (message.address < 1 || message.address > 0x1FFF || message.command != Command::On) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void SelectPlus::encode(const Message &message, PulseSink &sink) const {
    const uint32_t row = (message.address & 0x1FFF) << 4;
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, 3 * kT);
        for (int i = kBits - 1; i >= 0; --i) {
            const bool one = (row >> i) & 1u;
            sink.pulse(false, one ? 3 * kT : kT);
            sink.pulse(true, one ? kT : 3 * kT);
        }
        sink.pulse(false, 16 * kT);
    }
}

}  // namespace protocols
}  // namespace rf32
