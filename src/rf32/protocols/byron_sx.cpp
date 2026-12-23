#include "rf32/protocols/byron_sx.h"

// From RFLink Plugin_072 (Byron SX doorbell): 12 bits, a bit is 1 when its gap is longer than its
// pulse. Timings of the captures: 250 / 550 us, 2825 us between frames.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kShort = 250;
constexpr uint32_t kLong = 550;
constexpr uint32_t kFrameGap = 2825;
constexpr uint32_t kFrameGapMin = 2000;
constexpr uint8_t kBits = 12;

}  // namespace

Message ByronSx::message(uint8_t address, uint8_t sound) {
    Message message;
    message.protocol = ProtocolId::ByronSx;
    message.address = address;
    message.unit = sound;
    message.command = Command::On;
    return message;
}

void ByronSx::reset() {
    state_ = State::Idle;
    count_ = 0;
    bits_ = 0;
    havePrevious_ = false;
}

bool ByronSx::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    const bool frameGap = !pulse.level && within(us, kFrameGapMin, 10000);

    if (state_ == State::End && frameGap) {
        const uint16_t row = bits_;
        state_ = State::Start;  // This gap also starts the next frame
        count_ = 0;
        bits_ = 0;
        const bool confirmed = havePrevious_ && previous_ == row && row != 0;
        previous_ = row;
        havePrevious_ = !confirmed;
        if (confirmed) {
            message = ByronSx::message(static_cast<uint8_t>(row >> 4), static_cast<uint8_t>(row & 0x0F));
            return true;
        }
        return false;
    }
    if (frameGap) {
        if (state_ != State::Idle) {
            havePrevious_ = false;  // Broken frame: do not compare across it
        }
        state_ = State::Start;
        count_ = 0;
        bits_ = 0;
        return false;
    }

    switch (state_) {
    case State::Start:  // Start pulse
        state_ = pulse.level && within(us, 100, 600) ? State::Gap : State::Idle;
        break;
    case State::Gap:
        if (!pulse.level && within(us, 100, 900)) {
            gapUs_ = us;
            state_ = State::Pulse;
        } else {
            state_ = State::Idle;
        }
        break;
    case State::Pulse:
        if (pulse.level && within(us, 100, 900)) {
            bits_ = static_cast<uint16_t>(bits_ << 1 | (gapUs_ > us ? 1u : 0u));
            state_ = ++count_ < kBits ? State::Gap : State::End;
        } else {
            state_ = State::Idle;
        }
        break;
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

Result ByronSx::validate(const Message &message) const {
    if (message.address > 0xFF || message.unit > 0x0F || message.command != Command::On ||
        (message.address == 0 && message.unit == 0)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void ByronSx::encode(const Message &message, PulseSink &sink) const {
    const uint16_t row = static_cast<uint16_t>((message.address & 0xFF) << 4 | (message.unit & 0x0F));
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kShort);
        for (int i = kBits - 1; i >= 0; --i) {
            const bool one = (row >> i) & 1u;
            sink.pulse(false, one ? kLong : kShort);
            sink.pulse(true, one ? kShort : kLong);
        }
        sink.pulse(false, kFrameGap);
    }
}

}  // namespace protocols
}  // namespace rf32
