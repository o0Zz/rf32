#pragma once

#include <stdint.h>

namespace heater_lib {

enum class HeaterMode : uint8_t {
    Off = 0,
    Comfort,
    Eco,
    Boost,
    Count
};

struct HeaterSettings {
    HeaterMode mode{HeaterMode::Off};
    float temperature{19.0f};  // Target temperature in Celsius
};

}  // namespace heater_lib
