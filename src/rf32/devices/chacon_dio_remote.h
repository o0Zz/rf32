#pragma once

#include "rf32/hub.h"

namespace rf32 {
namespace devices {

// Chacon DIO (HomeEasy) remote: plugs and switches.
class ChaconDioRemote {
public:
    ChaconDioRemote(Hub &hub, uint32_t senderId) : hub_(hub), senderId_(senderId) {}

    Result on(uint8_t unit) { return send(unit, true, false); }
    Result off(uint8_t unit) { return send(unit, false, false); }
    Result allOn() { return send(0, true, true); }
    Result allOff() { return send(0, false, true); }
    // Pairing: put the plug in learn mode (hold its button), then send on() for the unit.
    Result pair(uint8_t unit) { return on(unit); }

    Result send(uint8_t unit, bool on, bool group);

private:
    Hub &hub_;
    uint32_t senderId_;
};

}  // namespace devices
}  // namespace rf32
