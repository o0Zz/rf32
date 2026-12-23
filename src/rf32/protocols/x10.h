#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// X10 RF lighting remotes and switches (HR12A, RMS18, HD23A...), 433.92 MHz in Europe.
// 9 ms pulse, 4.5 ms gap, then 32 bits: each a 562 us pulse then a 562 us (0) or 1687 us (1) gap,
// then a 562 us stop pulse. Bytes 2 and 4 are the complements of bytes 1 and 3:
//   byte 1: house code (4) | 0 | unit bit 8 | 0 0
//   byte 3: special (1) | unit bit 4 | off (1) | unit bit 1 | unit bit 2 | 0 0 0
// Special byte 3 codes: 0x80 all units off, 0x90 all lights on, 0x88 bright, 0x98 dim.
//
// Message: address = house code 0..15 (A..P), unit 1..16, command On / Off; all units off / all
// lights on: group, unit 0; bright / dim: Raw with rawCommand 0x88 / 0x98.
class X10 : public PulseProtocol {
public:
    static constexpr uint8_t kBright = 0x88;
    static constexpr uint8_t kDim = 0x98;

    static Message message(char house, uint8_t unit, bool on);  // 'A'..'P', 1..16

    ProtocolId id() const override { return ProtocolId::X10; }
    Capabilities capabilities() const override {
        return {0, 15, 1, 16, commandBit(Command::On) | commandBit(Command::Off) | commandBit(Command::Raw), 0};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 5; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    enum class State : uint8_t { Idle, Header, Gap, Bits };
    State state_{State::Idle};
    uint32_t bits_{0};
    uint8_t count_{0};
};

}  // namespace protocols
}  // namespace rf32
