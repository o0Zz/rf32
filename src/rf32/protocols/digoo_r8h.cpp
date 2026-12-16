#include "rf32/protocols/digoo_r8h.h"

#include "rf32/protocols/pulse_coding.h"

namespace rf32 {
namespace protocols {

// Timings from ozHardware drv_digoo_r8h: pulse 550, gap 890 (0) / 1880 (1), rows separated by ~3.9 ms.

namespace {

constexpr uint32_t kDigooPulse = 550;
constexpr uint32_t kDigooZero = 890;
constexpr uint32_t kDigooOne = 1880;
constexpr uint32_t kDigooSync = 3900;

const PulseDistanceSensor::Timing kDigooTiming = {
    36, 300, 850, 650, 1350, 1500, 2600, 3000, 5000,
};

}  // namespace

constexpr uint8_t DigooR8h::kDefaultRepeat;

DigooR8h::DigooR8h() : PulseDistanceSensor(kDigooTiming) {}

bool DigooR8h::parse(uint64_t row, Message &message) const {
    const uint8_t id = static_cast<uint8_t>((row >> 28) & 0xFF);
    const bool batteryOk = (row >> 27) & 1u;
    const uint8_t channel = static_cast<uint8_t>((row >> 24) & 0x03);
    uint16_t rawTemp = static_cast<uint16_t>((row >> 12) & 0x0FFF);
    const uint8_t humidity = static_cast<uint8_t>(row & 0xFF);

    if (humidity > 100) {
        return false;
    }
    int16_t temp = static_cast<int16_t>(rawTemp & 0x800 ? rawTemp | 0xF000 : rawTemp);  // 12-bit signed

    message = Message();
    message.protocol = ProtocolId::DigooR8h;
    message.address = id;
    message.unit = static_cast<uint8_t>(channel + 1);
    message.setTemperature(static_cast<float>(temp) / 10.0f);
    message.setHumidity(humidity);
    message.setBatteryLow(!batteryOk);
    return true;
}

Result DigooR8h::validate(const Message &message) const {
    if (message.address > 0xFF || message.unit < 1 || message.unit > 4 || !message.has(field::kTemperature) ||
        !message.has(field::kHumidity)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void DigooR8h::encode(const Message &message, PulseSink &sink) const {
    const uint64_t row = (static_cast<uint64_t>(message.address & 0xFF) << 28) |
                         (static_cast<uint64_t>(message.has(field::kBattery) && message.batteryLow ? 0 : 1) << 27) |
                         (static_cast<uint64_t>((message.unit - 1) & 0x03) << 24) |
                         (static_cast<uint64_t>(roundTenths(message.temperature) & 0x0FFF) << 12) |
                         (static_cast<uint64_t>(0xF) << 8) |
                         static_cast<uint64_t>(static_cast<uint8_t>(message.humidity + 0.5f));
    const uint8_t repeat = repeatCount(message);
    sink.pulse(true, kDigooPulse);
    sink.pulse(false, kDigooSync);
    for (uint8_t r = 0; r < repeat; ++r) {
        sendPulseDistance(sink, row, 36, kDigooPulse, kDigooZero, kDigooOne);
        sink.pulse(true, kDigooPulse);
        sink.pulse(false, kDigooSync);
    }
}

}  // namespace protocols
}  // namespace rf32
