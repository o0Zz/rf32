#include "rf32/protocols/rs8706w.h"

#include "rf32/protocols/pulse_coding.h"

namespace rf32 {
namespace protocols {

namespace {

// RS8706W, timings from ozHardware drv_rs8706w_weatherlink: pulse 530, gap 2000 (0) / 3750 (1), sync 8000.
constexpr uint32_t kRsPulse = 530;
constexpr uint32_t kRsZero = 2000;
constexpr uint32_t kRsOne = 3750;
constexpr uint32_t kRsSync = 8000;

const PulseDistanceSensor::Timing kRsTiming = {
    37, 300, 850, 1600, 2700, 3100, 4500, 6500, 9800,
};

}  // namespace

constexpr uint8_t Rs8706w::kDefaultRepeat;

Rs8706w::Rs8706w() : PulseDistanceSensor(kRsTiming) {}

bool Rs8706w::parse(uint64_t row, Message &message) const {
    const uint32_t data = static_cast<uint32_t>(row >> 5);
    message = Message();
    message.protocol = ProtocolId::Rs8706w;
    message.address = (data >> 24) & 0xFF;
    message.setTemperature(static_cast<float>(static_cast<int16_t>((data >> 8) & 0xFFFF)) / 10.0f);
    message.setRain(static_cast<float>(data & 0xFF));
    return true;
}

Result Rs8706w::validate(const Message &message) const {
    if (message.address > 0xFF || !message.has(field::kTemperature)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Rs8706w::encode(const Message &message, PulseSink &sink) const {
    const uint32_t rain = message.has(field::kRain) ? static_cast<uint32_t>(message.rainMm + 0.5f) & 0xFF : 0;
    const uint32_t data = ((message.address & 0xFF) << 24) |
                          (static_cast<uint32_t>(static_cast<uint16_t>(roundTenths(message.temperature))) << 8) | rain;
    uint8_t check = 0;
    for (int i = 0; i < 8; ++i) {
        check = static_cast<uint8_t>(check + ((data >> (28 - 4 * i)) & 0x0F));
    }
    const uint64_t row = (static_cast<uint64_t>(data) << 5) | (check & 0x1F);
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kRsPulse);
        sink.pulse(false, kRsSync);
        sendPulseDistance(sink, row, 37, kRsPulse, kRsZero, kRsOne);
    }
    sink.pulse(true, kRsPulse);
    sink.pulse(false, kRsSync);
}

}  // namespace protocols
}  // namespace rf32
