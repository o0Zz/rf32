#include "rf32/protocols/pt2262.h"

// On air, T = 120..650 us depending on the remote:
//   bit 0   high T,  low 3T
//   bit 1   high 3T, low T
//   gap     high T,  low 31T      between the rows (before the first one on EV1527)
// The sum high + low is always 4T, even when the receiver stretches the pulses: it gives T.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kBits = 24;
constexpr uint32_t kMinGap = 3000;  // Longer than any bit
constexpr uint32_t kMinPart = 80;
constexpr uint16_t kMinPulse = 120;
constexpr uint16_t kMaxPulse = 650;

}  // namespace

constexpr uint8_t Pt2262::kDefaultRepeat;
constexpr uint16_t Pt2262::kDefaultPulseUs;

Message Pt2262::message(uint32_t code, uint16_t pulseUs) {
    Message message;
    message.protocol = ProtocolId::Pt2262;
    message.address = code >> 4;
    message.command = Command::Raw;
    message.rawCommand = code & 0x0F;
    message.setPulse(pulseUs);
    return message;
}

uint32_t Pt2262::codeFor(const Message &message) {
    return (message.address << 4) | message.rawCommand;
}

void Pt2262::startRow(bool started) {
    started_ = started;
    count_ = 0;
    highUs_ = 0;
    totalUs_ = 0;
    code_ = 0;
}

void Pt2262::reset() {
    startRow(false);
    havePrevious_ = false;
}

bool Pt2262::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        highUs_ = us;
        return false;
    }

    if (us >= kMinGap) {
        // End of a row: short pulse, then a gap of 8 bit periods (5 accepted)
        const uint32_t period = totalUs_ / kBits;
        const bool complete = count_ == kBits && highUs_ < period / 2 && us >= 5 * period;
        const uint32_t code = code_;
        startRow(true);
        const bool confirmed = complete && havePrevious_ && previous_ == code;
        previous_ = code;
        havePrevious_ = complete && !confirmed;  // Report once per pair of identical rows
        return confirmed && parse(code, static_cast<uint16_t>(period / 4), message);
    }
    if (!started_) {
        return false;
    }

    const uint32_t period = highUs_ + us;
    if (count_ == 0) {
        firstPeriodUs_ = period;
    }
    const uint32_t shorter = highUs_ < us ? highUs_ : us;
    const uint32_t longer = period - shorter;
    if (count_ >= kBits || !within(firstPeriodUs_, 4 * kMinPulse, 4 * kMaxPulse) ||
        !within(period, firstPeriodUs_ * 3 / 4, firstPeriodUs_ * 5 / 4) || shorter < kMinPart ||
        2 * longer < 3 * shorter) {
        reset();
        return false;
    }
    code_ = (code_ << 1) | (highUs_ > us ? 1u : 0u);
    totalUs_ += period;
    ++count_;
    highUs_ = 0;
    return false;
}

bool Pt2262::parse(uint32_t code, uint16_t pulseUs, Message &message) const {
    message = Pt2262::message(code, pulseUs);
    return true;
}

Result Pt2262::validate(const Message &message) const {
    if (message.address > 0xFFFFF || message.command != Command::Raw || message.rawCommand > 0x0F ||
        (message.has(field::kPulse) && !within(message.pulseUs, kMinPulse, kMaxPulse))) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Pt2262::encode(const Message &message, PulseSink &sink) const {
    sendCode(sink, codeFor(message), message.has(field::kPulse) ? message.pulseUs : kDefaultPulseUs,
             repeatCount(message));
}

char Pt2262::symbolAt(uint32_t code, uint8_t index) {
    switch ((code >> (22 - 2 * index)) & 3u) {
    case 0: return '0';
    case 1: return 'F';
    case 3: return '1';
    default: return '?';
    }
}

uint32_t Pt2262::withSymbol(uint32_t code, uint8_t index, char symbol) {
    const uint8_t shift = static_cast<uint8_t>(22 - 2 * index);
    const uint32_t bits = symbol == '1' ? 3u : symbol == 'F' ? 1u : 0u;
    return (code & ~(3ul << shift)) | (bits << shift);
}

uint32_t Pt2262::codeOf(const char *symbols) {
    uint32_t code = 0;
    for (uint8_t i = 0; i < 12 && symbols[i]; ++i) {
        code = withSymbol(code, i, symbols[i]);
    }
    return code;
}

int Pt2262::selectedSymbol(uint32_t code, uint8_t first, uint8_t count) {
    int found = -1;
    for (uint8_t i = 0; i < count; ++i) {
        const char symbol = symbolAt(code, static_cast<uint8_t>(first + i));
        if (symbol == '0' && found < 0) {
            found = i;
        } else if (symbol != 'F') {
            return -1;
        }
    }
    return found;
}

void Pt2262::sendCode(PulseSink &sink, uint32_t code, uint32_t pulseUs, uint8_t repeat) {
    for (uint8_t r = 0; r < repeat; ++r) {
        for (int i = kBits - 1; i >= 0; --i) {
            const bool bit = (code >> i) & 1u;
            sink.pulse(true, bit ? 3 * pulseUs : pulseUs);
            sink.pulse(false, bit ? pulseUs : 3 * pulseUs);
        }
        sink.pulse(true, pulseUs);
        sink.pulse(false, 31 * pulseUs);
    }
}

}  // namespace protocols
}  // namespace rf32
