#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Dooya one-way blind and tubular motor remotes (DC90, DC305, DC1602, DC2700... also Brel, ESMO,
// YOODA, Rohrmotor24), 433.92 MHz OOK. A 4900 us pulse and a 1500 us gap, then 40 bits, most
// significant first: 1 = 720 us pulse + 380 us gap, 0 = 360 us pulse + 760 us gap. About 9 ms
// between copies.
//   id (24) | id (4) | channel (4: 0 = all) | button (4) | check (4)
// Command byte: up 0x11, down 0x33, stop 0x55, program 0xCC, light 0x0F. On release the remotes
// send up and down again with the check inverted (0x1E, 0x3C). The check is the button or its
// inverse.
//
// Message: address = the 28-bit id, unit = channel 1..15; all channels: group, unit 0. Commands
// Up, Down, Stop, Prog (pairing: press program twice on the paired remote, then send Prog), other
// codes as Raw. No checksum: a frame is reported once received twice in a row.
class Dooya : public PulseProtocol {
public:
    static constexpr uint8_t kLight = 0x0F;  // rawCommand: light key of the DC1600 / DC174 remotes

    static Message message(uint32_t address, uint8_t unit, Command command);  // unit 0: all channels

    ProtocolId id() const override { return ProtocolId::Dooya; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFFFF, 1, 15,
                commandBit(Command::Up) | commandBit(Command::Down) | commandBit(Command::Stop) |
                    commandBit(Command::Prog) | commandBit(Command::Raw)};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 5; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    static constexpr uint8_t kBits = 40;

    bool finish(Message &message);

    bool sync_{false};    // Sync pulse received
    bool active_{false};  // Sync gap received: bits follow
    uint8_t count_{0};
    uint64_t bits_{0};
    uint64_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
