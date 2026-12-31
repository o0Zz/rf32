#include "rf32/hub.h"

#include "rf32/platform/system.h"

namespace rf32 {

namespace {
constexpr size_t kMaxPulsesPerPoll = 4096;
constexpr size_t kMaxPacketsPerPoll = 4;
}  // namespace

constexpr size_t Hub::kMaxProtocols;
constexpr size_t Hub::kMaxListeners;
constexpr uint32_t Hub::kDefaultRepeatFilterMs;
constexpr size_t Hub::kRecentMessages;
constexpr size_t Hub::kTxQueueSize;

Result Hub::add(protocols::PulseProtocol &protocol, radio::PulseRadio &radio) {
    if (supports(protocol.id())) {
        return kInvalidParameters;
    }
    if (pulseCount_ >= kMaxProtocols) {
        return kFull;
    }
    pulse_[pulseCount_++] = {&protocol, &radio, false};
    return kSuccess;
}

Result Hub::add(protocols::PacketProtocol &protocol, radio::PacketRadio &radio) {
    if (supports(protocol.id())) {
        return kInvalidParameters;
    }
    for (size_t i = 0; i < packetCount_; ++i) {
        if (packet_[i].radio == &radio) {
            return kInvalidParameters;  // The radio already holds another configuration
        }
    }
    if (packetCount_ >= kMaxProtocols) {
        return kFull;
    }
    packet_[packetCount_++] = {&protocol, &radio, false};
    return kSuccess;
}

Result Hub::addListener(Listener &listener) {
    if (listenerCount_ >= kMaxListeners) {
        return kFull;
    }
    listeners_[listenerCount_++] = &listener;
    return kSuccess;
}

void Hub::removeListener(Listener &listener) {
    for (size_t i = 0; i < listenerCount_; ++i) {
        if (listeners_[i] == &listener) {
            for (size_t j = i + 1; j < listenerCount_; ++j) {
                listeners_[j - 1] = listeners_[j];
            }
            listeners_[--listenerCount_] = nullptr;
            return;
        }
    }
}

void Hub::setCallback(MessageCallback callback, void *context) {
    callback_ = callback;
    callbackContext_ = context;
}

void Hub::setPulseCallback(PulseCallback callback, void *context) {
    pulseCallback_ = callback;
    pulseCallbackContext_ = context;
}

void Hub::setPacketCallback(PacketCallback callback, void *context) {
    packetCallback_ = callback;
    packetCallbackContext_ = context;
}

bool Hub::supports(ProtocolId id) const {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (pulse_[i].protocol->id() == id) {
            return true;
        }
    }
    for (size_t i = 0; i < packetCount_; ++i) {
        if (packet_[i].protocol->id() == id) {
            return true;
        }
    }
    return false;
}

bool Hub::ready(ProtocolId id) const {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (pulse_[i].protocol->id() == id) {
            return pulse_[i].ready;
        }
    }
    for (size_t i = 0; i < packetCount_; ++i) {
        if (packet_[i].protocol->id() == id) {
            return packet_[i].ready;
        }
    }
    return false;
}

const protocols::Protocol *Hub::protocol(ProtocolId id) const {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (pulse_[i].protocol->id() == id) {
            return pulse_[i].protocol;
        }
    }
    for (size_t i = 0; i < packetCount_; ++i) {
        if (packet_[i].protocol->id() == id) {
            return packet_[i].protocol;
        }
    }
    return nullptr;
}

bool Hub::canSend(const Message &message) const {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (pulse_[i].protocol->id() == message.protocol) {
            return pulse_[i].protocol->validate(message) == kSuccess;
        }
    }
    for (size_t i = 0; i < packetCount_; ++i) {
        if (packet_[i].protocol->id() == message.protocol) {
            uint8_t buffer[radio::kMaxPacketSize];
            size_t size = 0;
            return packet_[i].protocol->encode(message, buffer, sizeof(buffer), size) == kSuccess;
        }
    }
    return false;
}

// Several protocols share a pulse radio: true for the first entry of each radio.
bool Hub::firstOnRadio(size_t index) const {
    for (size_t j = 0; j < index; ++j) {
        if (pulse_[j].radio == pulse_[index].radio) {
            return false;
        }
    }
    return true;
}

void Hub::resetDecoders(const radio::PulseRadio *radio) {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (pulse_[i].radio == radio) {
            pulse_[i].protocol->reset();
        }
    }
}

bool Hub::report(const Message &message) {
    if (isRepeat(message)) {
        return false;
    }
    dispatch(message);
    return true;
}

Result Hub::init() {
    Result first = kSuccess;

    for (size_t i = 0; i < pulseCount_; ++i) {
        if (!firstOnRadio(i)) {
            continue;
        }
        const Result ret = pulse_[i].radio->init();
        if (ret != kSuccess) {
            RF32_LOG_ERROR("Pulse radio (%s) init failed (%d)", pulse_[i].protocol->name(), ret);
            first = first == kSuccess ? ret : first;
        }
        for (size_t j = i; j < pulseCount_; ++j) {
            pulse_[j].ready = pulse_[j].radio == pulse_[i].radio ? ret == kSuccess : pulse_[j].ready;
        }
        resetDecoders(pulse_[i].radio);
    }

    for (size_t i = 0; i < packetCount_; ++i) {
        const Result ret = packet_[i].radio->init(*packet_[i].protocol);
        packet_[i].ready = ret == kSuccess;
        if (ret != kSuccess) {
            RF32_LOG_ERROR("Packet radio (%s) init failed (%d)", packet_[i].protocol->name(), ret);
            first = first == kSuccess ? ret : first;
        }
    }
    return first;
}

void Hub::uninit() {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (firstOnRadio(i)) {
            pulse_[i].radio->uninit();
        }
        pulse_[i].ready = false;
    }
    for (size_t i = 0; i < packetCount_; ++i) {
        packet_[i].radio->uninit();
        packet_[i].ready = false;
    }
    CriticalSection lock;
    txCount_ = 0;
}

Result Hub::queue(const Message &message) {
    if (!supports(message.protocol)) {
        return kNotSupported;
    }
    CriticalSection lock;
    if (txCount_ >= kTxQueueSize) {
        return kFull;
    }
    txQueue_[(txHead_ + txCount_) % kTxQueueSize] = message;
    ++txCount_;
    return kSuccess;
}

size_t Hub::poll() {
    // Queued transmissions first
    while (true) {
        Message pending;
        {
            CriticalSection lock;
            if (txCount_ == 0) {
                break;
            }
            pending = txQueue_[txHead_];
            txHead_ = static_cast<uint8_t>((txHead_ + 1) % kTxQueueSize);
            --txCount_;
        }
        const Result ret = send(pending);
        if (ret != kSuccess) {
            RF32_LOG_ERROR("Queued %s message not sent (%d)", protocolName(pending.protocol), ret);
        }
    }

    size_t reported = 0;
    Message message;

    for (size_t i = 0; i < pulseCount_; ++i) {
        if (!firstOnRadio(i)) {
            continue;
        }
        radio::PulseRadio *radio = pulse_[i].radio;
        Pulse pulse;
        for (size_t n = 0; n < kMaxPulsesPerPoll && radio->readPulse(pulse); ++n) {
            if (pulseCallback_) {
                pulseCallback_(*radio, pulse, pulseCallbackContext_);
            }
            bool decoded = false;
            for (size_t j = i; j < pulseCount_; ++j) {
                // Every decoder gets the pulse, the first one that completes a frame reports it
                if (pulse_[j].radio == radio && pulse_[j].protocol->decode(pulse, message) && !decoded) {
                    decoded = true;
                    reported += report(message) ? 1 : 0;
                }
            }
        }
    }

    for (size_t i = 0; i < packetCount_; ++i) {
        if (!packet_[i].ready) {
            continue;
        }
        radio::Packet packet;
        for (size_t n = 0; n < kMaxPacketsPerPoll && packet_[i].radio->receive(packet) == kSuccess; ++n) {
            if (decodePacket(packet_[i], packet, message) && report(message)) {
                ++reported;
            }
        }
    }
    return reported;
}

bool Hub::decodePacket(const PacketEntry &entry, const radio::Packet &packet, Message &message) {
    RF32_LOG_DEBUG("%s RX %u bytes, rssi=%d dBm", entry.protocol->name(), packet.length, packet.rssiDbm);
    RF32_LOG_BUFFER(packet.data, packet.length);
    if (packetCallback_) {
        packetCallback_(*entry.protocol, packet, packetCallbackContext_);
    }
    if (entry.protocol->decode(packet.data, packet.length, message) != kSuccess) {
        return false;
    }
    message.setRssi(packet.rssiDbm);
    return true;
}

bool Hub::waitForAck(const PacketEntry &entry, const Message &sent, uint32_t timeoutMs) {
    const uint32_t start = time_now_ms();
    while (time_elapsed_ms(start) < timeoutMs) {
        radio::Packet packet;
        if (entry.radio->receive(packet) != kSuccess) {
            time_delay_ms(2);
            continue;
        }
        Message message;
        if (decodePacket(entry, packet, message)) {
            report(message);  // The answer is a message too (e.g. the mode a heater applied)
        }
        if (entry.protocol->acknowledges(sent, packet.data, packet.length)) {
            RF32_LOG_INFO("%s acknowledged after %lu ms", entry.protocol->name(),
                          static_cast<unsigned long>(time_elapsed_ms(start)));
            return true;
        }
    }
    return false;
}

Result Hub::send(const Message &message) {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (pulse_[i].protocol->id() != message.protocol) {
            continue;
        }
        Result ret = pulse_[i].protocol->validate(message);
        if (ret != kSuccess) {
            return ret;
        }
        Message prepared = message;
        ret = pulse_[i].protocol->prepare(prepared);
        if (ret != kSuccess) {
            return ret;
        }
        radio::PulseRadio *radio = pulse_[i].radio;
        ret = radio->transmit(*pulse_[i].protocol, prepared);
        resetDecoders(radio);  // Pulses received around the transmission are lost: drop the partial frames
        if (ret != kSuccess) {
            RF32_LOG_ERROR("%s TX failed (%d)", pulse_[i].protocol->name(), ret);
        }
        return ret;
    }

    for (size_t i = 0; i < packetCount_; ++i) {
        PacketEntry &entry = packet_[i];
        if (entry.protocol->id() != message.protocol) {
            continue;
        }
        if (!entry.ready) {
            return kInvalidState;
        }
        Message prepared = message;
        Result ret = entry.protocol->prepare(prepared);
        if (ret != kSuccess) {
            return ret;
        }
        uint8_t buffer[radio::kMaxPacketSize];
        size_t size = 0;
        ret = entry.protocol->encode(prepared, buffer, sizeof(buffer), size);
        if (ret != kSuccess) {
            return ret;
        }
        RF32_LOG_DEBUG("%s TX %u bytes", entry.protocol->name(), static_cast<unsigned>(size));
        RF32_LOG_BUFFER(buffer, size);
        const uint8_t repeat = entry.protocol->repeatCount(message);
        const uint32_t ackMs = entry.protocol->ackTimeoutMs();
        for (uint8_t r = 0; r < repeat; ++r) {
            if (r > 0 && ackMs == 0) {
                time_delay_ms(entry.protocol->repeatGapMs());
            }
            ret = entry.radio->send(buffer, size);
            if (ret != kSuccess) {
                RF32_LOG_ERROR("%s TX failed (%d)", entry.protocol->name(), ret);
                return ret;
            }
            if (ackMs != 0 && waitForAck(entry, prepared, ackMs)) {
                return kSuccess;
            }
            if (ackMs != 0 && r + 1 < repeat) {
                RF32_LOG_INFO("%s not acknowledged, sent again", entry.protocol->name());
            }
        }
        if (ackMs != 0) {
            RF32_LOG_WARNING("%s: no acknowledgement after %u packets", entry.protocol->name(), repeat);
            return kTimeout;
        }
        return kSuccess;
    }
    return kNotSupported;
}

bool Hub::isRepeat(const Message &message) {
    if (repeatFilterMs_ == 0) {
        return false;
    }
    const uint32_t now = time_now_ms();
    for (Recent &recent : recent_) {
        if (recent.used && now - recent.timeMs < repeatFilterMs_ && sameContent(recent.message, message)) {
            recent.timeMs = now;  // Long bursts stay filtered
            return true;
        }
    }
    Recent &slot = recent_[recentNext_];
    recentNext_ = static_cast<uint8_t>((recentNext_ + 1) % kRecentMessages);
    slot.message = message;
    slot.timeMs = now;
    slot.used = true;
    return false;
}

void Hub::dispatch(const Message &message) {
    for (size_t i = 0; i < listenerCount_; ++i) {
        listeners_[i]->onMessage(message);
    }
    if (callback_) {
        callback_(message, callbackContext_);
    }
}

}  // namespace rf32
