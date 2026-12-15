#pragma once

#include "rf32/hub.h"
#include "rf32/protocols/seamaid.h"

namespace rf32 {
namespace devices {

// Seamaid pool light.
class SeamaidLight {
public:
    explicit SeamaidLight(Hub &hub, uint16_t address = protocols::Seamaid::kDefaultAddress)
        : hub_(hub), address_(address) {}

    Result on() { return send(protocols::SeamaidCode::On); }
    Result off() { return send(protocols::SeamaidCode::Off); }
    Result send(protocols::SeamaidCode code);

private:
    Hub &hub_;
    uint16_t address_;
};

}  // namespace devices
}  // namespace rf32
