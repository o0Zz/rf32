#include "rf32/protocols/fine_offset_wh2.h"

#include "rf32/protocols/pulse_coding.h"

namespace rf32 {
namespace protocols {

// Timings from rtl_433 fineoffset.c (WH2): 544 us pulse = 1, 1524 us pulse = 0, 1036 us gaps,
// two copies of the message.

namespace {

constexpr uint32_t kOne = 500;
constexpr uint32_t kZero = 1500;
constexpr uint32_t kGap = 1000;
constexpr uint32_t kRowGap = 20000;
constexpr uint8_t kType = 0x4;

const PulseWidthSensor::Timing kTiming = {48, 300, 950, 1100, 2000, 600, 1500, 2500};

}  // namespace

FineOffsetWh2::FineOffsetWh2() : PulseWidthSensor(kTiming) {}

bool FineOffsetWh2::parse(uint64_t row, Message &message) const {
    uint8_t b[5];
    for (uint8_t i = 0; i < 5; ++i) {
        b[i] = static_cast<uint8_t>(row >> (8 * (4 - i)));
    }
    if (((row >> 40) & 0xFF) != 0xFF || (b[0] >> 4) != kType || crc8(b, 4, 0x31, 0) != b[4]) {
        return false;
    }
    const uint16_t raw = static_cast<uint16_t>((b[1] & 0x0F) << 8 | b[2]);
    const int temperature = raw & 0x800 ? -(raw & 0x7FF) : raw;  // Sign and magnitude
    message = Message();
    message.protocol = ProtocolId::FineOffsetWh2;
    message.address = static_cast<uint32_t>((b[0] & 0x0F) << 4 | b[1] >> 4);
    message.setTemperature(static_cast<float>(temperature) / 10.0f);
    if (b[3] != 0xFF) {
        if (b[3] > 100) {
            return false;
        }
        message.setHumidity(b[3]);
    }
    return true;
}

Result FineOffsetWh2::validate(const Message &message) const {
    if (message.address > 0xFF || !message.has(field::kTemperature) || message.temperature < -204.7f ||
        message.temperature > 204.7f ||
        (message.has(field::kHumidity) && (message.humidity < 0.0f || message.humidity > 100.0f))) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void FineOffsetWh2::encode(const Message &message, PulseSink &sink) const {
    const int tenths = roundTenths(message.temperature);
    const uint16_t raw = static_cast<uint16_t>(tenths < 0 ? 0x800 | -tenths : tenths);
    uint8_t b[5];
    b[0] = static_cast<uint8_t>(kType << 4 | (message.address >> 4 & 0x0F));
    b[1] = static_cast<uint8_t>((message.address & 0x0F) << 4 | raw >> 8);
    b[2] = static_cast<uint8_t>(raw);
    b[3] = message.has(field::kHumidity) ? static_cast<uint8_t>(message.humidity + 0.5f) : 0xFF;
    b[4] = crc8(b, 4, 0x31, 0);
    uint64_t row = 0xFF;
    for (uint8_t value : b) {
        row = row << 8 | value;
    }
    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        sendPulseWidth(sink, row, 48, kOne, kZero, kGap);
        sink.pulse(false, kRowGap);
    }
}

}  // namespace protocols
}  // namespace rf32
