#include "rf32/protocols/oregon.h"

// Format from "Oregon Scientific RF Protocol Description" (wmrx00 project, 2011), more sensor types
// from the rtl_433 documentation.
//
// Manchester at 1024 bits/s: a bit is the carrier state before the edge in the middle of the bit.
// The sensors cut the end of the carrier pulses, by 93 us (2.1) or 138 us (3.0):
//   version 2.1   on 396 / 884, off 581 / 1069    each bit b is sent as !b, b; the message is sent twice
//   version 3.0   on 349 / 837, off 628 / 1116
//
// Message: preamble of ones (16 bits in 2.1, 24 bits in 3.0), sync nibble 0xA, then nibbles, least
// significant bit first:
//   0-3 sensor type | 4 channel | 5-6 rolling code | 7 flags (4 = battery low) | 8.. data | checksum (2)
// Multi-nibble values are sent least significant nibble first, data in BCD. The checksum is the sum
// of all the nibbles before it.
//
// OWL energy monitors use the same radio format (version 3.0), field positions from rtl_433:
//   CM119 / CM160   nibble 0 = 2 (left out of the checksum), 3 meter id, 6-8 current (x 0.07 A),
//                   11-21 total (same unit, kWh = total x 230 / 3600000 x 1.12, 230 V assumed)
//   CM180           sync nibble 0x2 instead of 0xA, nibble 0 = 6, 1 sequence (0: the total follows),
//                   2-4 meter id, 5 battery low (bit 0), 6-8 power (x 16 x 1.00625 W), 9-20 total (Ws)

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kSync = 0x0A;
constexpr uint8_t kSyncCm180 = 0x02;
constexpr uint8_t kBatteryLow = 0x04;
// Half of the preamble is enough: receivers miss its beginning
constexpr uint8_t kMinLongRun = 16;   // Version 2.1: alternating bits, only long pulses
constexpr uint8_t kMinShortRun = 24;  // Version 3.0: identical bits, only short pulses

bool isShort(const Pulse &p) {
    return p.level ? within(p.durationUs, 150, 615) : within(p.durationUs, 350, 850);
}
bool isLong(const Pulse &p) {
    return p.level ? within(p.durationUs, 616, 1150) : within(p.durationUs, 851, 1400);
}

enum class Data : uint8_t {
    Temperature,          // 8-10 temperature x10, 11 sign (8) and hundreds
    TemperatureHumidity,  // Same, 12-13 humidity
    RainInches,           // 8-11 rate, 12-17 total in 1/1000 inch
    RainMm,               // 8-10 rate, 11-15 total in 1/10 mm
    WindSector,           // 8 direction in 22.5 degree steps, 11-13 gust x10, 14-16 average x10 (m/s)
    WindDegrees,          // 8-10 direction in degrees, same speeds
    Pressure918,          // Temperature, humidity, 15-16 pressure - 795 hPa
    Pressure968,          // Same, pressure - 856 hPa
    Pressure129,          // Same, pressure = (15-16) x 2 + (17 & 1) + 600 hPa
    Uv,                   // 8-9 UV index
    Cm160,                // OWL CM119 / CM160 (header comment)
    Cm180,                // OWL CM180 (header comment)
};

struct Sensor {
    uint16_t type;
    uint16_t mask;     // Nibbles of the type that do not change
    uint8_t checksum;  // Its position = number of nibbles before it
    Data data;
    uint8_t sync;      // Nibble before the message
};

const Sensor kSensors[] = {
    {0x1D20, 0xFFFF, 15, Data::TemperatureHumidity, kSync},  // THGR122N, THGR228N, THGN123N
    {0x1D30, 0xFFFF, 15, Data::TemperatureHumidity, kSync},  // THGR968
    {0xF024, 0xF0FF, 15, Data::TemperatureHumidity, kSync},  // THGR810, THGN801 (F824)
    {0xF8B4, 0xFFFF, 15, Data::TemperatureHumidity, kSync},  // THGR810 of the WMR100
    {0xCC23, 0xFFFF, 15, Data::TemperatureHumidity, kSync},  // THGR328N
    {0x0CC3, 0x0FFF, 15, Data::TemperatureHumidity, kSync},  // RTGN318, RTGN129, RTGR328N
    {0x5D50, 0xFFFF, 19, Data::Pressure918, kSync},          // BTHR918
    {0x5D60, 0xFFFF, 19, Data::Pressure968, kSync},          // BTHR968
    {0x5D53, 0xFFFF, 19, Data::Pressure129, kSync},          // BTHGN129
    {0xEC40, 0xFFFF, 12, Data::Temperature, kSync},          // THN132N, THR228N, THR238NF
    {0xEC41, 0xFFFF, 12, Data::Temperature, kSync},          // AWR129 barbecue
    {0xC844, 0xFFFF, 12, Data::Temperature, kSync},          // THN802, THWR800 pool
    {0xCC43, 0xFFFF, 12, Data::Temperature, kSync},          // THN129
    {0x0CD3, 0x0FFF, 12, Data::Temperature, kSync},          // RTHN129
    {0x2914, 0xFFFF, 18, Data::RainInches, kSync},           // PCR800
    {0x2D14, 0xFFFF, 18, Data::RainInches, kSync},           // PCR800, other version
    {0x2D10, 0xFFFF, 16, Data::RainMm, kSync},               // RGR968
    {0x1984, 0xFFFF, 17, Data::WindSector, kSync},           // WGR800
    {0x1994, 0xFFFF, 17, Data::WindSector, kSync},           // WGR800, with temperature / humidity
    {0x3D00, 0xFFFF, 17, Data::WindDegrees, kSync},          // WGR968
    {0xD874, 0xFFFF, 13, Data::Uv, kSync},                   // UVN800
    {0xEC70, 0xFFFF, 12, Data::Uv, kSync},                   // UVR128, UVN128
    {0x2000, 0xF800, 22, Data::Cm160, kSync},                // OWL CM119, CM160 (after the PCR800 and RGR968)
    {0x6000, 0xF000, 22, Data::Cm180, kSyncCm180},                // OWL CM180
};
constexpr uint8_t kSensorCount = sizeof(kSensors) / sizeof(kSensors[0]);

// Entry of the table, kSensorCount when the type is unknown
uint8_t findSensor(const uint8_t *nibbles, uint8_t sync) {
    const uint16_t type = static_cast<uint16_t>((nibbles[0] << 12) | (nibbles[1] << 8) | (nibbles[2] << 4) | nibbles[3]);
    uint8_t i = 0;
    while (i < kSensorCount && ((type & kSensors[i].mask) != kSensors[i].type || kSensors[i].sync != sync)) {
        ++i;
    }
    return i;
}

// Unsigned value of `count` nibbles, least significant first.
uint64_t binary(const uint8_t *nibbles, uint8_t count) {
    uint64_t value = 0;
    for (uint8_t i = count; i > 0; --i) {
        value = value << 4 | nibbles[i - 1];
    }
    return value;
}

}  // namespace

constexpr uint8_t Oregon::kMaxNibbles;

void Oregon::reset() {
    state_ = State::Preamble;
    run_ = 0;
    halfBit_ = false;
    havePair_ = false;
    bitCount_ = 0;
    nibble_ = 0;
}

bool Oregon::decode(const Pulse &pulse, Message &message) {
    const bool longPulse = isLong(pulse);
    if (!longPulse && !isShort(pulse)) {
        reset();
        return false;
    }

    if (state_ == State::Preamble) {
        if (longPulse == runLong_) {
            if (run_ < 255) {
                ++run_;
            }
            return false;
        }
        // The preamble ends with a one (carrier on): the pulse after it is a gap of the other length
        const bool complete = !pulse.level && run_ >= (runLong_ ? kMinLongRun : kMinShortRun);
        runLong_ = longPulse;
        run_ = 1;
        if (!complete) {
            return false;
        }
        state_ = longPulse ? State::Version3 : State::Version2;
    }

    if (longPulse) {
        if (halfBit_) {
            reset();  // No edge in the middle of the bit
            return false;
        }
    } else {
        halfBit_ = !halfBit_;
        if (halfBit_) {
            return false;
        }
    }

    const bool bit = pulse.level;
    if (state_ == State::Version2) {
        havePair_ = !havePair_;
        if (havePair_) {
            pairBit_ = bit;
            return false;
        }
        if (bit == pairBit_) {
            reset();  // The second bit must be the inverse of the first
            return false;
        }
    }
    return addBit(bit, message);
}

bool Oregon::addBit(bool bit, Message &message) {
    nibble_ |= static_cast<uint8_t>((bit ? 1u : 0u) << (bitCount_ % 4));
    ++bitCount_;
    if (bitCount_ % 4 != 0) {
        return false;
    }
    const uint8_t nibble = nibble_;
    nibble_ = 0;

    if (bitCount_ == 4) {
        if (nibble != kSync && nibble != kSyncCm180) {
            reset();
        }
        sync_ = nibble;
        return false;
    }
    const uint8_t count = static_cast<uint8_t>(bitCount_ / 4 - 1);  // Without the sync nibble
    nibbles_[count - 1] = nibble;
    if (count < 4) {
        return false;
    }
    const uint8_t sensor = findSensor(nibbles_, sync_);
    if (sensor == kSensorCount) {
        reset();
        return false;
    }
    if (count < kSensors[sensor].checksum + 2) {
        return false;
    }
    reset();
    return finish(sensor, message);
}

// BCD value, least significant digit first. False when a nibble is not a digit.
bool Oregon::number(uint8_t first, uint8_t digits, uint32_t &value) const {
    value = 0;
    for (uint8_t i = digits; i > 0; --i) {
        const uint8_t digit = nibbles_[first + i - 1];
        if (digit > 9) {
            return false;
        }
        value = value * 10 + digit;
    }
    return true;
}

bool Oregon::finish(uint8_t index, Message &message) const {
    const Sensor &sensor = kSensors[index];
    uint8_t sum = 0;
    for (uint8_t i = sensor.data == Data::Cm160 ? 1 : 0; i < sensor.checksum; ++i) {
        sum = static_cast<uint8_t>(sum + nibbles_[i]);
    }
    if (sum != (nibbles_[sensor.checksum] | (nibbles_[sensor.checksum + 1] << 4))) {
        return false;
    }

    message = Message();
    message.protocol = ProtocolId::Oregon;
    uint32_t value = 0;
    if (sensor.data == Data::Cm160) {
        message.address = 0xC16000u | nibbles_[3];
        const float amps = static_cast<float>(binary(&nibbles_[6], 3)) * 0.07f;
        message.setPower(amps * 230.0f);
        message.setEnergy(static_cast<float>(binary(&nibbles_[11], 11)) * 0.07f * 230.0f / 3600000.0f * 1.12f);
        return true;
    }
    if (sensor.data == Data::Cm180) {
        message.address = 0xC1800000u | static_cast<uint32_t>(binary(&nibbles_[2], 3) << 4);
        message.setBatteryLow(nibbles_[5] & 0x01);
        message.setPower(static_cast<float>(binary(&nibbles_[6], 3) << 4) * 1.00625f);
        const uint64_t total = binary(&nibbles_[9], 12);
        if (nibbles_[1] == 0 && total != 0) {
            message.setEnergy(static_cast<float>(total) / 3600000.0f);
        }
        return true;
    }
    message.address = (static_cast<uint32_t>(sensor.type) << 8) | static_cast<uint32_t>(nibbles_[5] << 4) | nibbles_[6];
    message.unit = nibbles_[4];
    message.setBatteryLow(nibbles_[7] & kBatteryLow);

    switch (sensor.data) {
        case Data::Uv:
            if (!number(8, 2, value)) {
                return false;
            }
            message.setUv(static_cast<float>(value));
            return true;
        case Data::Pressure918:
        case Data::Pressure968:
        case Data::Pressure129: {
            const uint32_t raw = static_cast<uint32_t>(nibbles_[15] | nibbles_[16] << 4);
            message.setPressure(static_cast<float>(sensor.data == Data::Pressure918   ? raw + 795
                                                   : sensor.data == Data::Pressure968 ? raw + 856
                                                                                      : raw * 2 + (nibbles_[17] & 1) + 600));
        }
            // And temperature, humidity
            // fall through
        case Data::TemperatureHumidity:
            if (!number(12, 2, value)) {
                return false;
            }
            message.setHumidity(static_cast<float>(value));
            // Then the temperature
            // fall through
        case Data::Temperature: {
            if (!number(8, 3, value)) {
                return false;
            }
            const float degrees = static_cast<float>(value + (nibbles_[11] & 0x07) * 1000u) / 10.0f;
            message.setTemperature(nibbles_[11] & 0x08 ? -degrees : degrees);
            return true;
        }
        case Data::RainInches:
            if (!number(12, 6, value)) {
                return false;
            }
            message.setRain(static_cast<float>(value) * 0.0254f);
            return true;
        case Data::RainMm:
            if (!number(11, 5, value)) {
                return false;
            }
            message.setRain(static_cast<float>(value) / 10.0f);
            return true;
        case Data::WindSector:
        case Data::WindDegrees: {
            uint32_t gust = 0;
            uint32_t average = 0;
            uint32_t direction = 0;
            if (!number(11, 3, gust) || !number(14, 3, average)) {
                return false;
            }
            if (sensor.data == Data::WindSector) {
                direction = nibbles_[8] * 45u / 2;
            } else if (!number(8, 3, direction) || direction > 360) {
                return false;
            }
            message.setWind(static_cast<float>(average) / 10.0f, static_cast<float>(gust) / 10.0f,
                            static_cast<uint16_t>(direction));
            return true;
        }
        case Data::Cm160:
        case Data::Cm180:
            break;  // Handled above
    }
    return false;
}

}  // namespace protocols
}  // namespace rf32
