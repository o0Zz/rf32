#include "rf32/protocols/livolo.h"

// From the Livolo Arduino library (Sergey Chernov), LivoloTx and a real VL-RMT02 remote
// (150 / 300 / 500 us). Receive windows from LivoloReadRF433: short 90..220 us, long 220..415 us,
// start pulse longer. Every real code has an odd number of 1 bits: a frame ends low, and the next
// start pulse stays a separate pulse.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kStart = 500;
constexpr uint32_t kShort = 150;
constexpr uint32_t kLong = 300;
constexpr uint8_t kBits = 23;
constexpr uint8_t kButtons[10] = {0, 96, 120, 24, 80, 48, 108, 12, 72, 40};

}  // namespace

constexpr uint8_t Livolo::kAllOff;

Message Livolo::message(uint16_t remote, uint8_t button) {
    Message message;
    message.protocol = ProtocolId::Livolo;
    message.address = remote;
    message.unit = button;
    message.command = Command::Toggle;
    message.rawCommand = button >= 1 && button <= sizeof(kButtons) ? kButtons[button - 1] : 0;
    return message;
}

void Livolo::reset() {
    started_ = false;
    halfZero_ = false;
    count_ = 0;
    bits_ = 0;
    havePrevious_ = false;
}

bool Livolo::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level && within(us, 415, 700)) {
        started_ = true;
        halfZero_ = false;
        count_ = 0;
        bits_ = 0;
        return false;
    }
    if (!started_) {
        return false;
    }
    if (within(us, 90, 219)) {
        if (!halfZero_) {
            halfZero_ = true;
            return false;
        }
        halfZero_ = false;
        bits_ <<= 1;
    } else if (within(us, 220, 414) && !halfZero_) {
        bits_ = bits_ << 1 | 1u;
    } else {
        reset();
        return false;
    }
    if (++count_ < kBits) {
        return false;
    }
    started_ = false;
    const uint32_t code = bits_;
    const bool confirmed = havePrevious_ && previous_ == code;
    previous_ = code;
    havePrevious_ = !confirmed;
    if (!confirmed) {
        return false;
    }
    const uint8_t key = code & 0x7F;
    message = Message();
    message.protocol = ProtocolId::Livolo;
    message.address = code >> 7;
    message.rawCommand = key;
    message.command = Command::Raw;
    if (key == kAllOff) {
        message.command = Command::Off;
        return true;
    }
    for (uint8_t i = 0; i < sizeof(kButtons); ++i) {
        if (kButtons[i] == key) {
            message.command = Command::Toggle;
            message.unit = static_cast<uint8_t>(i + 1);
        }
    }
    return true;
}

Result Livolo::validate(const Message &message) const {
    const bool ok = message.address <= 0xFFFF &&
                    ((message.command == Command::Toggle && message.unit >= 1 && message.unit <= 10) ||
                     message.command == Command::Off ||
                     (message.command == Command::Raw && message.rawCommand <= 0x7F));
    return ok ? kSuccess : kInvalidParameters;
}

void Livolo::encode(const Message &message, PulseSink &sink) const {
    uint8_t key = message.rawCommand & 0x7F;
    if (message.command == Command::Toggle) {
        key = kButtons[message.unit - 1];
    } else if (message.command == Command::Off) {
        key = kAllOff;
    }
    const uint32_t code = (message.address & 0xFFFF) << 7 | key;
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kStart);
        bool level = false;
        for (int i = kBits - 1; i >= 0; --i) {
            if ((code >> i) & 1u) {
                sink.pulse(level, kLong);
                level = !level;
            } else {
                sink.pulse(level, kShort);
                sink.pulse(!level, kShort);
            }
        }
        if (!level) {  // Even number of 1 bits: the frame ends high, separate it from the next start
            sink.pulse(false, kLong);
        }
    }
    sink.pulse(false, 10000);
}

}  // namespace protocols
}  // namespace rf32
