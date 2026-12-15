#include "rf32/devices/devices.h"

#include <stdio.h>

#include "rf32/core/platform.h"
#include "rf32/protocols/sauter.h"

namespace rf32 {
namespace devices {

// --- SauterHeater ---

SauterHeater::SauterHeater(Hub &hub, uint32_t remoteId) : hub_(hub), remoteId_(remoteId) {
    hub_.addListener(*this);
}

Result SauterHeater::setState(const HeaterSettings &settings) {
    if (settings.mode >= HeaterMode::Count) {
        return kInvalidParameters;
    }
    float target = settings.temperature;
    if (target < protocols::Sauter::kMinTemperature) {
        target = protocols::Sauter::kMinTemperature;
    } else if (target > protocols::Sauter::kMaxTemperature) {
        target = protocols::Sauter::kMaxTemperature;
    }
    target = static_cast<float>(static_cast<int>(target * 2.0f + 0.5f)) / 2.0f;  // 0.5 C steps

    Message message;
    message.protocol = ProtocolId::Sauter;
    message.address = remoteId_;
    message.command = Command::SetHeater;
    message.heaterMode = settings.mode;
    if (settings.mode != HeaterMode::Off) {
        message.setSetpoint(target);
    }
    if (roomTemperatureKnown_) {
        message.setTemperature(roomTemperature_);
    }

    const Result ret = hub_.send(message);
    if (ret != kSuccess) {
        return ret;
    }
    state_.mode = settings.mode;
    if (settings.mode != HeaterMode::Off) {
        state_.temperature = target;
    }
    return kSuccess;
}

Result SauterHeater::getState(HeaterSettings &settings) {
    settings = state_;
    return kSuccess;
}

Result SauterHeater::getRoomTemperature(float &temperature) {
    if (!roomTemperatureKnown_) {
        return kNoData;
    }
    temperature = roomTemperature_;
    return kSuccess;
}

void SauterHeater::setRoomTemperature(float temperature) {
    roomTemperature_ = temperature < 0.0f ? 0.0f : temperature;
    roomTemperatureKnown_ = true;
}

void SauterHeater::onMessage(const Message &message) {
    if (message.protocol != ProtocolId::Sauter || message.address != remoteId_ ||
        message.command != Command::SetHeater) {
        return;
    }
    state_.mode = message.heaterMode;
    if (message.has(field::kSetpoint)) {
        state_.temperature = message.setpoint;
    }
    if (message.has(field::kTemperature)) {
        roomTemperature_ = message.temperature;
        roomTemperatureKnown_ = true;
    }
}

// --- SomfyRemote ---

SomfyRemote::SomfyRemote(Hub &hub, uint32_t address, storage::Settings &settings, uint16_t firstCode)
    : hub_(hub), address_(address & 0xFFFFFF), settings_(settings), firstCode_(firstCode) {}

void SomfyRemote::settingsKey(uint32_t address, char (&key)[12]) {
    snprintf(key, sizeof(key), "rts_%06lX", static_cast<unsigned long>(address & 0xFFFFFF));
}

uint16_t SomfyRemote::nextRollingCode() const {
    char key[12];
    settingsKey(address_, key);
    return static_cast<uint16_t>(settings_.getInt32(key, firstCode_));
}

Result SomfyRemote::send(protocols::SomfyButton button, uint8_t repeat) {
    const uint16_t code = nextRollingCode();
    // Save first: a reboot during the transmission must not reuse the code.
    char key[12];
    settingsKey(address_, key);
    Result ret = settings_.setInt32(key, static_cast<uint16_t>(code + 1));
    if (ret != kSuccess) {
        RF32_LOG_ERROR("Somfy 0x%06lX: rolling code not saved (%d)", static_cast<unsigned long>(address_), ret);
        return ret;
    }

    Message message;
    message.protocol = ProtocolId::SomfyRts;
    message.address = address_;
    message.command = Command::Raw;
    message.rawCommand = static_cast<uint8_t>(button);
    message.rollingCode = code;
    message.repeat = repeat;
    return hub_.send(message);
}

// --- ChaconDioRemote ---

Result ChaconDioRemote::send(uint8_t unit, bool on, bool group) {
    Message message;
    message.protocol = ProtocolId::ChaconDio;
    message.address = senderId_;
    message.unit = unit;
    message.group = group;
    message.command = on ? Command::On : Command::Off;
    return hub_.send(message);
}

// --- SeamaidLight ---

Result SeamaidLight::send(protocols::SeamaidCode code) {
    Message message;
    message.protocol = ProtocolId::Seamaid;
    message.address = address_;
    message.command = Command::Raw;
    message.rawCommand = static_cast<uint8_t>(code);
    return hub_.send(message);
}

}  // namespace devices
}  // namespace rf32
