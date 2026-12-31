#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"
#include "rf32/hub.h"

namespace rf32 {
namespace bridge {

// Home Assistant over MQTT: discovery, states and commands of the devices the gateway hears.
//
// Each device appears in Home Assistant the first time a message of it is received, from the
// protocols registered in the hub only. The entity comes from the message, no protocol name here:
//  - heater (SetHeater) the gateway can command (Hub::canSend: a learned Sauter remote): climate entity, modes off / heat, presets comfort / eco / boost, setpoint,
//    room temperature. The state follows the remote and the heater acknowledgements;
//  - On / Off from a remote, for a protocol that sends On and Off: switch, its state follows the
//    real remote too;
//  - sensor readings (no command): one sensor per value (temperature, humidity, rain, wind, battery,
//    signal strength).
//
// Topics, with base the gateway topic ("rf32") and the device id <protocol>_<address hex>[_<unit>]:
//  - <prefix>/<component>/<base>_<device>[_<value>]/config: discovery (retained),
//  - <base>/<device>/state: state (retained), JSON for climates and sensors, ON / OFF for switches,
//  - <base>/<device>/<mode|preset|temperature|power>/set: commands (subscribe to commandFilter()),
//  - <base>/status: availability ("online" / "offline", published by the MQTT link).
//
// No heap: devices in a fixed table. Not thread safe: messages, commands and connected() from one task.
class HomeAssistant : public Listener {
public:
    using Publish = void (*)(const char *topic, const char *payload, bool retain, void *context);
    // Name of a device in Home Assistant (e.g. the name given on the web page), false: default
    // "<protocol> <address>".
    using NameLookup = bool (*)(const Message &device, char *name, size_t size, void *context);

    static constexpr size_t kMaxDevices = 48;
    static constexpr size_t kMaxTopic = 32;  // base and prefix
    static constexpr float kDefaultSetpoint = 19.0f;

    HomeAssistant(Hub &hub, Publish publish, void *context = nullptr);

    void setTopics(const char *base, const char *prefix = "homeassistant");
    void setNames(NameLookup lookup, void *context = nullptr);
    // "<base>/+/+/set"
    const char *commandFilter() const { return commandFilter_; }

    // Received messages (Hub::addListener): announces new devices, publishes states.
    void onMessage(const Message &message) override;
    // A device known without a message yet (a learned remote): announced with its default state.
    // Again for a known device: announced again (new name).
    void announce(const Message &device);
    // Removes a device from Home Assistant (empty retained configs).
    void forget(const Message &device);
    // MQTT (re)connected: announces every known device again with its last state.
    void connected();
    // A message on commandFilter(): false when the topic is not a command of a known device.
    bool command(const char *topic, const char *payload);

    size_t deviceCount() const { return count_; }

private:
    enum class Kind : uint8_t { Climate, Switch, Sensor, BinarySensor };
    struct Device {
        ProtocolId protocol;
        uint32_t address;
        uint8_t unit;
        Kind kind;
        uint32_t fields;  // Sensor values announced
        bool on;          // Switch
        HeaterMode mode;  // Climate: current mode, last heating mode, setpoint, room temperature
        HeaterMode preset;
        float setpoint;
        float roomTemperature;
        bool hasRoomTemperature;
    };

    bool kindOf(const Message &message, Kind &kind) const;
    Device *find(const Message &message, Kind kind);
    Device *add(const Message &message, Kind kind);
    void deviceId(const Device &device, char (&id)[40]) const;
    void topic(char (&out)[96], const Device &device, const char *suffix) const;
    void update(Device &device, const Message &message);
    void publishConfig(Device &device, uint32_t newFields);
    void publishState(const Device &device);  // Climates and switches
    void sensorState(const Device &device, const Message &message);
    void sensorConfig(const Device &device, const char *value, const char *component, const char *extra);
    void beginConfig(const Device &device, const char *value);
    void sendHeater(Device &device, HeaterMode mode);

    Hub &hub_;
    Publish publish_;
    void *context_;
    NameLookup names_{nullptr};
    void *namesContext_{nullptr};
    char base_[kMaxTopic + 1]{"rf32"};
    char prefix_[kMaxTopic + 1]{"homeassistant"};
    char commandFilter_[kMaxTopic + 12]{"rf32/+/+/set"};
    Device devices_[kMaxDevices];
    size_t count_{0};
    char payload_[1536];  // Discovery configs, the largest payload
};

}  // namespace bridge
}  // namespace rf32
