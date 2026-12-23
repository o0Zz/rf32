#include "rf32/protocols/hideki.h"

#include <string.h>

#include "rf32/protocols/pulse_coding.h"

// From rtl_433 hideki.c and the Cresta protocol description. Differential Manchester, half bit
// 488 us: the level changes at every bit boundary, and in the middle of a 1 (on air bits).
// A packet ends with a short pulse closing the last half bit.
//
// Data layout, bytes after the sync (rtl_433 order, bits already reversed):
//   thermo-hygrometer (7 data bytes): id, 0xCE, seq | 0x1E, temperature (2), humidity, comfort
//   thermometer (5): id, 0xCA, seq | 0x1F, temperature (2)
//   rain gauge (6): id, 0xCC, seq | 0x0E, counter low, counter high (0.7 mm per count), 0x66
//   anemometer (11): id, 0xD6, seq | 0x0C, temperature (2), chill (2), speed, speed | gust,
//                    gust, direction | approach. Speeds in BCD tenths of mph.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kHalf = 488;
constexpr uint32_t kHalfMin = 200;
constexpr uint32_t kHalfMax = 740;
constexpr uint32_t kFullMax = 1300;
constexpr uint32_t kSilence = 3000;
constexpr uint32_t kPacketGap = 30000;
constexpr uint8_t kSync = 0x9F;
constexpr float kMphToMs = 0.44704f;

uint8_t reverse8(uint8_t value) {
    value = static_cast<uint8_t>((value & 0xF0) >> 4 | (value & 0x0F) << 4);
    value = static_cast<uint8_t>((value & 0xCC) >> 2 | (value & 0x33) << 2);
    return static_cast<uint8_t>((value & 0xAA) >> 1 | (value & 0x55) << 1);
}

uint8_t parity8(uint8_t value) {
    value ^= static_cast<uint8_t>(value >> 4);
    value ^= static_cast<uint8_t>(value >> 2);
    value ^= static_cast<uint8_t>(value >> 1);
    return value & 1u;
}

bool bcd(uint8_t value) {
    return (value >> 4) < 10 && (value & 0x0F) < 10;
}

uint8_t bitAt(const uint8_t *bits, uint8_t count, unsigned index) {
    return index < count ? (bits[index / 8] >> (7 - index % 8)) & 1u : 0u;  // Missing bits: 0
}

// Temperature from data bytes 3 and 4, in tenths. False when not BCD.
bool temperatureOf(const uint8_t *p, float &temperature) {
    if (!bcd(p[3]) || (p[4] & 0x0F) > 9) {
        return false;
    }
    const int tenths = (p[4] & 0x0F) * 100 + (p[3] >> 4) * 10 + (p[3] & 0x0F);
    temperature = static_cast<float>((p[4] & 0x80) ? tenths : -tenths) / 10.0f;
    return true;
}

// Differential Manchester on air: one full bit without transition for 0, two halves for 1.
class Dmc {
public:
    explicit Dmc(PulseSink &sink) : sink_(sink) {}
    void bit(bool one) {
        if (one) {
            segment(kHalf);
            segment(kHalf);
        } else {
            segment(2 * kHalf);
        }
    }
    void end() {
        if (level_) {  // The last segment was low: a short pulse closes it
            sink_.pulse(true, 100);
        }
        sink_.pulse(false, kPacketGap);
        level_ = true;
    }

private:
    void segment(uint32_t us) {
        sink_.pulse(level_, us);
        level_ = !level_;
    }
    PulseSink &sink_;
    bool level_{true};  // Level of the next segment. A packet starts with the carrier on.
};

}  // namespace

void Hideki::reset() {
    ready_ = false;
    halfBit_ = false;
    count_ = 0;
}

bool Hideki::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    const bool half = within(us, kHalfMin, kHalfMax);
    const bool full = us > kHalfMax && us <= kFullMax;
    if (!ready_ || (!half && !full)) {
        const bool reported = ready_ && count_ > 0 && finish(message);
        reset();
        ready_ = !pulse.level && us >= kSilence;
        return reported;
    }
    uint8_t bit;
    if (full) {
        if (halfBit_) {  // A bit boundary always changes the level
            reset();
            return false;
        }
        bit = 0;
    } else if (halfBit_) {
        halfBit_ = false;
        bit = 1;
    } else {
        halfBit_ = true;
        return false;
    }
    if (count_ >= kMaxBits) {
        reset();
        return false;
    }
    if (bit) {
        bits_[count_ / 8] |= static_cast<uint8_t>(0x80u >> (count_ % 8));
    } else {
        bits_[count_ / 8] &= static_cast<uint8_t>(~(0x80u >> (count_ % 8)));
    }
    ++count_;
    return false;
}

bool Hideki::finish(Message &message) {
    // 8, 9, 10 or 14 bytes of 9 bits with the sync, up to 4 bits may be lost at the ends
    const uint8_t bytes = static_cast<uint8_t>((count_ + 4) / 9);
    if (bytes != 8 && bytes != 9 && bytes != 10 && bytes != 14) {
        return false;
    }
    // On air the sync is 000001101 (not inverted); its first bits may be missing
    unsigned sync = 0;
    for (unsigned i = 0; i < 9; ++i) {
        sync = sync << 1 | bitAt(bits_, count_, i);
    }
    int start = -1;
    for (int i = 0; i < 4; ++i) {
        if (sync == 0x0D) {
            start = 9 - i;
            break;
        }
        sync >>= 1;
    }
    if (start < 0) {
        return false;
    }
    const uint8_t size = static_cast<uint8_t>(bytes - 1);
    uint8_t raw[13];  // Inverted, as sent (least significant bit first)
    for (uint8_t i = 0; i < size; ++i) {
        uint8_t value = 0;
        const unsigned offset = static_cast<unsigned>(start) + 9u * i;
        for (unsigned b = 0; b < 8; ++b) {
            value = static_cast<uint8_t>(value << 1 | (bitAt(bits_, count_, offset + b) ^ 1u));
        }
        if ((bitAt(bits_, count_, offset + 8) ^ 1u) != parity8(value)) {
            return false;
        }
        raw[i] = value;
    }
    uint8_t xorAll = 0;
    for (uint8_t i = 0; i + 1 < size; ++i) {
        xorAll ^= raw[i];
    }
    if (xorAll != 0 || crc8(raw, size, 0x07, 0x00) != 0) {
        return false;
    }
    uint8_t p[13];
    for (uint8_t i = 0; i < size; ++i) {
        p[i] = reverse8(raw[i]);
    }
    if (((p[1] >> 1) & 0x1F) + 2 != size) {
        return false;
    }

    uint8_t channel = static_cast<uint8_t>(p[0] >> 5);
    if (channel >= 5) {
        channel = static_cast<uint8_t>(channel - 1);
    }
    message = Message();
    message.protocol = ProtocolId::Hideki;
    message.address = p[0] & 0x1F;
    message.unit = channel;
    float temperature;
    switch (size) {
    case 9:  // Thermo-hygrometer
        if (!temperatureOf(p, temperature) || !bcd(p[5]) || p[5] > 0x99) {
            return false;
        }
        message.setTemperature(temperature);
        message.setHumidity(static_cast<float>((p[5] >> 4) * 10 + (p[5] & 0x0F)));
        message.setBatteryLow(!(p[4] & 0x40));
        return true;
    case 7:  // Thermometer
        if (!temperatureOf(p, temperature)) {
            return false;
        }
        message.setTemperature(temperature);
        message.setBatteryLow(!(p[4] & 0x40));
        return true;
    case 8:  // Rain gauge
        message.setRain(static_cast<float>(p[4] << 8 | p[3]) * 0.7f);
        message.setBatteryLow(!(p[1] & 0x40));
        return true;
    case 13: {  // Anemometer
        static const uint8_t kDirection[16] = {0, 15, 13, 14, 9, 10, 12, 11, 1, 2, 4, 3, 8, 7, 5, 6};
        if (!temperatureOf(p, temperature) || !bcd(p[7]) || !bcd(p[9]) || (p[8] & 0x0F) > 9 || (p[8] >> 4) > 9) {
            return false;
        }
        const int speed = (p[8] & 0x0F) * 100 + (p[7] >> 4) * 10 + (p[7] & 0x0F);
        const int gust = (p[9] >> 4) * 100 + (p[9] & 0x0F) * 10 + (p[8] >> 4);
        message.setTemperature(temperature);
        message.setWind(static_cast<float>(speed) * 0.1f * kMphToMs, static_cast<float>(gust) * 0.1f * kMphToMs,
                        static_cast<uint16_t>(kDirection[p[10] >> 4] * 225 / 10));
        message.setBatteryLow(!(p[4] & 0x40));
        return true;
    }
    default:
        return false;
    }
}

Result Hideki::validate(const Message &message) const {
    if (message.address > 0x1F || message.unit < 1 || message.unit > 5 || !message.has(field::kTemperature) ||
        message.temperature <= -100.0f || message.temperature >= 100.0f || message.has(field::kRain) ||
        message.has(field::kWind) ||
        (message.has(field::kHumidity) && (message.humidity < 0.0f || message.humidity > 99.0f))) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Hideki::encode(const Message &message, PulseSink &sink) const {
    const bool humidity = message.has(field::kHumidity);
    const int16_t value = roundTenths(message.temperature);
    const uint16_t tenths = static_cast<uint16_t>(value < 0 ? -value : value);
    const uint8_t channel = static_cast<uint8_t>(message.unit >= 4 ? message.unit + 1 : message.unit);
    const bool batteryOk = !(message.has(field::kBattery) && message.batteryLow);

    uint8_t p[12];
    uint8_t size = 0;
    p[size++] = static_cast<uint8_t>(channel << 5 | (message.address & 0x1F));
    p[size++] = humidity ? 0xCE : 0xCA;
    p[size++] = humidity ? 0x1E : 0x1F;  // Sequence added below
    p[size++] = static_cast<uint8_t>((tenths / 10 % 10) << 4 | tenths % 10);
    p[size++] = static_cast<uint8_t>((value >= 0 ? 0x80 : 0) | (batteryOk ? 0x40 : 0) | (tenths / 100 % 10));
    if (humidity) {
        const uint8_t h = static_cast<uint8_t>(message.humidity + 0.5f);
        p[size++] = static_cast<uint8_t>((h / 10) << 4 | h % 10);
        p[size++] = 0xFF;  // Comfort: not computed
    }

    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        uint8_t frame[13];
        uint8_t n = 0;
        frame[n++] = kSync;
        for (uint8_t i = 0; i < size; ++i) {
            frame[n++] = p[i];
        }
        frame[3] = static_cast<uint8_t>(((r % 3) + 1) << 6 | (p[2] & 0x3F));
        uint8_t xorAll = 0;
        uint8_t reversed[13];
        for (uint8_t i = 1; i < n; ++i) {
            xorAll ^= frame[i];
            reversed[i - 1] = reverse8(frame[i]);
        }
        frame[n++] = xorAll;
        reversed[n - 2] = reverse8(xorAll);
        frame[n] = reverse8(crc8(reversed, static_cast<size_t>(n - 1), 0x07, 0x00));
        ++n;

        Dmc dmc(sink);
        for (uint8_t i = 0; i < n; ++i) {
            for (uint8_t b = 0; b < 8; ++b) {
                dmc.bit(!((frame[i] >> b) & 1u));  // Least significant bit first, inverted
            }
            dmc.bit(!parity8(frame[i]));
        }
        dmc.end();
    }
}

}  // namespace protocols
}  // namespace rf32
