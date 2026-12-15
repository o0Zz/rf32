#pragma once

#include "rf32/hub.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/storage/settings.h"

namespace rf32 {
namespace devices {

// Virtual Somfy remote. Each send increments the rolling code, saved in the settings under
// "rts_<address>" (e.g. "rts_1A2B3C") before the transmission.
// Pairing: hold PROG on a remote already paired with the motor until it jogs, then call prog().
class SomfyRemote {
public:
    SomfyRemote(Hub &hub, uint32_t address, storage::Settings &settings, uint16_t firstCode = 1);

    Result up() { return send(protocols::SomfyButton::Up); }
    Result down() { return send(protocols::SomfyButton::Down); }
    Result stop() { return send(protocols::SomfyButton::My); }
    Result prog() { return send(protocols::SomfyButton::Prog); }
    // Gates and garage doors: open, stop or close in turn
    Result toggle() { return send(protocols::SomfyButton::Toggle); }
    Result send(protocols::SomfyButton button, uint8_t repeat = 0);

    uint32_t address() const { return address_; }
    uint16_t nextRollingCode() const;
    static void settingsKey(uint32_t address, char (&key)[12]);

private:
    Hub &hub_;
    uint32_t address_;
    storage::Settings &settings_;
    uint16_t firstCode_;
};

}  // namespace devices
}  // namespace rf32
