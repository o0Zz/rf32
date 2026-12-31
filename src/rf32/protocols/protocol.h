#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"
#include "rf32/core/pulse.h"
#include "rf32/core/result.h"

// Protocol abstractions. A protocol converts between on-air data and Message, nothing else:
// no hardware access, no timing, so it is testable on a PC.
//
// A protocol file holds everything about its protocol: frequency, on-air format, frame, timings.
// To add a protocol: derive from PulseProtocol (OOK pulses) or PacketProtocol (FSK packets),
// add its id to ProtocolId, register an instance in the Hub.

namespace rf32 {
namespace protocols {

constexpr uint32_t kFrequency433_92 = 433920000;  // Shared by most 433 MHz remotes and sensors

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

// Bit of a command in Capabilities::commands.
constexpr uint16_t commandBit(Command command) {
    return static_cast<uint16_t>(1u << static_cast<uint8_t>(command));
}

// Commands a protocol sends to a device, for user interfaces (test forms, Home Assistant discovery):
// the messages within these ranges, with one of these commands, are valid. SetHeater also takes
// Message::heaterMode and setpoint, Raw Message::rawCommand (protocol specific).
struct Capabilities {
    uint32_t minAddress;
    uint32_t maxAddress;
    uint8_t minUnit;
    uint8_t maxUnit;    // 0 with minUnit 0: no unit
    uint16_t commands;  // commandBit() of each command
};

class Protocol {
public:
    virtual ~Protocol() = default;
    virtual ProtocolId id() const = 0;
    const char *name() const { return protocolName(id()); }

    // Carrier frequency: the radio tunes to it. Every protocol states its own.
    virtual uint32_t frequencyHz() const = 0;

    // Called by Hub::send() after validation, just before encoding: fills what the protocol keeps
    // between transmissions (Somfy rolling code). An error cancels the transmission.
    virtual Result prepare(Message &message) {
        (void) message;
        return kSuccess;
    }

    // Receive-only protocols: no commands.
    virtual Capabilities capabilities() const { return {0, 0, 0, 0, 0}; }

    // SetHeater: target temperatures the device accepts (Celsius) and their step.
    virtual void setpointRange(float &min, float &max, float &step) const {
        min = 5.0f;
        max = 30.0f;
        step = 0.5f;
    }

    // Copies sent per transmission: Message::repeat, or the protocol default when 0.
    virtual uint8_t defaultRepeat() const { return 1; }
    uint8_t repeatCount(const Message &message) const { return message.repeat ? message.repeat : defaultRepeat(); }
};

// OOK / ASK protocol (433 MHz remotes and sensors).
class PulseProtocol : public Protocol {
public:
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

enum class Modulation : uint8_t { Fsk2, Gfsk };

// On-air format of a packet protocol, in physical units: the radio driver turns it into its own
// registers, so a protocol works on any chip. Packets are: preamble, 16-bit sync word, length byte,
// payload, optional CRC.
struct PacketFormat {
    Modulation modulation;
    uint32_t baudRate;       // Symbols per second on air (Manchester: two symbols per bit)
    uint32_t deviationHz;
    uint32_t rxBandwidthHz;  // Minimum receiver bandwidth: signal width + crystal error of both sides
    uint8_t preambleBytes;
    uint16_t syncWord;
    bool manchester;
    bool whitening;          // PN9 whitening done by the radio
    bool crc;                // CRC-16 added and checked by the radio: bad packets are dropped
    uint8_t maxLength;       // Longest payload accepted, length byte not counted
};

// Packet protocol: the radio handles preamble, sync word and framing (868 MHz FSK heaters).
class PacketProtocol : public Protocol {
public:
    virtual PacketFormat format() const = 0;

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

    // Devices that answer each packet: the hub sends one copy, waits this long for the answer, and
    // sends the next copy (up to repeatCount()) only when no packet acknowledges() it. 0: no answer.
    virtual uint32_t ackTimeoutMs() const { return 0; }
    virtual bool acknowledges(const Message &sent, const uint8_t *data, size_t size) const {
        (void) sent;
        (void) data;
        (void) size;
        return false;
    }
};

}  // namespace protocols
}  // namespace rf32
