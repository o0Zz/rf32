#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"
#include "rf32/core/pulse.h"
#include "rf32/core/result.h"
#include "rf32/radio/cc1101_config.h"

// Protocol abstractions. A protocol converts between on-air data and Message, nothing else:
// no hardware access, no timing, so it is testable on a PC.
//
// To add a protocol: derive from PulseProtocol (OOK pulses) or PacketProtocol (FSK packets),
// add its id to ProtocolId, register an instance in the Hub.

namespace rf32 {
namespace protocols {

constexpr uint32_t kFrequency433_92 = 433920000;
constexpr uint32_t kFrequency433_42 = 433420000;

// Generic command <-> protocol code, one table per protocol used in both directions.
struct CommandCode {
    Command command;
    uint8_t code;
};

// Code to send: from the table, or rawCommand (masked) for Command::Raw. 0 when unknown.
template <size_t N>
uint8_t codeForCommand(const CommandCode (&table)[N], const Message &message, uint8_t rawMask = 0xFF) {
    if (message.command == Command::Raw) {
        return message.rawCommand & rawMask;
    }
    for (size_t i = 0; i < N; ++i) {
        if (table[i].command == message.command) {
            return table[i].code;
        }
    }
    return 0;
}

// Command for a received code: from the table, Command::Raw when unknown.
template <size_t N>
Command commandForCode(const CommandCode (&table)[N], uint8_t code) {
    for (size_t i = 0; i < N; ++i) {
        if (table[i].code == code) {
            return table[i].command;
        }
    }
    return Command::Raw;
}

class Protocol {
public:
    virtual ~Protocol() = default;
    virtual ProtocolId id() const = 0;
    const char *name() const { return protocolName(id()); }

    // Called by Hub::send() after validation, just before encoding: fills what the protocol keeps
    // between transmissions (Somfy rolling code). An error cancels the transmission.
    virtual Result prepare(Message &message) {
        (void) message;
        return kSuccess;
    }

    // Copies sent per transmission: Message::repeat, or the protocol default when 0.
    virtual uint8_t defaultRepeat() const { return 1; }
    uint8_t repeatCount(const Message &message) const { return message.repeat ? message.repeat : defaultRepeat(); }
};

// OOK / ASK protocol (433 MHz remotes and sensors).
class PulseProtocol : public Protocol {
public:
    // Transmit frequency.
    virtual uint32_t frequencyHz() const { return kFrequency433_92; }

    // --- Receive ---
    // Each captured pulse is given to every registered protocol, in order. Returns true when
    // `message` holds a complete decoded message.
    virtual bool decode(const Pulse &pulse, Message &message) = 0;
    // Forget a partial frame (called after a transmission, when pulses were lost).
    virtual void reset() = 0;

    // --- Transmit ---
    // Checks the message can be sent. kNotSupported for receive-only protocols.
    virtual Result validate(const Message &message) const {
        (void) message;
        return kNotSupported;
    }
    // Produces the whole transmission (all repeats). Only called when validate() succeeded.
    virtual void encode(const Message &message, PulseSink &sink) const {
        (void) message;
        (void) sink;
    }
};

// Packet protocol: the radio handles preamble, sync word and framing (868 MHz FSK heaters).
class PacketProtocol : public Protocol {
public:
    // Radio configuration for a CC1101, nullptr when the protocol cannot run on it.
    virtual const radio::Cc1101Config *cc1101Config() const = 0;

    virtual Result decode(const uint8_t *data, size_t size, Message &message) const = 0;

    // Writes the packet payload into `out` (capacity bytes). kNotSupported for receive-only protocols.
    virtual Result encode(const Message &message, uint8_t *out, size_t capacity, size_t &size) const {
        (void) message;
        (void) out;
        (void) capacity;
        (void) size;
        return kNotSupported;
    }

    // Gap between the copies of a packet (repeatCount()).
    virtual uint32_t repeatGapMs() const { return 50; }
};

}  // namespace protocols
}  // namespace rf32
