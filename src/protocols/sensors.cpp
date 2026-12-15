#include "rf32/protocols/sensors.h"

namespace rf32 {
namespace protocols {

// --- PulseDistanceSensor ---

void PulseDistanceSensor::reset() {
    synced_ = false;
    expectHigh_ = true;
    count_ = 0;
    row_ = 0;
    havePrevious_ = false;
}

bool PulseDistanceSensor::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;

    if (!pulse.level && within(us, timing_.syncMinUs, timing_.syncMaxUs)) {
        // Row separator: the next pulse starts a row
        if (synced_ && count_ != timing_.bits) {
            havePrevious_ = false;  // Broken row: do not compare across it
        }
        synced_ = true;
        expectHigh_ = true;
        count_ = 0;
        row_ = 0;
        return false;
    }
    if (!synced_) {
        return false;
    }

    if (expectHigh_) {
        if (!pulse.level || !within(us, timing_.pulseMinUs, timing_.pulseMaxUs)) {
            reset();
            return false;
        }
        expectHigh_ = false;
        return false;
    }

    if (pulse.level) {
        reset();
        return false;
    }
    bool bit;
    if (within(us, timing_.zeroMinUs, timing_.zeroMaxUs)) {
        bit = false;
    } else if (within(us, timing_.oneMinUs, timing_.oneMaxUs)) {
        bit = true;
    } else {
        reset();
        return false;
    }
    row_ = (row_ << 1) | (bit ? 1u : 0u);
    ++count_;
    expectHigh_ = true;

    if (count_ < timing_.bits) {
        return false;
    }

    // Complete row: wait for the sync before the next one
    synced_ = false;
    const uint64_t row = row_;
    const bool confirmed = havePrevious_ && previous_ == row;
    previous_ = row;
    havePrevious_ = true;
    if (!confirmed) {
        return false;
    }
    havePrevious_ = false;  // Report once per pair of identical rows
    return parse(row, message);
}

// --- DigooR8h ---
// Timings from ozHardware drv_digoo_r8h: pulse 550, gap 890 (0) / 1880 (1), rows separated by ~3.9 ms.

namespace {

constexpr uint32_t kDigooPulse = 550;
constexpr uint32_t kDigooZero = 890;
constexpr uint32_t kDigooOne = 1880;
constexpr uint32_t kDigooSync = 3900;

const PulseDistanceSensor::Timing kDigooTiming = {
    36, 300, 850, 650, 1350, 1500, 2600, 3000, 5000,
};

// RS8706W, timings from ozHardware drv_rs8706w_weatherlink: pulse 530, gap 2000 (0) / 3750 (1), sync 8000.
constexpr uint32_t kRsPulse = 530;
constexpr uint32_t kRsZero = 2000;
constexpr uint32_t kRsOne = 3750;
constexpr uint32_t kRsSync = 8000;

const PulseDistanceSensor::Timing kRsTiming = {
    37, 300, 850, 1600, 2700, 3100, 4500, 6500, 9800,
};

void sendBits(PulseSink &sink, uint64_t value, uint8_t bits, uint32_t pulse, uint32_t zero, uint32_t one) {
    for (int i = bits - 1; i >= 0; --i) {
        sink.pulse(true, pulse);
        sink.pulse(false, ((value >> i) & 1u) ? one : zero);
    }
}

int16_t roundTenths(float value) {
    return static_cast<int16_t>(value >= 0 ? value * 10.0f + 0.5f : value * 10.0f - 0.5f);
}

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
    const uint8_t repeat = message.repeat ? message.repeat : kDefaultRepeat;
    sink.pulse(true, kDigooPulse);
    sink.pulse(false, kDigooSync);
    for (uint8_t r = 0; r < repeat; ++r) {
        sendBits(sink, row, 36, kDigooPulse, kDigooZero, kDigooOne);
        sink.pulse(true, kDigooPulse);
        sink.pulse(false, kDigooSync);
    }
}

// --- Rs8706w ---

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
    const uint8_t repeat = message.repeat ? message.repeat : kDefaultRepeat;
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kRsPulse);
        sink.pulse(false, kRsSync);
        sendBits(sink, row, 37, kRsPulse, kRsZero, kRsOne);
    }
    sink.pulse(true, kRsPulse);
    sink.pulse(false, kRsSync);
}

}  // namespace protocols
}  // namespace rf32
