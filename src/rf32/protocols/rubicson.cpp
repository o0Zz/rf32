#include "rf32/protocols/rubicson.h"

#include "rf32/protocols/pulse_coding.h"

namespace rf32 {
namespace protocols {

// Timings from rtl_433 rubicson.c: 500 us pulses, gaps 976 us (0) / 1940 us (1), 4000 us between
// rows, 12 rows.

namespace {

constexpr uint32_t kPulse = 500;
constexpr uint32_t kZero = 976;
constexpr uint32_t kOne = 1940;
constexpr uint32_t kSync = 4000;

const PulseDistanceSensor::Timing kTiming = {36, 300, 850, 650, 1350, 1500, 2600, 3000, 5000};

uint8_t checksum(uint32_t first28) {  // id, battery, channel, temperature, 0xF
    const uint8_t bytes[4] = {static_cast<uint8_t>(first28 >> 20), static_cast<uint8_t>(first28 >> 12),
                              static_cast<uint8_t>(first28 >> 4), static_cast<uint8_t>(first28 << 4)};
    return crc8(bytes, sizeof(bytes), 0x31, 0x6C);
}

}  // namespace

Rubicson::Rubicson() : PulseDistanceSensor(kTiming) {}

bool Rubicson::parse(uint64_t row, Message &message) const {
    const uint32_t first28 = static_cast<uint32_t>(row >> 8);
    if ((first28 & 0x0F) != 0x0F || ((first28 >> 18) & 1u) != 0 || checksum(first28) != (row & 0xFF)) {
        return false;
    }
    const uint16_t raw = static_cast<uint16_t>((first28 >> 4) & 0x0FFF);
    const int16_t temperature = static_cast<int16_t>(raw & 0x800 ? raw | 0xF000 : raw);  // 12-bit signed
    message = Message();
    message.protocol = ProtocolId::Rubicson;
    message.address = (first28 >> 20) & 0xFF;
    message.unit = static_cast<uint8_t>(((first28 >> 16) & 0x03) + 1);
    message.setTemperature(static_cast<float>(temperature) / 10.0f);
    message.setBatteryLow(((first28 >> 19) & 1u) == 0);
    return true;
}

Result Rubicson::validate(const Message &message) const {
    if (message.address > 0xFF || message.unit < 1 || message.unit > 4 || !message.has(field::kTemperature) ||
        message.temperature < -204.8f || message.temperature > 204.7f) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Rubicson::encode(const Message &message, PulseSink &sink) const {
    const bool batteryOk = !(message.has(field::kBattery) && message.batteryLow);
    const uint32_t first28 = (message.address & 0xFF) << 20 | (batteryOk ? 1ul : 0ul) << 19 |
                             static_cast<uint32_t>((message.unit - 1) & 0x03) << 16 |
                             static_cast<uint32_t>(roundTenths(message.temperature) & 0x0FFF) << 4 | 0x0F;
    const uint64_t row = static_cast<uint64_t>(first28) << 8 | checksum(first28);
    const uint8_t repeat = repeatCount(message);
    sink.pulse(true, kPulse);
    sink.pulse(false, kSync);
    for (uint8_t r = 0; r < repeat; ++r) {
        sendPulseDistance(sink, row, 36, kPulse, kZero, kOne);
        sink.pulse(true, kPulse);
        sink.pulse(false, kSync);
    }
}

}  // namespace protocols
}  // namespace rf32
