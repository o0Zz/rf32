#pragma once

#include "rf32/hub.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/storage/settings.h"

// Device helpers: typed APIs on top of Hub::send() / Listener, one per kind of device.
// Anything they do can also be done with a raw Message (e.g. from MQTT).

namespace rf32 {
namespace devices {

// --- Heaters ---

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

// --- Somfy RTS ---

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

// --- Chacon DIO ---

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

// --- Seamaid pool light ---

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
