#include "rf32/protocols/oregon_v1.h"

// Written from rtl_433 oregon_scientific_v1.c: timings, sync, nibble layout, checksum (both the
// carry fold and the variant of rtl_433 issue 1886 are accepted, a zero checksum is not).

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kBits = 32;
constexpr uint32_t kHalfUs = 1465;
constexpr uint32_t kPreambleGapUs = 4200;
constexpr uint32_t kSyncUs = 5780;
constexpr uint32_t kSyncGapUs = 5200;
constexpr uint32_t kEndGapUs = 15000;

uint8_t nibble(uint32_t bits, uint8_t index) {
    return static_cast<uint8_t>((bits >> (4 * index)) & 0x0F);
}

uint8_t checksumOf(uint32_t bits) {
    const uint32_t sum = (bits & 0xFF) + ((bits >> 8) & 0xFF) + ((bits >> 16) & 0xFF);
    return static_cast<uint8_t>((sum & 0xFF) + (sum >> 8));
}

}  // namespace

void OregonV1::reset() {
    state_ = State::Idle;
    atMid_ = false;
    count_ = 0;
    bits_ = 0;
}

void OregonV1::addBit(bool bit) {
    if (bit) {
        bits_ |= 1ul << count_;
    }
    ++count_;
}

bool OregonV1::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level && within(us, 5000, 6600)) {
        reset();
        state_ = State::Sync;
        return false;
    }
    switch (state_) {
        case State::Idle:
            return false;
        case State::Sync:
            // After the sync gap: a 1 starts high; a 0 starts low, its first half is in the gap
            if (pulse.level) {
                reset();
                return false;
            }
            if (within(us, 4400, 5999)) {
                atMid_ = false;
            } else if (within(us, 6000, 7600)) {
                atMid_ = true;
                addBit(false);
            } else {
                reset();
                return false;
            }
            state_ = State::Bits;
            return false;
        case State::Bits:
            break;
    }
    // The sensors stretch the pulses and shorten the gaps: separate limits
    const bool half = pulse.level ? within(us, 900, 2450) : within(us, 600, 1900);
    const bool full = pulse.level ? within(us, 2451, 4000) : within(us, 1901, 3400);
    if (half) {
        if (atMid_) {
            atMid_ = false;
        } else {
            atMid_ = true;
            addBit(pulse.level);  // In the middle of a bit: a falling edge is a 1
        }
    } else if (full && atMid_) {
        addBit(pulse.level);
    } else {
        reset();
        return false;
    }
    if (count_ < kBits) {
        return false;
    }
    const bool reported = finish(message);
    reset();
    return reported;
}

bool OregonV1::finish(Message &message) const {
    const uint32_t bits = bits_;
    const uint8_t checksum = static_cast<uint8_t>(bits >> 24);
    const uint32_t sum = (bits & 0xFF) + ((bits >> 8) & 0xFF) + ((bits >> 16) & 0xFF);
    const uint8_t alternate = static_cast<uint8_t>(sum > 0x180 ? sum + 1 : sum);
    if (bits == 0xFFFFFFFF || checksum == 0 || (checksum != checksumOf(bits) && checksum != alternate)) {
        return false;
    }
    const uint8_t tenths = nibble(bits, 2);
    const uint8_t units = nibble(bits, 3);
    const uint8_t tens = nibble(bits, 4);
    if (tenths > 9 || units > 9 || tens > 9) {
        return false;
    }
    const uint8_t flags = nibble(bits, 5);
    message = Message();
    message.protocol = ProtocolId::OregonV1;
    message.address = nibble(bits, 0);
    message.unit = static_cast<uint8_t>(((nibble(bits, 1) >> 2) & 0x03) + 1);
    const float celsius = static_cast<float>(tens * 100 + units * 10 + tenths) / 10.0f;
    message.setTemperature((flags & 0x02) ? -celsius : celsius);
    message.setBatteryLow(flags & 0x08);
    return message.unit <= 3;
}

Result OregonV1::validate(const Message &message) const {
    if (message.address > 0x0F || message.unit < 1 || message.unit > 3 || !message.has(field::kTemperature) ||
        message.temperature <= -100.0f || message.temperature >= 100.0f || message.has(field::kHumidity) ||
        message.has(field::kRain) || message.has(field::kWind)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void OregonV1::encode(const Message &message, PulseSink &sink) const {
    const float magnitude = message.temperature < 0 ? -message.temperature : message.temperature;
    const uint32_t tenths = static_cast<uint32_t>(magnitude * 10.0f + 0.5f);
    uint32_t bits = (message.address & 0x0F) | static_cast<uint32_t>((message.unit - 1) & 0x03) << 6 |
                    (tenths % 10) << 8 | (tenths / 10 % 10) << 12 | (tenths / 100 % 10) << 16 |
                    static_cast<uint32_t>((message.temperature < 0 ? 0x02 : 0) |
                                          (message.has(field::kBattery) && message.batteryLow ? 0x08 : 0))
                        << 20;
    bits |= static_cast<uint32_t>(checksumOf(bits)) << 24;

    const uint8_t repeat = repeatCount(message);
    sink.pulse(false, kEndGapUs);
    for (uint8_t r = 0; r < repeat; ++r) {
        for (int i = 0; i < 12; ++i) {  // Preamble: twelve 1
            sink.pulse(true, kHalfUs);
            sink.pulse(false, i == 11 ? kPreambleGapUs : kHalfUs);
        }
        sink.pulse(true, kSyncUs);
        sink.pulse(false, kSyncGapUs);
        for (uint8_t i = 0; i < kBits; ++i) {
            const bool bit = (bits >> i) & 1u;
            sink.pulse(bit, kHalfUs);  // The sink merges halves of the same level
            sink.pulse(!bit, kHalfUs);
        }
        sink.pulse(false, kEndGapUs);
    }
}

}  // namespace protocols
}  // namespace rf32
