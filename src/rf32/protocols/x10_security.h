#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// X10 security sensors and remotes (DS10A / DS18 door sensors, MS10A / MS18 motion sensors, KR10A /
// KR15A / KR18 key fobs, SH624), 433.92 MHz in Europe. Same radio format as X10 lighting: 9 ms pulse,
// 4.5 ms gap, then 41 bits, each a 562 us pulse then a 562 us (0) or 1687 us (1) gap, then a 562 us
// stop pulse. Sent 5 times, 40 ms apart.
//   byte 0  id, high byte
//   byte 1  byte 0 with its low nibble inverted
//   byte 2  event: bit 0 battery low, bit 2 "max" delay off (door: no entry delay), bit 6 tamper,
//           the other bits the event (door open / closed, motion, arm, disarm, panic, lights)
//   byte 3  byte 2 inverted
//   byte 4  id, low byte
//   bit 40  even parity of the 41 bits
//
// Message: address = 16-bit id, unit 0, battery.
//   Door sensors:   command On (open, alarm) / Off (closed), rawCommand = event byte without the
//                   battery bit (0x00 0x04 0x40 0x44 open, 0x80 0x84 0xC0 0xC4 closed)
//   Motion sensors: On (motion: 0x0C 0x4C) / Off (no motion, ready: 0x8C 0xCC)
//   Remotes:        command Raw, rawCommand = event byte (0x06 arm, 0x86 disarm, 0x82 SH624 disarm,
//                   0x26 KR18 panic, 0x88 KR15 panic, 0x98 panic held 3 s, 0x42 / 0xC2 lights A on / off,
//                   0x46 / 0xC6 lights B on / off)
// Receive only.
class X10Security : public PulseProtocol {
public:
    // Event byte (rawCommand) values, battery bit cleared
    static constexpr uint8_t kTamper = 0x40;
    static constexpr uint8_t kNoDelay = 0x04;  // Door sensors: "max" switch position, no entry delay

    ProtocolId id() const override { return ProtocolId::X10Security; }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;

    // Door or motion sensor event: true with `motion` set accordingly. False for remote events.
    static bool isSensorEvent(uint8_t event, bool &motion);

private:
    enum class State : uint8_t { Idle, Header, Gap, Bits };
    State state_{State::Idle};
    uint64_t bits_{0};
    uint8_t count_{0};
};

}  // namespace protocols
}  // namespace rf32
