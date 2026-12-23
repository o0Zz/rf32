#include "rf32/protocols/nexus.h"

#include "rf32/protocols/pulse_coding.h"

namespace rf32 {
namespace protocols {

// Timings from rtl_433 nexus.c / rubicson.c: 500 us pulses, gaps 1000 us (0) / 2000 us (1),
// 4000 us between rows, 10 to 12 rows. The Digoo R8H (ozHardware drv_digoo_r8h) sends
// 550 / 890 / 1880 / 3900 us: the receive ranges cover both.

namespace {

constexpr uint32_t kPulse = 500;
constexpr uint32_t kZero = 1000;
constexpr uint32_t kOne = 2000;
constexpr uint32_t kSync = 4000;

const PulseDistanceSensor::Timing kTiming = {36, 300, 850, 650, 1350, 1500, 2600, 3000, 5000};

uint8_t checksum(uint32_t first28) {  // id, battery, channel, temperature, 0xF
    const uint8_t bytes[4] = {static_cast<uint8_t>(first28 >> 20), static_cast<uint8_t>(first28 >> 12),
                              static_cast<uint8_t>(first28 >> 4), static_cast<uint8_t>(first28 << 4)};
    return crc8(bytes, sizeof(bytes), 0x31, 0x6C);
}

}  // namespace

constexpr uint8_t Nexus::kDefaultRepeat;

Nexus::Nexus() : PulseDistanceSensor(kTiming) {}

bool Nexus::parse(uint64_t row, Message &message) const {
    const uint32_t first28 = static_cast<uint32_t>(row >> 8);
    const uint8_t last = static_cast<uint8_t>(row & 0xFF);
    const bool withCrc = checksum(first28) == last;
    if ((first28 & 0x0F) != 0x0F || ((first28 >> 18) & 1u) != 0 || (!withCrc && last > 100)) {
        return false;
    }
    const uint16_t raw = static_cast<uint16_t>((first28 >> 4) & 0x0FFF);
    const int16_t temperature = static_cast<int16_t>(raw & 0x800 ? raw | 0xF000 : raw);  // 12-bit signed

    message = Message();
    message.protocol = ProtocolId::Nexus;
    message.address = (first28 >> 20) & 0xFF;
    message.unit = static_cast<uint8_t>(((first28 >> 16) & 0x03) + 1);
    message.setTemperature(static_cast<float>(temperature) / 10.0f);
    if (!withCrc) {
        message.setHumidity(last);
    }
    message.setBatteryLow(((first28 >> 19) & 1u) == 0);
    return true;
}

Result Nexus::validate(const Message &message) const {
    if (message.address > 0xFF || message.unit < 1 || message.unit > 4 || !message.has(field::kTemperature) ||
        message.temperature < -204.8f || message.temperature > 204.7f ||
        (message.has(field::kHumidity) && (message.humidity < 0.0f || message.humidity > 100.0f))) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Nexus::encode(const Message &message, PulseSink &sink) const {
    const bool batteryOk = !(message.has(field::kBattery) && message.batteryLow);
    const uint32_t first28 = (message.address & 0xFF) << 20 | (batteryOk ? 1ul : 0ul) << 19 |
                             static_cast<uint32_t>((message.unit - 1) & 0x03) << 16 |
                             static_cast<uint32_t>(roundTenths(message.temperature) & 0x0FFF) << 4 | 0x0F;
    const uint8_t last = message.has(field::kHumidity) ? static_cast<uint8_t>(message.humidity + 0.5f)
                                                       : checksum(first28);
    const uint64_t row = static_cast<uint64_t>(first28) << 8 | last;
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
