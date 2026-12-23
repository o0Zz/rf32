#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// SelectPlus wireless doorbells (Action 200689101 / 200689103), also Quhwa QH-C-CE-3V, 1 by One,
// Delta, 433.92 MHz OOK. A sync pulse (3T), then 17 bits, each a gap and a pulse:
// 1 = gap 3T + pulse T, 0 = gap T + pulse 3T. T is about 364 us (some bells send twice as slow).
// Frames 16T apart, sent 17 to 43 times:
//   address (13) | 0000
// No checksum: a frame is reported once received twice.
//
// Message: address = doorbell address 0..8191, command On (ring).
class SelectPlus : public PulseProtocol {
public:
    static Message message(uint16_t address);

    ProtocolId id() const override { return ProtocolId::SelectPlus; }
    Capabilities capabilities() const override {
        return {1, 0x1FFF, 0, 0, commandBit(Command::On), 0};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 17; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    enum class State : uint8_t { Idle, Sync, Gap, Pulse, End };
    State state_{State::Idle};
    uint32_t gapUs_{0};
    uint32_t bits_{0};
    uint8_t count_{0};
    uint32_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
