#pragma once

#include "rf32/protocols/pt2262.h"

namespace rf32 {
namespace protocols {

// Energenie ENER002 / ENER010 sockets and their remotes (also the MiHome "legacy" OOK range),
// 433.92 MHz OOK. EV1527 coding with a short pulse of 208 us: a 20-bit house address chosen by
// the remote (learned by the sockets), then 4 command bits:
//   0xF / 0xE socket 1 on / off     0x7 / 0x6 socket 2     0xB / 0xA socket 3
//   0x3 / 0x2 socket 4               0xD / 0xC all sockets on / off
//
// Message: address = 20-bit house address, unit = socket 1..4, command On / Off; all sockets:
// group, unit 0. kHouseBase + 0..15 are the houses A..P of the RFXtrx bridge (0x6C6C6, house G,
// is the default of the Energenie Raspberry Pi board).
class EnergenieEner002 : public Pt2262 {
public:
    static constexpr uint16_t kPulseUs = 208;
    static constexpr uint32_t kHouseBase = 0x6C6C0;

    static Message message(uint32_t address, uint8_t socket, bool on);  // socket 0: all
    // The 4 command bits of an On / Off message, 0xFF when the message has none.
    static uint8_t commandCode(const Message &message);

    ProtocolId id() const override { return ProtocolId::EnergenieEner002; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFF, 1, 4, commandBit(Command::On) | commandBit(Command::Off)};
    }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    bool parse(uint32_t code, uint16_t pulseUs, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
