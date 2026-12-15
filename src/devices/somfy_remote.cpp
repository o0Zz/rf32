#include "rf32/devices/somfy_remote.h"

#include <stdio.h>

#include "rf32/core/platform.h"

namespace rf32 {
namespace devices {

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

}  // namespace devices
}  // namespace rf32
