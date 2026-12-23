#include "rf32/protocols/lacrosse_tx141.h"

#include <string.h>

#include "rf32/protocols/pulse_coding.h"

// From rtl_433 lacrosse_tx141x.c. Measured bit periods are 625..730 us, sync pulses
// 745..990 us: the limits below accept all of them.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kShort = 208;
constexpr uint32_t kLong = 417;
constexpr uint32_t kSync = 833;
constexpr uint32_t kPartMin = 100;
constexpr uint32_t kLongMin = 314;  // Shorter pulses are 0
constexpr uint32_t kSyncMin = 627;  // Longer pulses are sync, longer gaps end a row
constexpr uint32_t kSyncMax = 1300;

// rtl_433 lfsr_digest8_reflect: bytes last to first, bits least significant first.
uint8_t digest(const uint8_t *data, int size) {
    uint8_t sum = 0;
    uint8_t key = 0xF4;
    for (int k = size - 1; k >= 0; --k) {
        for (int i = 0; i < 8; ++i) {
            if ((data[k] >> i) & 1u) {
                sum ^= key;
            }
            key = static_cast<uint8_t>(key & 0x80 ? (key << 1) ^ 0x31 : key << 1);
        }
    }
    return sum;
}

}  // namespace

void LaCrosseTx141::reset() {
    synced_ = false;
    afterSync_ = false;
    pulseUs_ = 0;
    count_ = 0;
    previousCount_ = 0;
}

void LaCrosseTx141::push(bool one) {
    if (count_ >= kMaxBits) {
        return;
    }
    if (one) {
        bits_[count_ / 8] |= static_cast<uint8_t>(0x80u >> (count_ % 8));
    } else {
        bits_[count_ / 8] &= static_cast<uint8_t>(~(0x80u >> (count_ % 8)));
    }
    ++count_;
}

// A bit is decided on its gap: 1 when the pulse is longer than the gap, corrected by the
// distortion measured on the sync (nominally pulse = gap). The last bit of a row has no normal
// gap: its pulse alone is compared with the middle of the bit.
bool LaCrosseTx141::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        if (within(us, kSyncMin, kSyncMax)) {  // Sync: ends the row before it
            const bool reported = count_ > 0 && finish(message);
            synced_ = true;
            afterSync_ = true;
            pulseUs_ = us;
            count_ = 0;
            return reported;
        }
        afterSync_ = false;
        if (!synced_ || !within(us, kPartMin, kSyncMin - 1) || count_ >= kMaxBits) {
            const bool reported = count_ > 0 && finish(message);
            synced_ = false;
            pulseUs_ = 0;
            count_ = 0;
            return reported;
        }
        pulseUs_ = us;
        return false;
    }
    if (afterSync_) {  // Gap of a sync pulse
        afterSync_ = false;
        syncSkewUs_ = static_cast<int32_t>(pulseUs_) - static_cast<int32_t>(us);
        pulseUs_ = 0;
        if (!within(us, kSyncMin - 200, kSyncMax)) {
            synced_ = false;
        }
        return false;
    }
    if (pulseUs_ == 0) {
        synced_ = false;
        count_ = 0;
        return false;
    }
    const int32_t pulseUs = static_cast<int32_t>(pulseUs_);
    pulseUs_ = 0;
    if (within(us, kPartMin / 2, kSyncMin - 1)) {
        push(pulseUs - static_cast<int32_t>(us) > syncSkewUs_);
        return false;
    }
    // Long gap: last bit of the row
    push(pulseUs - syncSkewUs_ / 2 >= static_cast<int32_t>(kLongMin));
    const bool reported = finish(message);
    synced_ = false;
    count_ = 0;
    return reported;
}

bool LaCrosseTx141::finish(Message &message) {
    const uint8_t *b = bits_;
    const uint8_t count = count_;
    if (count >= 64) {  // TX141W
        if (count > 66 || (b[0] >> 3) != 0x01 || crc8(b, 8, 0x31, 0x00) != 0) {
            return false;
        }
        const uint8_t type = b[3] & 0x0F;
        const uint16_t first = static_cast<uint16_t>(b[4] << 4 | b[5] >> 4);
        const uint16_t second = static_cast<uint16_t>((b[5] & 0x0F) << 8 | b[6]);
        message = Message();
        message.protocol = ProtocolId::LaCrosseTx141;
        message.address = static_cast<uint32_t>(b[0] & 0x07) << 16 | static_cast<uint32_t>(b[1]) << 8 | b[2];
        message.unit = (b[3] >> 4) & 0x03;
        message.setBatteryLow(b[3] >> 7);
        if (type == 1) {
            if (second > 100) {
                return false;
            }
            message.setTemperature(static_cast<float>(static_cast<int>(first) - 500) / 10.0f);
            message.setHumidity(second);
        } else if (type == 2) {
            const float speed = static_cast<float>(first) / 36.0f;  // Tenths of km/h -> m/s
            message.setWind(speed, speed, second);  // No gust measurement
        } else {
            return false;
        }
        return true;
    }
    if (count < 32 || count > 41) {
        return false;
    }
    const float temperature = static_cast<float>(static_cast<int>((b[1] & 0x0F) << 8 | b[2]) - 500) / 10.0f;
    if (b[0] == 0 || temperature < -40.0f || temperature > 140.0f) {
        return false;
    }
    message = Message();
    message.protocol = ProtocolId::LaCrosseTx141;
    message.address = b[0];
    message.unit = (b[1] >> 4) & 0x03;
    message.setTemperature(temperature);
    if (count >= 40) {  // TX141TH: checked by its digest, one packet is enough
        if (b[3] == 0 || b[3] > 100 || digest(b, 4) != b[4]) {
            return false;
        }
        message.setHumidity(b[3]);
        message.setBatteryLow(b[1] >> 7);
        return true;
    }
    message.setBatteryLow(!(b[1] >> 7));
    // No check: report when two consecutive packets are the same
    const uint8_t bytes = static_cast<uint8_t>((count + 7) / 8);
    const bool same = previousCount_ == count && memcmp(previous_, b, bytes) == 0;
    previousCount_ = same ? 0 : count;
    memcpy(previous_, b, bytes);
    return same;
}

Result LaCrosseTx141::validate(const Message &message) const {
    const bool wide = message.address > 0xFF;
    if (message.address == 0 || message.address > 0x7FFFF || message.unit > 3 || !message.has(field::kTemperature) ||
        !message.has(field::kHumidity) || message.temperature < -40.0f || message.temperature > 140.0f ||
        message.humidity < (wide ? 0.0f : 1.0f) || message.humidity > 100.0f || message.has(field::kWind)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void LaCrosseTx141::encode(const Message &message, PulseSink &sink) const {
    const uint16_t temperature = static_cast<uint16_t>(roundTenths(message.temperature) + 500);
    const uint8_t humidity = static_cast<uint8_t>(message.humidity + 0.5f);
    const bool batteryLow = message.has(field::kBattery) && message.batteryLow;
    uint8_t b[9] = {};
    uint8_t bits;
    if (message.address > 0xFF) {  // TX141W, type 1
        b[0] = static_cast<uint8_t>(0x08 | ((message.address >> 16) & 0x07));
        b[1] = static_cast<uint8_t>(message.address >> 8);
        b[2] = static_cast<uint8_t>(message.address);
        b[3] = static_cast<uint8_t>((batteryLow ? 0x80 : 0) | (message.unit & 0x03) << 4 | 0x01);
        b[4] = static_cast<uint8_t>(temperature >> 4);
        b[5] = static_cast<uint8_t>((temperature & 0x0F) << 4);
        b[6] = humidity;
        b[7] = crc8(b, 7, 0x31, 0x00);
        bits = 65;
    } else {  // TX141TH
        b[0] = static_cast<uint8_t>(message.address);
        b[1] = static_cast<uint8_t>((batteryLow ? 0x80 : 0) | (message.unit & 0x03) << 4 | (temperature >> 8));
        b[2] = static_cast<uint8_t>(temperature);
        b[3] = humidity;
        b[4] = digest(b, 4);
        bits = 40;
    }
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        for (uint8_t i = 0; i < 4; ++i) {
            sink.pulse(true, kSync);
            sink.pulse(false, kSync);
        }
        for (uint8_t i = 0; i < bits; ++i) {
            const bool one = (b[i / 8] >> (7 - i % 8)) & 1u;
            sink.pulse(true, one ? kLong : kShort);
            sink.pulse(false, one ? kShort : kLong);
        }
    }
    sink.pulse(false, 10000);
}

}  // namespace protocols
}  // namespace rf32
