#include "rf32/devices/somfy_remote.h"

namespace rf32 {
namespace devices {

Result SomfyRemote::send(protocols::SomfyButton button, uint8_t repeat) {
    Message message;
    message.protocol = ProtocolId::SomfyRts;
    message.address = address_;
    message.command = Command::Raw;
    message.rawCommand = static_cast<uint8_t>(button);
    message.rollingCode = 0;  // Next code, from the protocol settings
    message.repeat = repeat;
    return hub_.send(message);
}

}  // namespace devices
}  // namespace rf32
