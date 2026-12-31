#include "rf32/protocols/wt450.h"

// Frame layout, coding, parity and value ranges from rtl_433 wt450.c and its protocol description:
//   xxxx ssss | ccxx bhhh | hhhh tttt | tttt ffff | qqpp
//   x constant (1100, then 11), s house code, c channel - 1, b battery low, h humidity,
//   t temperature + 50, f sixteenths, q sequence, p parity

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kBits = 36;
constexpr uint32_t kHalfUs = 976;
constexpr uint32_t kBitUs = 1952;
constexpr uint32_t kGapUs = 20000;  // Between copies (an idle line between readings)
constexpr uint32_t kSilenceUs = 3000;

uint8_t parity(uint64_t code) {
    uint8_t x = 0;
    for (int shift = 0; shift < 40; shift += 8) {
        x ^= static_cast<uint8_t>((code << 4) >> shift);  // The 36 bits left aligned on 5 bytes
    }
    x = static_cast<uint8_t>((x >> 4) ^ (x & 0x0F));
    return static_cast<uint8_t>((x >> 2) ^ (x & 0x03));
}

}  // namespace

void Wt450::reset() {
    ready_ = false;
    halfBit_ = false;
    count_ = 0;
    bits_ = 0;
}

bool Wt450::addBit(bool bit) {
    if (count_ >= kBits) {
        reset();
        return false;
    }
    bits_ = bits_ << 1 | (bit ? 1u : 0u);
    ++count_;
    return true;
}

bool Wt450::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (!pulse.level && us >= kSilenceUs) {
        bool complete = false;
        if (ready_) {
            // The last bit may end low: its low part is in the silence
            if (count_ == kBits - 1) {
                complete = addBit(halfBit_);
            } else {
                complete = count_ == kBits && !halfBit_;
            }
        }
        const bool reported = complete && finish(message);
        reset();
        ready_ = true;
        return reported;
    }
    if (!ready_) {
        return false;
    }
    if (count_ == 0 && !halfBit_ && !pulse.level) {
        reset();  // A frame starts high
        return false;
    }
    if (within(us, 600, 1400)) {
        if (halfBit_) {
            halfBit_ = false;
            if (!addBit(true)) {
                return false;
            }
        } else {
            halfBit_ = true;
        }
    } else if (within(us, 1500, 2500) && !halfBit_) {
        if (!addBit(false)) {
            return false;
        }
    } else {
        reset();
    }
    return false;
}

bool Wt450::finish(Message &message) {
    // 36 bits: bytes 0..3 then the high nibble of byte 4 (sequence, parity)
    const uint64_t code = bits_;
    const uint8_t b0 = static_cast<uint8_t>(code >> 28);
    const uint8_t b1 = static_cast<uint8_t>(code >> 20);
    const uint8_t b2 = static_cast<uint8_t>(code >> 12);
    const uint8_t b3 = static_cast<uint8_t>(code >> 4);
    if ((b0 >> 4) != 0x0C || parity(code) != 0) {
        return false;
    }
    const uint32_t frame = static_cast<uint32_t>(code >> 4);  // Without sequence and parity
    if (!havePrevious_ || previous_ != frame) {
        previous_ = frame;
        havePrevious_ = true;
        return false;
    }
    havePrevious_ = false;  // The next copy starts a new pair
    message = Message();
    message.protocol = ProtocolId::Wt450;
    message.address = b0 & 0x0F;
    message.unit = static_cast<uint8_t>((b1 >> 6) + 1);
    message.setBatteryLow(b1 & 0x08);
    message.setHumidity(static_cast<float>((b1 & 0x07) << 4 | b2 >> 4));
    message.setTemperature(static_cast<float>(static_cast<uint8_t>(b2 << 4 | b3 >> 4)) - 50.0f +
                           static_cast<float>(b3 & 0x0F) / 16.0f);
    return message.humidity <= 100.0f && message.temperature >= -35.0f && message.temperature <= 75.0f;
}

Result Wt450::validate(const Message &message) const {
    if (message.address > 0x0F || message.unit < 1 || message.unit > 4 || !message.has(field::kTemperature) ||
        message.temperature < -35.0f || message.temperature > 75.0f || message.has(field::kRain) ||
        message.has(field::kWind) ||
        (message.has(field::kHumidity) && (message.humidity < 0.0f || message.humidity > 100.0f))) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Wt450::encode(const Message &message, PulseSink &sink) const {
    const uint32_t sixteenths = static_cast<uint32_t>((message.temperature + 50.0f) * 16.0f + 0.5f);
    const uint8_t humidity =
        message.has(field::kHumidity) ? static_cast<uint8_t>(message.humidity + 0.5f) : static_cast<uint8_t>(0);
    const bool batteryLow = message.has(field::kBattery) && message.batteryLow;
    const uint8_t repeat = repeatCount(message);
    sink.pulse(false, kGapUs);
    for (uint8_t r = 0; r < repeat; ++r) {
        const uint8_t b0 = static_cast<uint8_t>(0xC0 | (message.address & 0x0F));
        const uint8_t b1 = static_cast<uint8_t>(((message.unit - 1) & 0x03) << 6 | 0x30 | (batteryLow ? 0x08 : 0) |
                                                ((humidity >> 4) & 0x07));
        const uint8_t b2 = static_cast<uint8_t>((humidity & 0x0F) << 4 | ((sixteenths >> 8) & 0x0F));
        const uint8_t b3 = static_cast<uint8_t>(sixteenths & 0xFF);
        uint64_t code = static_cast<uint64_t>(b0) << 28 | static_cast<uint64_t>(b1) << 20 |
                        static_cast<uint64_t>(b2) << 12 | static_cast<uint64_t>(b3) << 4 | (r & 0x03u) << 2;
        code |= parity(code);  // Parity bits: the folded XOR becomes 0
        bool level = true;
        for (int i = kBits - 1; i >= 0; --i) {
            if ((code >> i) & 1u) {
                sink.pulse(level, kHalfUs);
                sink.pulse(!level, kHalfUs);
            } else {
                sink.pulse(level, kBitUs);
                level = !level;
            }
        }
        sink.pulse(false, kGapUs);
    }
}

}  // namespace protocols
}  // namespace rf32
