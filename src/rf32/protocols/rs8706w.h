#pragma once

#include "rf32/protocols/pulse_distance_sensor.h"

namespace rf32 {
namespace protocols {

// RS8706W weather station sensor (temperature, rain), 37 bits per row:
//   id (8) | temperature x10, signed (16) | rain (8) | check (5, ignored)
//
// Message: address = id, temperature, rainMm.
class Rs8706w : public PulseDistanceSensor {
public:
    static constexpr uint8_t kDefaultRepeat = 6;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    Rs8706w();
    ProtocolId id() const override { return ProtocolId::Rs8706w; }
    Capabilities capabilities() const override {
        return {0, 0xFF, 0, 0, commandBit(Command::None), field::kTemperature};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;  // Sensor emulation, for tests

protected:
    bool parse(uint64_t row, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
