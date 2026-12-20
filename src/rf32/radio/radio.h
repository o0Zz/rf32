#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"
#include "rf32/core/pulse.h"
#include "rf32/core/result.h"

// Radio hardware abstractions. A protocol never talks to a chip directly: it goes through one of
// these, so a new chip (or a plain 433 MHz receiver module) only needs a new implementation.

namespace rf32 {

namespace protocols {
class PulseProtocol;
class PacketProtocol;
}  // namespace protocols

namespace radio {

constexpr size_t kMaxPacketSize = 63;

struct Packet {
    uint8_t data[kMaxPacketSize]{};
    uint8_t length{0};
    int16_t rssiDbm{0};
    uint8_t lqi{0};
};

// OOK / ASK radio: sends and captures pulses (433 MHz remotes and sensors).
class PulseRadio {
public:
    virtual ~PulseRadio() = default;

    // Initialises the hardware and starts listening.
    virtual Result init() = 0;
    // Stops listening, puts the chip in its low-power state and releases the pins. init() again to restart.
    virtual void uninit() = 0;

    // Sends one message with the protocol encoder (all its repeats), then listens again.
    // The Hub checked protocol.validate(message) before. Blocks for the whole transmission
    // (up to ~1 s for Somfy RTS).
    virtual Result transmit(const protocols::PulseProtocol &protocol, const Message &message) = 0;

    // Next captured pulse (consecutive pulses with the same level are merged). False when empty.
    virtual bool readPulse(Pulse &pulse) = 0;
};

// Packet radio: the chip handles preamble, sync word and framing (868 MHz FSK heaters).
// Holds one protocol configuration at a time.
class PacketRadio {
public:
    virtual ~PacketRadio() = default;

    // Configures the radio for the protocol and starts listening.
    virtual Result init(const protocols::PacketProtocol &protocol) = 0;
    // Stops listening and puts the chip in its low-power state.
    virtual void uninit() = 0;

    virtual Result send(const uint8_t *data, size_t size) = 0;

    // kNoData when no packet is waiting.
    virtual Result receive(Packet &packet) = 0;
};

}  // namespace radio
}  // namespace rf32
