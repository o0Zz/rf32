#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Kambrook remote power points (RF3399, RF3405, RF3672, RF3689, RF4471R, Australia), 433.92 MHz OOK.
// 48 bits, most significant first, each a pulse then a 300 us gap: 0 = 300 us pulse, 1 = 650 us
// pulse. About 9.8 ms between copies, sent 5 to 6 times.
//   0x55 | address (24) | house (4: A..D = 0..3) << 4 | button (4) | 0xFF
// Button: 2 * unit - 1 = on, 2 * unit = off, unit 1..5. No group command on the air.
//
// Message: address = house << 24 | address (26 bits), unit 1..5, command On / Off.
// No checksum: a frame is reported once received twice in a row.
class Kambrook : public PulseProtocol {
public:
    static Message message(uint32_t address, uint8_t unit, bool on);

    ProtocolId id() const override { return ProtocolId::Kambrook; }
    Capabilities capabilities() const override {
        return {0, 0x3FFFFFF, 1, 5, commandBit(Command::On) | commandBit(Command::Off)};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 5; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    static constexpr uint8_t kBits = 48;

    bool finish(Message &message);

    uint8_t count_{0};
    uint64_t bits_{0};
    uint64_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
