#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"
#include "rf32/core/result.h"
#include "rf32/protocols/protocol.h"
#include "rf32/radio/radio.h"

namespace rf32 {

// Receives every decoded message.
class Listener {
public:
    virtual ~Listener() = default;
    virtual void onMessage(const Message &message) = 0;
};

using MessageCallback = void (*)(const Message &message, void *context);
// Every pulse a pulse radio captures, before the decoders: raw dumps, unknown remotes.
using PulseCallback = void (*)(const radio::PulseRadio &radio, const Pulse &pulse, void *context);
// Every packet a packet radio receives, before its protocol decodes it: sniffing, unknown frames.
using PacketCallback = void (*)(const protocols::PacketProtocol &protocol, const radio::Packet &packet, void *context);

#ifndef RF32_TX_QUEUE_SIZE
#define RF32_TX_QUEUE_SIZE 4
#endif

// Central object, like an RFXCOM box: protocols are registered on radios, then
//  - poll() decodes what the radios hear and reports Message objects to the listeners,
//  - send() encodes a Message with its protocol and transmits it on the right radio.
//
// No dynamic allocation, no task: call poll() from the application loop (every 10-20 ms).
// Threads: everything runs in the thread that calls poll(), except queue(), which any task may call
// (e.g. an MQTT callback).
class Hub {
public:
    static constexpr size_t kMaxProtocols = 32;
    static constexpr size_t kMaxListeners = 8;
    static constexpr uint32_t kDefaultRepeatFilterMs = 600;
    static constexpr size_t kRecentMessages = 8;  // Messages remembered by the repeat filter
    static constexpr size_t kTxQueueSize = RF32_TX_QUEUE_SIZE;

    // Registers a protocol on a radio. One protocol per id. When several protocols decode the same
    // frame, the first one added reports it: add the specific ones first (Arc before Pt2262).
    Result add(protocols::PulseProtocol &protocol, radio::PulseRadio &radio);
    // Packet radios hold one configuration: one packet protocol per radio.
    Result add(protocols::PacketProtocol &protocol, radio::PacketRadio &radio);

    Result addListener(Listener &listener);
    void removeListener(Listener &listener);  // Before the listener is destroyed
    void setCallback(MessageCallback callback, void *context = nullptr);
    // Called from poll() with every captured pulse (decoding still runs). nullptr to stop.
    void setPulseCallback(PulseCallback callback, void *context = nullptr);
    // Called from poll() with every received packet, decoded or not (decoding still runs). nullptr to stop.
    void setPacketCallback(PacketCallback callback, void *context = nullptr);

    // Remotes and sensors repeat each frame several times: identical messages within this
    // window are reported once. 0 reports every copy.
    void setRepeatFilter(uint32_t windowMs) { repeatFilterMs_ = windowMs; }

    // Initialises every radio. Keeps going when one fails, returns the first error.
    Result init();
    // Stops every radio (low-power state, pins released). Messages still queued are dropped.
    void uninit();

    // Processes what the radios received. Returns the number of messages reported.
    size_t poll();

    // Encodes and transmits. kNotSupported when no registered protocol has this id.
    // Blocks for the transmission time (up to ~1 s for Somfy RTS). Same thread as poll().
    Result send(const Message &message);

    // Thread-safe: stores the message, the next poll() sends it. kFull when kTxQueueSize messages
    // are already waiting, kNotSupported for an unregistered protocol. Send errors are logged.
    Result queue(const Message &message);

    bool supports(ProtocolId id) const;
    // True when the protocol is registered and its radio started (init()).
    bool ready(ProtocolId id) const;
    // The registered protocol, nullptr when not registered (its capabilities(), name()...).
    const protocols::Protocol *protocol(ProtocolId id) const;
    // True when send() would accept the message (registered protocol, valid content: a Sauter remote
    // that is learned...). Nothing sent, no state changed.
    bool canSend(const Message &message) const;

private:
    struct PulseEntry {
        protocols::PulseProtocol *protocol;
        radio::PulseRadio *radio;
        bool ready;
    };
    struct PacketEntry {
        protocols::PacketProtocol *protocol;
        radio::PacketRadio *radio;
        bool ready;
    };
    struct Recent {
        Message message;
        uint32_t timeMs;
        bool used;
    };

    bool firstOnRadio(size_t index) const;
    void resetDecoders(const radio::PulseRadio *radio);
    bool report(const Message &message);  // false when filtered as a repeat
    // Packet callback, then decode. False when the protocol does not decode it.
    bool decodePacket(const PacketEntry &entry, const radio::Packet &packet, Message &message);
    // Reads and reports packets until one acknowledges `sent` or timeoutMs passes.
    bool waitForAck(const PacketEntry &entry, const Message &sent, uint32_t timeoutMs);
    void dispatch(const Message &message);
    bool isRepeat(const Message &message);

    PulseEntry pulse_[kMaxProtocols]{};
    size_t pulseCount_{0};
    PacketEntry packet_[kMaxProtocols]{};
    size_t packetCount_{0};
    Listener *listeners_[kMaxListeners]{};
    size_t listenerCount_{0};
    MessageCallback callback_{nullptr};
    void *callbackContext_{nullptr};
    PulseCallback pulseCallback_{nullptr};
    void *pulseCallbackContext_{nullptr};
    PacketCallback packetCallback_{nullptr};
    void *packetCallbackContext_{nullptr};
    uint32_t repeatFilterMs_{kDefaultRepeatFilterMs};
    Recent recent_[kRecentMessages]{};
    uint8_t recentNext_{0};
    Message txQueue_[kTxQueueSize]{};
    uint8_t txHead_{0};   // Next message to send
    uint8_t txCount_{0};  // Messages waiting
};

}  // namespace rf32
