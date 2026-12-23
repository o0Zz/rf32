#pragma once

#include "rf32/protocols/pulse_distance_sensor.h"

namespace rf32 {
namespace protocols {

// Rubicson temperature sensors (also InFactory, TFA 30.3197), 433.92 MHz. Nexus row format,
// 36 bits per row:
//   id (8) | battery ok (1) | 0 (1) | channel (2) | temperature x10, signed (12) | 0xF (4) | CRC-8 (8)
// CRC: polynomial 0x31, init 0x6C, over the 4 bytes before it (the last one is 0xF0).
//
// Message: address = id (changes when the battery is replaced), unit = channel 1..4,
// temperature, batteryLow.
//
// DigooR8h decodes these rows too (same format, humidity in place of the CRC): add Rubicson to the
// hub before DigooR8h, the first one reports the frame.
class Rubicson : public PulseDistanceSensor {
public:
    Rubicson();
    ProtocolId id() const override { return ProtocolId::Rubicson; }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 12; }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;  // Sensor emulation, for tests

protected:
    bool parse(uint64_t row, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
