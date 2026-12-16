#include "rf32/devices/chacon_dio_remote.h"

namespace rf32 {
namespace devices {

Result ChaconDioRemote::send(uint8_t unit, bool on, bool group) {
    Message message;
    message.protocol = ProtocolId::ChaconDio;
    message.address = senderId_;
    message.unit = unit;
    message.group = group;
    message.command = on ? Command::On : Command::Off;
    return hub_.send(message);
}

}  // namespace devices
}  // namespace rf32
