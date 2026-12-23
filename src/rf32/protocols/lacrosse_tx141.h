#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// La Crosse TX141 family, 433.92 MHz OOK: TX141TH-Bv2 thermo-hygrometers (also TFA 30.3221,
// ThermoPro, Technoline), TX141-Bv2 / Bv3 thermometers, TX141W / TX145wsdth (temperature,
// humidity, wind). Pulse width coding: 1 = long pulse (417 us) + short gap, 0 = short pulse
// (208 us) + long gap. Each packet starts with four 833 us sync pulses; 4 to 12 packets per
// reading.
//
//   TX141TH (40 bits): id 8 | battery low 1 | test 1 | channel 2 | temperature 12 | humidity 8 | digest 8
//   TX141 (32, 33, 37 bits): id 8 | battery ok 1 | test 1 | channel 2 | temperature 12 | unknown
//   TX141W (65 bits): 00001 | id 19 | battery low 1 | test 1 | channel 2 | type 4 | 12 | 12 | CRC 8
// Temperature: (Celsius * 10) + 500. TX141W type 1: temperature, humidity; type 2: wind speed
// (tenths of km/h), direction (degrees).
//
// Message: address = id, unit = channel 0..3, temperature, humidity, wind, battery. The
// thermometers have no check: they are reported once two packets match. Sending: TX141TH format
// (address <= 0xFF, temperature and humidity) or TX141W (address > 0xFF).
class LaCrosseTx141 : public PulseProtocol {
public:
    ProtocolId id() const override { return ProtocolId::LaCrosseTx141; }
    Capabilities capabilities() const override {
        return {1, 0x7FFFF, 0, 3, commandBit(Command::None), field::kTemperature | field::kHumidity};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 12; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    static constexpr uint8_t kMaxBits = 72;

    bool finish(Message &message);
    void push(bool one);

    bool synced_{false};   // Sync pulses seen: bits follow
    bool afterSync_{false};  // The last carrier pulse was a sync pulse
    uint32_t pulseUs_{0};  // Data pulse waiting for its gap, 0 when none
    int32_t syncSkewUs_{0};  // Sync pulse minus sync gap: twice the receiver distortion
    uint8_t count_{0};
    uint8_t bits_[kMaxBits / 8]{};
    uint8_t previousCount_{0};
    uint8_t previous_[5]{};  // Last unchecked row, to compare the next one with
};

}  // namespace protocols
}  // namespace rf32
