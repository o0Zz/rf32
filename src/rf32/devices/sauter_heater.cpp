#include "rf32/devices/sauter_heater.h"

#include "rf32/protocols/sauter.h"

namespace rf32 {
namespace devices {

SauterHeater::SauterHeater(Hub &hub, uint32_t remoteId) : hub_(hub), remoteId_(remoteId) {
    listening_ = hub_.addListener(*this) == kSuccess;
}

SauterHeater::~SauterHeater() {
    hub_.removeListener(*this);
}

Result SauterHeater::setState(const HeaterSettings &settings) {
    if (settings.mode >= HeaterMode::Count) {
        return kInvalidParameters;
    }
    const float target = protocols::Sauter::quantize(settings.temperature);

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

}  // namespace devices
}  // namespace rf32
