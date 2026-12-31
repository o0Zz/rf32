#include "rf32/protocols/maverick_et73x.h"

// Written from rtl_433 maverick_et73x.c (layout, preamble, offsets, digest parameters) and the
// lfsr_digest16() of rtl_433 bit_util.c.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kBits = 52;
constexpr uint16_t kPreamble = 0xFA8;
constexpr uint32_t kHalfUs = 250;
constexpr uint32_t kSilenceUs = 1500;
constexpr int kOffset = 532;

uint16_t lfsrDigest16(const uint8_t *message, uint8_t bytes, uint16_t gen, uint16_t key) {
    uint16_t sum = 0;
    for (uint8_t k = 0; k < bytes; ++k) {
        for (int i = 7; i >= 0; --i) {
            if ((message[k] >> i) & 1) {
                sum ^= key;
            }
            key = (key & 1) ? static_cast<uint16_t>((key >> 1) ^ gen) : static_cast<uint16_t>(key >> 1);
        }
    }
    return sum;
}

// Digest of state and probes (bits 12..35 of the message)
uint16_t digestOf(uint32_t data24) {
    const uint8_t bytes[3] = {static_cast<uint8_t>(data24 >> 16), static_cast<uint8_t>(data24 >> 8),
                              static_cast<uint8_t>(data24)};
    return lfsrDigest16(bytes, 3, 0x8810, 0xDD38);
}

}  // namespace

void MaverickEt73x::reset() {
    active_ = false;
    atMid_ = false;
    havePending_ = false;
    broken_ = false;
    count_ = 0;
    bits_ = 0;
}

void MaverickEt73x::addBit(bool bit) {
    if (!havePending_) {
        pending_ = bit;
        havePending_ = true;
        return;
    }
    havePending_ = false;
    if (pending_ == bit || count_ >= kBits) {
        broken_ = true;  // Not a 01 / 10 pair, or too long
        return;
    }
    bits_ = bits_ << 1 | (bit ? 1u : 0u);  // 01 = 1
    ++count_;
}

bool MaverickEt73x::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (!pulse.level && us >= kSilenceUs) {
        const bool reported = active_ && !broken_ && count_ == kBits && !havePending_ && finish(message);
        reset();
        return reported;
    }
    if (!active_) {
        if (pulse.level) {  // First rising edge: the middle of a 0 (its low half is in the silence)
            active_ = true;
            atMid_ = true;
            addBit(false);
        } else {
            return false;
        }
    }
    if (broken_) {
        return false;
    }
    // The edge at the end of this pulse: in the middle of a bit, a falling edge is a 1
    if (within(us, 120, 375)) {
        if (atMid_) {
            atMid_ = false;
        } else {
            atMid_ = true;
            addBit(pulse.level);
        }
    } else if (within(us, 376, 650) && atMid_) {
        addBit(pulse.level);
    } else {
        broken_ = true;
    }
    return false;
}

bool MaverickEt73x::finish(Message &message) {
    const uint64_t v = bits_;
    if ((v >> 40) != kPreamble) {
        return false;
    }
    if (!havePrevious_ || previous_ != v) {
        previous_ = v;
        havePrevious_ = true;
        return false;
    }
    havePrevious_ = false;  // The next messages start a new pair
    const uint32_t data24 = static_cast<uint32_t>(v >> 16) & 0xFFFFFF;
    message = Message();
    message.protocol = ProtocolId::MaverickEt73x;
    message.address = static_cast<uint16_t>(digestOf(data24) ^ static_cast<uint16_t>(v));
    message.rawCommand = static_cast<uint8_t>((v >> 36) & 0x0F);
    message.setTemperature(static_cast<float>(static_cast<int>((v >> 26) & 0x3FF) - kOffset));
    message.setTemperature2(static_cast<float>(static_cast<int>((v >> 16) & 0x3FF) - kOffset));
    return true;
}

Result MaverickEt73x::validate(const Message &message) const {
    if (message.address > 0xFFFF || message.rawCommand > 0x0F || !message.has(field::kTemperature) ||
        !message.has(field::kTemperature2) || message.temperature < -kOffset || message.temperature > 1023 - kOffset ||
        message.temperature2 < -kOffset || message.temperature2 > 1023 - kOffset) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void MaverickEt73x::encode(const Message &message, PulseSink &sink) const {
    const uint32_t t1 = static_cast<uint32_t>(static_cast<int>(message.temperature + (message.temperature < 0 ? -0.5f : 0.5f)) + kOffset);
    const uint32_t t2 = static_cast<uint32_t>(static_cast<int>(message.temperature2 + (message.temperature2 < 0 ? -0.5f : 0.5f)) + kOffset);
    const uint32_t data24 = static_cast<uint32_t>(message.rawCommand & 0x0F) << 20 | (t1 & 0x3FF) << 10 | (t2 & 0x3FF);
    const uint16_t digest = static_cast<uint16_t>(digestOf(data24) ^ static_cast<uint16_t>(message.address));
    const uint64_t v = static_cast<uint64_t>(kPreamble) << 40 | static_cast<uint64_t>(data24) << 16 | digest;

    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        for (int i = 0; i < 8; ++i) {  // Carrier pulses
            sink.pulse(true, 230);
            sink.pulse(false, 4770);
        }
        // 52 bits -> 104 bits (1 = 01, 0 = 10) -> 208 halves (1 = high low, 0 = low high)
        bool level = false;  // The first half (low) is in the gap
        uint32_t run = 0;
        for (int i = kBits - 1; i >= 0; --i) {
            const bool bit = (v >> i) & 1u;
            const bool pair[2] = {!bit, bit};
            for (bool b : pair) {
                const bool halves[2] = {b, !b};
                for (bool h : halves) {
                    if (h == level) {
                        run += kHalfUs;
                    } else {
                        if (run) {
                            sink.pulse(level, run);
                        }
                        level = h;
                        run = kHalfUs;
                    }
                }
            }
        }
        if (level) {
            sink.pulse(true, run);
            run = 0;
        }
        sink.pulse(false, run + 5000);
    }
}

}  // namespace protocols
}  // namespace rf32
