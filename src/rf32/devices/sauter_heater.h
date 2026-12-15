#pragma once

#include "rf32/hub.h"

namespace rf32 {
namespace devices {

struct HeaterSettings {
    HeaterMode mode{HeaterMode::Off};
    float temperature{19.0f};  // Target temperature in Celsius
};

class HeaterInterface {
public:
    virtual ~HeaterInterface() = default;
    virtual Result setState(const HeaterSettings &settings) = 0;
    virtual Result getState(HeaterSettings &settings) = 0;
    virtual Result getRoomTemperature(float &temperature) = 0;
};

// Sauter heater driven like its original remote. Registers itself as a hub listener for its whole
// life: frames from the original remote (same id) update the state.
class SauterHeater : public HeaterInterface, public Listener {
public:
    SauterHeater(Hub &hub, uint32_t remoteId);
    ~SauterHeater() override;
    SauterHeater(const SauterHeater &) = delete;
    SauterHeater &operator=(const SauterHeater &) = delete;

    // False when the hub had no listener slot left: the state does not follow the original remote.
    bool listening() const { return listening_; }

    Result setState(const HeaterSettings &settings) override;
    Result getState(HeaterSettings &settings) override;
    Result getRoomTemperature(float &temperature) override;

    // Room temperature sent in each frame (unconfirmed, see README.md). Default 21.5 C.
    void setRoomTemperature(float temperature);

    void onMessage(const Message &message) override;

private:
    Hub &hub_;
    uint32_t remoteId_;
    HeaterSettings state_{};
    float roomTemperature_{0.0f};
    bool roomTemperatureKnown_{false};
    bool listening_{false};
};

}  // namespace devices
}  // namespace rf32
