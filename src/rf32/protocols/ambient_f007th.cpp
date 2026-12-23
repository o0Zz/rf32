#include "rf32/protocols/ambient_f007th.h"

#include "rf32/protocols/pulse_coding.h"

// From rtl_433 ambient_weather.c; timings measured on the rtl_433_tests captures (high halves
// about 450 us, low halves about 520 us). The end of the preamble (1 then 0) is the only place
// with a double length low: it gives the bit phase.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kHalf = 488;
constexpr uint32_t kHalfMin = 200;
constexpr uint32_t kHalfMax = 740;
constexpr uint32_t kFullMax = 1300;
constexpr uint8_t kPreambleHalves = 12;  // At least 6 preamble bits before the sync
constexpr uint8_t kBits = 2 + 48;        // Sync bits 0, 1, then the data

uint8_t lfsrDigest(const uint8_t *data, int size) {
    uint8_t sum = 0;
    uint8_t key = 0x3E;
    for (int k = 0; k < size; ++k) {
        for (int i = 7; i >= 0; --i) {
            if ((data[k] >> i) & 1u) {
                sum ^= key;
            }
            key = static_cast<uint8_t>(key & 1u ? (key >> 1) ^ 0x98 : key >> 1);
        }
    }
    return static_cast<uint8_t>(sum ^ 0x64);
}

// Manchester on air, joining the halves of the same level into one pulse.
class Manchester {
public:
    explicit Manchester(PulseSink &sink) : sink_(sink) {}
    void bit(bool one) {
        half(one);
        half(!one);
    }
    void end() {
        if (us_) {
            sink_.pulse(level_, us_);
        }
        if (level_) {
            sink_.pulse(false, 10000);
        }
        us_ = 0;
    }

private:
    void half(bool level) {
        if (us_ && level != level_) {
            sink_.pulse(level_, us_);
            us_ = 0;
        }
        level_ = level;
        us_ += kHalf;
    }
    PulseSink &sink_;
    bool level_{false};
    uint32_t us_{0};
};

}  // namespace

void AmbientF007th::reset() {
    preamble_ = 0;
    inFrame_ = false;
    haveFirst_ = false;
    count_ = 0;
}

bool AmbientF007th::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    const bool single = within(us, kHalfMin, kHalfMax);
    const bool dual = us > kHalfMax && us <= kFullMax;
    if (!single && !dual) {
        reset();
        return false;
    }
    if (!inFrame_) {
        if (single) {
            if (preamble_ < 255) {
                ++preamble_;
            }
            return false;
        }
        if (pulse.level || preamble_ < kPreambleHalves) {
            preamble_ = 0;
            return false;
        }
        // Low of the last preamble 1, then the low half of the sync 0
        inFrame_ = true;
        haveFirst_ = true;
        first_ = false;
        count_ = 0;
        preamble_ = 0;
        return false;
    }
    bool reported = half(pulse.level, message);
    if (dual && inFrame_) {
        reported = half(pulse.level, message) || reported;
    }
    return reported;
}

bool AmbientF007th::half(bool level, Message &message) {
    if (!haveFirst_) {
        first_ = level;
        haveFirst_ = true;
        return false;
    }
    haveFirst_ = false;
    if (level == first_) {  // No transition in the middle of the bit
        reset();
        return false;
    }
    const bool one = first_;
    if (count_ < 2) {
        if (one != (count_ == 1)) {  // Sync bits 0, 1
            reset();
            return false;
        }
    } else {
        const uint8_t index = static_cast<uint8_t>(count_ - 2);
        uint8_t &byte = bytes_[index / 8];
        byte = static_cast<uint8_t>(byte << 1 | (one ? 1u : 0u));
    }
    if (++count_ < kBits) {
        return false;
    }
    reset();  // The trailing bits and the next repeat start with a new preamble

    const uint8_t *b = bytes_;
    const int raw = (b[2] & 0x0F) << 8 | b[3];
    const float fahrenheit = static_cast<float>(raw - 400) / 10.0f;
    if (lfsrDigest(b, 5) != b[5] || b[4] > 100) {
        return false;
    }
    message = Message();
    message.protocol = ProtocolId::AmbientF007th;
    message.address = b[1];
    message.unit = static_cast<uint8_t>(((b[2] >> 4) & 0x07) + 1);
    message.setTemperature(static_cast<float>(roundTenths((fahrenheit - 32.0f) * 5.0f / 9.0f)) / 10.0f);
    message.setHumidity(b[4]);
    message.setBatteryLow(b[2] & 0x80);
    return true;
}

Result AmbientF007th::validate(const Message &message) const {
    if (message.address > 0xFF || message.unit < 1 || message.unit > 8 || !message.has(field::kTemperature) ||
        !message.has(field::kHumidity) || message.temperature < -40.0f || message.temperature > 60.0f ||
        message.humidity < 0.0f || message.humidity > 100.0f) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void AmbientF007th::encode(const Message &message, PulseSink &sink) const {
    const int raw = roundTenths(message.temperature * 9.0f / 5.0f + 32.0f) + 400;
    uint8_t b[6];
    b[0] = 0x45;
    b[1] = static_cast<uint8_t>(message.address);
    b[2] = static_cast<uint8_t>((message.has(field::kBattery) && message.batteryLow ? 0x80 : 0) |
                                ((message.unit - 1) & 0x07) << 4 | ((raw >> 8) & 0x0F));
    b[3] = static_cast<uint8_t>(raw);
    b[4] = static_cast<uint8_t>(message.humidity + 0.5f);
    b[5] = lfsrDigest(b, 5);

    Manchester manchester(sink);
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        for (uint8_t i = 0; i < 11; ++i) {
            manchester.bit(true);
        }
        manchester.bit(false);
        manchester.bit(true);
        for (uint8_t i = 0; i < 48; ++i) {
            manchester.bit((b[i / 8] >> (7 - i % 8)) & 1u);
        }
        for (uint8_t i = 0; i < 4; ++i) {
            manchester.bit(false);
        }
    }
    manchester.end();
}

}  // namespace protocols
}  // namespace rf32
