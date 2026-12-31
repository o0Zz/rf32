#include "rf32/protocols/kambrook.h"

// Written from RFLink Plugin_008 (frame layout, house and button coding, receive threshold), the
// BeyondLogic reverse engineering it cites (as copied by arduinodiy: 280-300 us / 675 us pulses,
// 300 us gaps, 5 copies 9850 us apart) and a raw capture in the RFLink32 plugin (~210 / 600 us
// pulses, ~180 us gaps).

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kPreamble = 0x55;
constexpr uint8_t kTrailer = 0xFF;
constexpr uint32_t kShortUs = 300;
constexpr uint32_t kLongUs = 650;
constexpr uint32_t kGapUs = 9800;

}  // namespace

Message Kambrook::message(uint32_t address, uint8_t unit, bool on) {
    Message message;
    message.protocol = ProtocolId::Kambrook;
    message.address = address;
    message.unit = unit;
    message.command = on ? Command::On : Command::Off;
    return message;
}

void Kambrook::reset() {
    count_ = 0;
    bits_ = 0;
}

bool Kambrook::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        if (within(us, 120, 449)) {
            bits_ <<= 1;
        } else if (within(us, 450, 1000)) {
            bits_ = bits_ << 1 | 1u;
        } else {
            reset();
            return false;
        }
        if (count_ < 64) {
            ++count_;
        }
        return false;
    }
    if (within(us, 100, 550)) {
        return false;
    }
    // A long gap ends a frame (the gap of the last bit is merged into it)
    const bool reported = us >= 3000 && count_ == kBits && finish(message);
    reset();
    return reported;
}

bool Kambrook::finish(Message &message) {
    const uint64_t v = bits_ & 0xFFFFFFFFFFFFull;
    const uint8_t command = static_cast<uint8_t>(v >> 8);
    const uint8_t button = command & 0x0F;
    if ((v >> 40) != kPreamble || (v & 0xFF) != kTrailer || (command >> 4) > 3 || button < 1 || button > 10) {
        return false;
    }
    if (!havePrevious_ || previous_ != v) {
        previous_ = v;
        havePrevious_ = true;
        return false;
    }
    havePrevious_ = false;  // The next copy starts a new pair
    const uint32_t address = static_cast<uint32_t>(command >> 4) << 24 | (static_cast<uint32_t>(v >> 16) & 0xFFFFFF);
    message = Kambrook::message(address, static_cast<uint8_t>((button + 1) / 2), (button & 1) != 0);
    return true;
}

Result Kambrook::validate(const Message &message) const {
    if (message.address > 0x3FFFFFF || message.unit < 1 || message.unit > 5 ||
        (message.command != Command::On && message.command != Command::Off) ||
        (message.has(field::kGroup) && message.group)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Kambrook::encode(const Message &message, PulseSink &sink) const {
    const uint8_t button =
        static_cast<uint8_t>(message.command == Command::On ? 2 * message.unit - 1 : 2 * message.unit);
    const uint8_t command = static_cast<uint8_t>((message.address >> 24 & 0x03) << 4 | button);
    const uint64_t v = static_cast<uint64_t>(kPreamble) << 40 | static_cast<uint64_t>(message.address & 0xFFFFFF) << 16 |
                       static_cast<uint64_t>(command) << 8 | kTrailer;
    const uint8_t repeat = repeatCount(message);
    sink.pulse(false, kGapUs);
    for (uint8_t r = 0; r < repeat; ++r) {
        for (int i = kBits - 1; i >= 0; --i) {
            sink.pulse(true, (v >> i) & 1u ? kLongUs : kShortUs);
            sink.pulse(false, i == 0 ? kGapUs : kShortUs);
        }
    }
}

}  // namespace protocols
}  // namespace rf32
