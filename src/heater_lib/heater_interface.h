#pragma once

#include "heater_lib/result.h"
#include "heater_lib/heater_types.h"

namespace heater_lib {

class HeaterInterface {
public:
    virtual ~HeaterInterface() = default;

    virtual Result init() = 0;
    virtual Result setState(const HeaterSettings &settings) = 0;
    virtual Result getState(HeaterSettings &settings) = 0;
    virtual Result getRoomTemperature(float &temperature) = 0;

    // Process incoming radio traffic (e.g. frames sent by the original remote).
    // Call it often from the application loop. Returns kSuccess when the state changed,
    // kNoData when nothing was received.
    virtual Result poll() = 0;
};

}  // namespace heater_lib
