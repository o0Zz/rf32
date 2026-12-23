#pragma once

#include "rf32/protocols/pulse_distance_sensor.h"

namespace rf32 {
namespace protocols {

// Nexus format temperature sensors, 433.92 MHz: 36 bits per row, pulse distance coding.
//   id (8) | battery ok (1) | 0 (1) | channel (2) | temperature x10, signed (12) | 0xF (4) | last byte (8)
// Two variants of the last byte:
//   humidity, %      temperature / humidity sensors: Nexus, Digoo DG-R8H, FreeTec NC-7345,
//                    Sencor, Solight TE82S, TFA 30.3209
//   CRC-8            temperature only sensors: Rubicson, InFactory, TFA 30.3197
//                    (polynomial 0x31, init 0x6C, over the 4 bytes before it, the last one 0xF0)
// A row whose last byte is its CRC is read as temperature only. RFXCOM receives both in its
// "Rubicson" mode.
//
// Message: address = id (changes when the battery is replaced), unit = channel 1..4,
// temperature, humidity (humidity sensors only), batteryLow.
class Nexus : public PulseDistanceSensor {
public:
    static constexpr uint8_t kDefaultRepeat = 12;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    Nexus();
    ProtocolId id() const override { return ProtocolId::Nexus; }
    Capabilities capabilities() const override {
        return {0, 0xFF, 1, 4, commandBit(Command::None), field::kTemperature | field::kHumidity};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;  // Sensor emulation, for tests

protected:
    bool parse(uint64_t row, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
