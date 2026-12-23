#include "rf32/protocols/lacrosse_tx.h"

#include "rf32/protocols/pulse_coding.h"

namespace rf32 {
namespace protocols {

// Timings from rtl_433 lacrosse.c: 550 us pulse = 1, 1400 us pulse = 0, 1000 us gaps, the
// second copy of a message 30 ms later.

namespace {

constexpr uint32_t kOne = 550;
constexpr uint32_t kZero = 1400;
constexpr uint32_t kGap = 1000;
constexpr uint32_t kRowGap = 29000;

constexpr uint8_t kTemperature = 0x0;
constexpr uint8_t kHumidity = 0xE;

const PulseWidthSensor::Timing kTiming = {44, 300, 950, 1000, 2000, 600, 1500, 2500};

uint8_t nibble(uint64_t row, uint8_t index) {  // 0 = first sent
    return static_cast<uint8_t>((row >> (4 * (10 - index))) & 0x0F);
}

uint8_t parity(uint32_t value) {
    uint8_t bits = 0;
    for (; value; value >>= 1) {
        bits ^= value & 1u;
    }
    return bits;
}

}  // namespace

LaCrosseTx::LaCrosseTx() : PulseWidthSensor(kTiming) {}

bool LaCrosseTx::parse(uint64_t row, Message &message) const {
    uint8_t sum = 0;
    for (uint8_t i = 0; i < 10; ++i) {
        sum = static_cast<uint8_t>(sum + nibble(row, i));
    }
    const uint8_t type = nibble(row, 2);
    const uint8_t d1 = nibble(row, 5);
    const uint8_t d2 = nibble(row, 6);
    const uint8_t d3 = nibble(row, 7);
    if (nibble(row, 0) != 0x0 || nibble(row, 1) != 0xA || (sum & 0x0F) != nibble(row, 10) ||
        (type != kTemperature && type != kHumidity) || d1 > 9 || d2 > 9 || d3 > 9 || nibble(row, 8) != d1 ||
        nibble(row, 9) != d2 || parity(static_cast<uint32_t>((row >> 12) & 0x1FFF)) != 0) {  // Bits 19..31
        return false;
    }
    message = Message();
    message.protocol = ProtocolId::LaCrosseTx;
    message.address = static_cast<uint32_t>((row >> 25) & 0x7F);
    const int value = d1 * 100 + d2 * 10 + d3;
    if (type == kTemperature) {
        message.setTemperature(static_cast<float>(value - 500) / 10.0f);
    } else {
        message.setHumidity(static_cast<float>(d1 * 10 + d2));
    }
    return true;
}

Result LaCrosseTx::validate(const Message &message) const {
    const bool temperature = message.has(field::kTemperature);
    if (message.address > 0x7F || temperature == message.has(field::kHumidity) ||
        (temperature && (message.temperature < -50.0f || message.temperature > 49.9f)) ||
        (!temperature && (message.humidity < 0.0f || message.humidity > 99.0f))) {
        return kInvalidParameters;  // One value per message
    }
    return kSuccess;
}

void LaCrosseTx::encode(const Message &message, PulseSink &sink) const {
    const bool temperature = message.has(field::kTemperature);
    const int value = temperature ? roundTenths(message.temperature) + 500
                                  : static_cast<int>(message.humidity + 0.5f) * 10;
    const uint8_t digits[3] = {static_cast<uint8_t>(value / 100), static_cast<uint8_t>(value / 10 % 10),
                               static_cast<uint8_t>(value % 10)};
    const uint32_t id = message.address & 0x7F;
    uint32_t valueBits = static_cast<uint32_t>(digits[0]) << 8 | digits[1] << 4 | digits[2];
    uint64_t row = static_cast<uint64_t>(0x0A) << 36 | static_cast<uint64_t>(temperature ? kTemperature : kHumidity) << 32 |
                   static_cast<uint64_t>(id) << 25 | static_cast<uint64_t>(parity(valueBits)) << 24 |
                   static_cast<uint64_t>(valueBits) << 12 | static_cast<uint64_t>(digits[0]) << 8 |
                   static_cast<uint64_t>(digits[1]) << 4;
    uint8_t sum = 0;
    for (uint8_t i = 0; i < 10; ++i) {
        sum = static_cast<uint8_t>(sum + ((row >> (4 * (10 - i))) & 0x0F));
    }
    row |= sum & 0x0F;
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        sendPulseWidth(sink, row, 44, kOne, kZero, kGap);
        sink.pulse(false, kRowGap);
    }
}

}  // namespace protocols
}  // namespace rf32
