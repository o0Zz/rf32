#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Byron SX wireless doorbells, 433.92 MHz. A start pulse, then 12 bits, each a gap and a pulse:
// 1 = long gap (550 us) then short pulse (250 us), 0 = short gap then long pulse. About 2.8 ms
// between frames, sent many times:
//   address (8) | sound (4)
// No checksum: a frame is reported once received twice.
//
// Message: address = doorbell address 0..255, unit = sound 0..15, command On (ring).
// The sound numbers seen in the field are 1, 2, 6, 9, 10, 12, 13, 14.
class ByronSx : public PulseProtocol {
public:
    static Message message(uint8_t address, uint8_t sound);

    ProtocolId id() const override { return ProtocolId::ByronSx; }
    Capabilities capabilities() const override {
        return {1, 0xFF, 0, 15, commandBit(Command::On), 0};  // Address 0 with unit 0 is not sent
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 20; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    enum class State : uint8_t { Idle, Start, Gap, Pulse, End };
    State state_{State::Idle};
    uint32_t gapUs_{0};
    uint16_t bits_{0};
    uint8_t count_{0};
    uint16_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
