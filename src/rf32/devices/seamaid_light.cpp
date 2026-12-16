#include "rf32/devices/seamaid_light.h"

namespace rf32 {
namespace devices {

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
