#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Blyss remotes, switches, sockets and lamp holders (Castorama / Brico Depot), 433.92 MHz OOK.
// A 2400 us pulse, then 52 bits, each a gap then a pulse: 1 = 400 us gap + 800 us pulse,
// 0 = 800 us gap + 400 us pulse; 24 ms between copies, sent 9 to 13 times. First bit first:
//   0xFE | global channel (4) | address (16) | channel (4: 8, 4, 2, 1, 3 = 1..5, 0 = all) |
//   status (4: 0 on, 1 off, 2 all on, 3 all off) | rolling code (8) | token (8)
// The rolling code takes the values 0x98, 0xDA, 0x1E, 0xE6, 0x67 in turn, one step per press. The
// receivers learn footprint, global channel, address and channel (up to 4 transmitters).
//
// Message: address = global channel << 16 | address (20 bits), unit = channel 1..5, command On /
// Off; all channels: group, unit 0. rollingCode = rolling code << 8 | token. Sending without a
// rolling code takes the next one of the list and a token 10 higher than the last.
// No checksum: a frame is reported once received twice in a row.
class Blyss : public PulseProtocol {
public:
    static Message message(uint32_t address, uint8_t unit, bool on);  // unit 0: all channels

    ProtocolId id() const override { return ProtocolId::Blyss; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFF, 1, 5, commandBit(Command::On) | commandBit(Command::Off)};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 13; }
    Result prepare(Message &message) override;
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

    // Rolling code number n (0..4) of the list.
    static uint8_t rollingCode(uint8_t index);
    // Index of a rolling code in the list, 0xFF when it is not one.
    static uint8_t rollingIndex(uint8_t code);

private:
    static constexpr uint8_t kBits = 52;

    bool finish(Message &message);

    bool active_{false};
    uint8_t count_{0};
    uint64_t bits_{0};
    uint64_t previous_{0};
    bool havePrevious_{false};
    uint8_t nextRolling_{0};  // Transmitter state
    uint8_t nextToken_{0x7D};
};

}  // namespace protocols
}  // namespace rf32
