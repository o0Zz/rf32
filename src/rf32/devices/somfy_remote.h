#pragma once

#include "rf32/hub.h"
#include "rf32/protocols/somfy_rts.h"

namespace rf32 {
namespace devices {

// Virtual Somfy remote: a 24-bit address of your choice. The rolling code is handled by the SomfyRts
// protocol registered in the hub (give it the settings).
// Pairing: hold PROG on a remote already paired with the motor until it jogs, then call prog().
class SomfyRemote {
public:
    SomfyRemote(Hub &hub, uint32_t address) : hub_(hub), address_(address & 0xFFFFFF) {}

    Result up() { return send(protocols::SomfyButton::Up); }
    Result down() { return send(protocols::SomfyButton::Down); }
    Result stop() { return send(protocols::SomfyButton::My); }
    Result prog() { return send(protocols::SomfyButton::Prog); }
    // Gates and garage doors: open, stop or close in turn
    Result toggle() { return send(protocols::SomfyButton::Toggle); }
    Result send(protocols::SomfyButton button, uint8_t repeat = 0);

    uint32_t address() const { return address_; }

private:
    Hub &hub_;
    uint32_t address_;
};

}  // namespace devices
}  // namespace rf32
