#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Hideki weather sensors, 433.92 MHz OOK: Cresta, TFA, Hama, Bresser, Auriol thermo-hygrometers,
// rain gauges and anemometers. Differential Manchester, about 1 kbit/s, three packets per
// reading 30..55 ms apart.
//
// A packet is a sync byte (0x9F), then data bytes, each sent least significant bit first with an
// even parity bit, all inverted on air. The last two bytes are the XOR of the data bytes and a
// CRC-8 (poly 0x07). Data bytes:
//   0  channel (3 bits: 1, 2, 3, 5, 6 = channel 1..5, 4 = rain / wind) | random id (5 bits)
//   1  0xC0 | count of the next bytes << 1 (rain: bit 6 = battery ok)
//   2  sequence 1..3 << 6 | sensor type
//   3, 4  temperature: BCD units and tenths, then BCD tens | 0x40 battery ok | 0x80 positive
//   ...   humidity (BCD), rain counter, wind: see hideki.cpp
//
// Message: address = id (0..31), unit = channel (1..5, 4 for rain and wind sensors),
// temperature, humidity, rain (mm), wind (m/s), battery. Sending: thermo-hygrometers and
// thermometers only (tests, sensor emulation).
class Hideki : public PulseProtocol {
public:
    ProtocolId id() const override { return ProtocolId::Hideki; }
    Capabilities capabilities() const override {
        return {0, 0x1F, 1, 5, commandBit(Command::None), field::kTemperature | field::kHumidity};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 3; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    static constexpr uint8_t kMaxBits = 136;

    bool finish(Message &message);

    bool ready_{false};    // Silence seen: the next pulse starts a packet
    bool halfBit_{false};  // A half bit is waiting for its second half
    uint8_t count_{0};
    uint8_t bits_[kMaxBits / 8]{};
};

}  // namespace protocols
}  // namespace rf32
