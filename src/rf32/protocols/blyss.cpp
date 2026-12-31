#include "rf32/protocols/blyss.h"

// Timings, frame layout, channel and status values, rolling code list from SkyWodd's Blyss reverse
// engineering (arduino_blyss_hack: spoofer, sniffer, captures of a real remote) and RFLink
// Plugin_006 (status 2 / 3 = all on / off). Decoded from the gap lengths: the receivers distort
// the pulses more.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kFootprint = 0xFE;
constexpr uint8_t kRolling[5] = {0x98, 0xDA, 0x1E, 0xE6, 0x67};
constexpr uint8_t kChannels[6] = {0, 8, 4, 2, 1, 3};  // Channel nibble of all, 1..5
constexpr uint32_t kHeaderUs = 2400;
constexpr uint32_t kShortUs = 400;
constexpr uint32_t kLongUs = 800;
constexpr uint32_t kGapUs = 24000;

}  // namespace

uint8_t Blyss::rollingCode(uint8_t index) {
    return kRolling[index % 5];
}

uint8_t Blyss::rollingIndex(uint8_t code) {
    for (uint8_t i = 0; i < 5; ++i) {
        if (kRolling[i] == code) {
            return i;
        }
    }
    return 0xFF;
}

Message Blyss::message(uint32_t address, uint8_t unit, bool on) {
    Message message;
    message.protocol = ProtocolId::Blyss;
    message.address = address;
    message.unit = unit;
    message.command = on ? Command::On : Command::Off;
    if (unit == 0) {
        message.setGroup(true);
    }
    return message;
}

void Blyss::reset() {
    active_ = false;
    count_ = 0;
    bits_ = 0;
}

bool Blyss::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        if (within(us, 1900, 3000)) {
            reset();
            active_ = true;  // Header
        } else if (active_ && !within(us, 100, 1300)) {
            reset();
        }
        return false;
    }
    if (!active_) {
        return false;
    }
    if (within(us, 150, 599)) {
        bits_ = bits_ << 1 | 1u;
    } else if (within(us, 600, 1200)) {
        bits_ <<= 1;
    } else {
        reset();
        return false;
    }
    if (++count_ < kBits) {
        return false;
    }
    const bool reported = finish(message);
    reset();
    return reported;
}

bool Blyss::finish(Message &message) {
    const uint64_t v = bits_;
    const uint8_t channel = static_cast<uint8_t>((v >> 20) & 0x0F);
    const uint8_t status = static_cast<uint8_t>((v >> 16) & 0x0F);
    const uint8_t rolling = static_cast<uint8_t>(v >> 8);
    uint8_t unit = 0;
    while (unit < 6 && kChannels[unit] != channel) {
        ++unit;
    }
    if ((v >> 44) != kFootprint || unit == 6 || status > 3 || rollingIndex(rolling) == 0xFF) {
        return false;
    }
    if (!havePrevious_ || previous_ != v) {
        previous_ = v;
        havePrevious_ = true;
        return false;
    }
    havePrevious_ = false;  // The next copy starts a new pair
    const bool group = unit == 0 || status >= 2;
    message = Blyss::message(static_cast<uint32_t>(v >> 24) & 0xFFFFF, group ? 0 : unit, (status & 1) == 0);
    message.setRollingCode(static_cast<uint16_t>(v & 0xFFFF));
    return true;
}

Result Blyss::prepare(Message &message) {
    if (!message.has(field::kRollingCode)) {
        message.setRollingCode(static_cast<uint16_t>(kRolling[nextRolling_] << 8 | nextToken_));
        nextRolling_ = static_cast<uint8_t>((nextRolling_ + 1) % 5);
        nextToken_ = static_cast<uint8_t>(nextToken_ + 10);
    }
    return kSuccess;
}

Result Blyss::validate(const Message &message) const {
    const bool group = message.has(field::kGroup) && message.group;
    if (message.address > 0xFFFFF || (message.command != Command::On && message.command != Command::Off) ||
        (!group && (message.unit < 1 || message.unit > 5)) ||
        (message.has(field::kRollingCode) && rollingIndex(static_cast<uint8_t>(message.rollingCode >> 8)) == 0xFF)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Blyss::encode(const Message &message, PulseSink &sink) const {
    const bool group = message.has(field::kGroup) && message.group;
    const bool on = message.command == Command::On;
    const uint8_t status = static_cast<uint8_t>((group ? 2 : 0) | (on ? 0 : 1));
    const uint16_t rolling =
        message.has(field::kRollingCode) ? message.rollingCode : static_cast<uint16_t>(kRolling[0] << 8 | 0x7D);
    const uint64_t v = static_cast<uint64_t>(kFootprint) << 44 | static_cast<uint64_t>(message.address & 0xFFFFF) << 24 |
                       static_cast<uint64_t>(kChannels[group ? 0 : message.unit]) << 20 |
                       static_cast<uint64_t>(status) << 16 | rolling;
    const uint8_t repeat = repeatCount(message);
    sink.pulse(false, kGapUs);
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kHeaderUs);
        for (int i = kBits - 1; i >= 0; --i) {
            const bool bit = (v >> i) & 1u;
            sink.pulse(false, bit ? kShortUs : kLongUs);
            sink.pulse(true, bit ? kLongUs : kShortUs);
        }
        sink.pulse(false, kGapUs);
    }
}

}  // namespace protocols
}  // namespace rf32
