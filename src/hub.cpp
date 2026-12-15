#include "rf32/hub.h"

#include "rf32/core/platform.h"

namespace rf32 {

namespace {
constexpr size_t kMaxPulsesPerPoll = 4096;
constexpr size_t kMaxPacketsPerPoll = 4;
}  // namespace

constexpr size_t Hub::kMaxProtocols;
constexpr size_t Hub::kMaxListeners;
constexpr uint32_t Hub::kDefaultRepeatFilterMs;

Result Hub::add(protocols::PulseProtocol &protocol, radio::PulseRadio &radio) {
    if (supports(protocol.id())) {
        return kInvalidParameters;
    }
    if (pulseCount_ >= kMaxProtocols) {
        return kFull;
    }
    pulse_[pulseCount_++] = {&protocol, &radio};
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

void Hub::setCallback(MessageCallback callback, void *context) {
    callback_ = callback;
    callbackContext_ = context;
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

Result Hub::begin() {
    Result first = kSuccess;

    for (size_t i = 0; i < pulseCount_; ++i) {
        bool seen = false;
        for (size_t j = 0; j < i; ++j) {
            seen = seen || pulse_[j].radio == pulse_[i].radio;
        }
        if (seen) {
            continue;
        }
        const Result ret = pulse_[i].radio->begin();
        if (ret != kSuccess) {
            RF32_LOG_ERROR("Pulse radio (%s) init failed (%d)", pulse_[i].protocol->name(), ret);
            first = first == kSuccess ? ret : first;
        }
        for (size_t j = i; j < pulseCount_; ++j) {
            if (pulse_[j].radio == pulse_[i].radio) {
                pulse_[j].protocol->reset();
            }
        }
    }

    for (size_t i = 0; i < packetCount_; ++i) {
        const Result ret = packet_[i].radio->begin(*packet_[i].protocol);
        packet_[i].ready = ret == kSuccess;
        if (ret != kSuccess) {
            RF32_LOG_ERROR("Packet radio (%s) init failed (%d)", packet_[i].protocol->name(), ret);
            first = first == kSuccess ? ret : first;
        }
    }
    return first;
}

size_t Hub::poll() {
    size_t reported = 0;
    Message message;

    for (size_t i = 0; i < pulseCount_; ++i) {
        radio::PulseRadio *radio = pulse_[i].radio;
        bool seen = false;
        for (size_t j = 0; j < i; ++j) {
            seen = seen || pulse_[j].radio == radio;
        }
        if (seen) {
            continue;
        }

        Pulse pulse;
        for (size_t n = 0; n < kMaxPulsesPerPoll && radio->readPulse(pulse); ++n) {
            for (size_t j = i; j < pulseCount_; ++j) {
                if (pulse_[j].radio == radio && pulse_[j].protocol->decode(pulse, message)) {
                    if (!isRepeat(message)) {
                        dispatch(message);
                        ++reported;
                    }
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
            RF32_LOG_DEBUG("%s RX %u bytes, rssi=%d dBm", packet_[i].protocol->name(), packet.length, packet.rssiDbm);
            RF32_LOG_BUFFER(packet.data, packet.length);
            if (packet_[i].protocol->decode(packet.data, packet.length, message) != kSuccess) {
                continue;
            }
            message.setRssi(packet.rssiDbm);
            if (!isRepeat(message)) {
                dispatch(message);
                ++reported;
            }
        }
    }
    return reported;
}

Result Hub::send(const Message &message) {
    for (size_t i = 0; i < pulseCount_; ++i) {
        if (pulse_[i].protocol->id() != message.protocol) {
            continue;
        }
        radio::PulseRadio *radio = pulse_[i].radio;
        const Result ret = radio->transmit(*pulse_[i].protocol, message);
        // Pulses received around the transmission are lost: drop the partial frames.
        for (size_t j = 0; j < pulseCount_; ++j) {
            if (pulse_[j].radio == radio) {
                pulse_[j].protocol->reset();
            }
        }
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
        uint8_t buffer[radio::kMaxPacketSize];
        size_t size = 0;
        Result ret = entry.protocol->encode(message, buffer, sizeof(buffer), size);
        if (ret != kSuccess) {
            return ret;
        }
        RF32_LOG_DEBUG("%s TX %u bytes", entry.protocol->name(), static_cast<unsigned>(size));
        RF32_LOG_BUFFER(buffer, size);
        const uint8_t repeat = entry.protocol->repeatCount(message);
        for (uint8_t r = 0; r < repeat; ++r) {
            if (r > 0) {
                time_delay_ms(entry.protocol->repeatGapMs());
            }
            ret = entry.radio->send(buffer, size);
            if (ret != kSuccess) {
                RF32_LOG_ERROR("%s TX failed (%d)", entry.protocol->name(), ret);
                return ret;
            }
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
    recentNext_ = static_cast<uint8_t>((recentNext_ + 1) % (sizeof(recent_) / sizeof(recent_[0])));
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
