#include "rf32/protocols/homeeasy_eu.h"

// From RFLink Plugin_015 (HomeEasy EU). Three families of command words (first 4 bits):
//   11xx  HE301 style, group or not: bit 8 = off, bit 7 = group (group words 0x31Cx / 0x32Cx)
//   1011  HE3xx single unit: 0x2D4x off, 0x2E4x on (bit 9 = on)
//   other HE8xx: bits 10..8 below 3 = group; bit 9 = off for a unit, on for a group
//         (0x23Cx off, 0x25Cx on, the examples of Plugin_015)
// Sent: the HE3xx words, which RFLink says the HE8xx receivers accept too.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kPulse = 275;
constexpr uint32_t kZeroGap = 275;
constexpr uint32_t kOneGap = 1375;
constexpr uint32_t kStopGap = 7150;

constexpr uint8_t kBits = 57;
constexpr uint64_t kPreamble = 0x63C;  // 11 bits; the first one is often lost, only 10 are checked
constexpr uint16_t kOff = 0x2D40;
constexpr uint16_t kOn = 0x2E40;
constexpr uint16_t kGroupOff = 0x31C0;
constexpr uint16_t kGroupOn = 0x32C0;

}  // namespace

constexpr uint8_t HomeEasyEu::kDefaultRepeat;

Message HomeEasyEu::message(uint32_t address, uint8_t channel, bool on, bool group) {
    Message message;
    message.protocol = ProtocolId::HomeEasyEu;
    message.address = address;
    message.unit = channel;
    message.command = on ? Command::On : Command::Off;
    message.setGroup(group);
    return message;
}

void HomeEasyEu::reset() {
    bits_ = 0;
    count_ = 0;
    havePrevious_ = false;
}

bool HomeEasyEu::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        if (!within(us, 100, 600)) {
            bits_ = 0;
            count_ = 0;
        }
        return false;
    }
    if (within(us, 100, 700) || within(us, 900, 2200)) {
        bits_ = bits_ << 1 | (us >= 900 ? 1u : 0u);
        if (count_ < 255) {
            ++count_;
        }
        return false;
    }
    // Stop gap ends the frame. Bits before it (noise) are dropped: only the last 57 count.
    const bool complete = us >= 4000 && count_ >= kBits;
    const uint64_t frame = bits_ & ((1ull << kBits) - 1);
    bits_ = 0;
    count_ = 0;
    if (!complete || ((frame >> 46) & 0x3FF) != (kPreamble & 0x3FF)) {
        havePrevious_ = false;
        return false;
    }
    // No checksum: report once two identical frames are received
    const bool confirmed = havePrevious_ && previous_ == frame;
    previous_ = frame;
    havePrevious_ = !confirmed;
    if (!confirmed) {
        return false;
    }

    const uint16_t word = static_cast<uint16_t>(frame & 0x3FFF);
    bool on;
    bool group;
    const bool bit9 = ((word >> 9) & 1u) != 0;
    if ((word >> 12) == 3) {  // HE301
        on = ((word >> 8) & 1u) == 0;
        group = ((word >> 7) & 1u) != 0;
    } else if ((word >> 10) == 0xB) {  // HE3xx single unit
        on = bit9;
        group = false;
    } else {  // HE8xx
        group = ((word >> 8) & 7u) < 3;
        on = bit9 == group;
    }
    message = HomeEasyEu::message(static_cast<uint32_t>(frame >> 14), static_cast<uint8_t>(word & 0x3F), on, group);
    return true;
}

Result HomeEasyEu::validate(const Message &message) const {
    if (message.unit > 63 || (message.command != Command::On && message.command != Command::Off)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void HomeEasyEu::encode(const Message &message, PulseSink &sink) const {
    const bool on = message.command == Command::On;
    const bool group = message.has(field::kGroup) && message.group;
    const uint16_t word = static_cast<uint16_t>((group ? (on ? kGroupOn : kGroupOff) : (on ? kOn : kOff)) |
                                                (message.unit & 0x3F));
    const uint64_t frame = kPreamble << 46 | static_cast<uint64_t>(message.address) << 14 | word;
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        for (int i = kBits - 1; i >= 0; --i) {
            sink.pulse(true, kPulse);
            sink.pulse(false, ((frame >> i) & 1u) ? kOneGap : kZeroGap);
        }
        sink.pulse(true, kPulse);
        sink.pulse(false, kStopGap);
    }
}

}  // namespace protocols
}  // namespace rf32
