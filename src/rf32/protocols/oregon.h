#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Oregon Scientific weather sensors, protocol versions 2.1 and 3.0, 433.92 MHz OOK. Receive only.
//
// Message mapping:
//   address  sensor type (16 bits) then rolling code (8 bits, changes with the battery): 0x1D2085
//   unit     channel as sent: the sensors with a 3-position switch send 1, 2, 4
//   temperature, humidity, rainMm (total), wind, pressure, uv, batteryLow: depending on the sensor
// The sensor types are in the table of oregon.cpp.
//
// OWL energy monitors (same radio format): address 0xC16000 | meter id for the CM119 / CM160,
// 0xC1800000 | meter id for the CM180, unit 0, power (W) and energy (kWh, total of the meter).
class Oregon : public PulseProtocol {
public:
    ProtocolId id() const override { return ProtocolId::Oregon; }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;

private:
    enum class State : uint8_t { Preamble, Version2, Version3 };
    static constexpr uint8_t kMaxNibbles = 24;

    bool addBit(bool bit, Message &message);
    bool finish(uint8_t sensor, Message &message) const;
    bool number(uint8_t first, uint8_t digits, uint32_t &value) const;

    State state_{State::Preamble};
    uint8_t run_{0};         // Preamble: consecutive pulses of the same length
    bool runLong_{false};
    bool halfBit_{false};    // The last edge was between two bits
    bool havePair_{false};   // Version 2.1: first bit of a pair received
    bool pairBit_{false};
    uint8_t bitCount_{0};    // Sync nibble included
    uint8_t sync_{0};
    uint8_t nibble_{0};
    uint8_t nibbles_[kMaxNibbles]{};
};

}  // namespace protocols
}  // namespace rf32
