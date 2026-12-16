#pragma once

#include "rf32/protocols/pulse_distance_sensor.h"

namespace rf32 {
namespace protocols {

// Digoo R8H temperature / humidity sensor (Nexus format), 36 bits per row:
//   id (8) | battery ok (1) | unknown (1) | channel (2) | temperature x10, signed (12) | 0xF (4) | humidity (8)
//
// Message: address = id (changes when the battery is replaced), unit = channel 1..3,
// temperature, humidity, batteryLow.
class DigooR8h : public PulseDistanceSensor {
public:
    static constexpr uint8_t kDefaultRepeat = 6;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    DigooR8h();
    ProtocolId id() const override { return ProtocolId::DigooR8h; }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;  // Sensor emulation, for tests

protected:
    bool parse(uint64_t row, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
