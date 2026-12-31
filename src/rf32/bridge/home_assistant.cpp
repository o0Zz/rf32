#include "rf32/bridge/home_assistant.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rf32/core/json_writer.h"
#include "rf32/platform/system.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace bridge {

namespace {

// Sensor values: message field, key in the state JSON, discovery suffix and entity settings.
struct SensorValue {
    uint32_t field;
    const char *key;
    const char *component;
    const char *extra;  // ,"name":... and the rest of the entity config
};

const SensorValue kSensorValues[] = {
    {field::kTemperature, "temperature", "sensor",
     ",\"name\":\"Temperature\",\"device_class\":\"temperature\",\"unit_of_measurement\":\"\\u00b0C\","
     "\"state_class\":\"measurement\""},
    {field::kHumidity, "humidity", "sensor",
     ",\"name\":\"Humidity\",\"device_class\":\"humidity\",\"unit_of_measurement\":\"%\",\"state_class\":\"measurement\""},
    {field::kRain, "rain", "sensor",
     ",\"name\":\"Rain\",\"device_class\":\"precipitation\",\"unit_of_measurement\":\"mm\","
     "\"state_class\":\"total_increasing\""},
    {field::kWind, "wind_speed", "sensor",
     ",\"name\":\"Wind speed\",\"device_class\":\"wind_speed\",\"unit_of_measurement\":\"m/s\","
     "\"state_class\":\"measurement\""},
    {field::kWind, "wind_gust", "sensor",
     ",\"name\":\"Wind gust\",\"device_class\":\"wind_speed\",\"unit_of_measurement\":\"m/s\","
     "\"state_class\":\"measurement\""},
    {field::kWind, "wind_direction", "sensor",
     ",\"name\":\"Wind direction\",\"unit_of_measurement\":\"\\u00b0\",\"icon\":\"mdi:compass\""},
    {field::kTemperature2, "temperature_2", "sensor",
     ",\"name\":\"Temperature 2\",\"device_class\":\"temperature\",\"unit_of_measurement\":\"\\u00b0C\","
     "\"state_class\":\"measurement\""},
    {field::kPressure, "pressure", "sensor",
     ",\"name\":\"Pressure\",\"device_class\":\"atmospheric_pressure\",\"unit_of_measurement\":\"hPa\","
     "\"state_class\":\"measurement\""},
    {field::kUv, "uv", "sensor",
     ",\"name\":\"UV index\",\"unit_of_measurement\":\"UV index\",\"icon\":\"mdi:weather-sunny-alert\","
     "\"state_class\":\"measurement\""},
    {field::kPower, "power", "sensor",
     ",\"name\":\"Power\",\"device_class\":\"power\",\"unit_of_measurement\":\"W\",\"state_class\":\"measurement\""},
    {field::kEnergy, "energy", "sensor",
     ",\"name\":\"Energy\",\"device_class\":\"energy\",\"unit_of_measurement\":\"kWh\","
     "\"state_class\":\"total_increasing\""},
    {field::kBattery, "battery_low", "binary_sensor",
     ",\"name\":\"Battery\",\"device_class\":\"battery\",\"payload_on\":true,\"payload_off\":false"},
    {field::kRssi, "rssi", "sensor",
     ",\"name\":\"Signal\",\"device_class\":\"signal_strength\",\"unit_of_measurement\":\"dBm\","
     "\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\",\"enabled_by_default\":false"},
};

constexpr uint32_t kSensorFields = field::kTemperature | field::kHumidity | field::kRain | field::kWind |
                                   field::kTemperature2 | field::kPressure | field::kUv | field::kPower |
                                   field::kEnergy | field::kBattery;

const char *kPresets[] = {"comfort", "eco", "boost"};  // Heater modes but off, in HeaterMode order

void copy(char *out, size_t size, const char *text) {
    snprintf(out, size, "%s", text ? text : "");
}

}  // namespace

HomeAssistant::HomeAssistant(Hub &hub, Publish publish, void *context)
    : hub_(hub), publish_(publish), context_(context) {}

void HomeAssistant::setTopics(const char *base, const char *prefix) {
    copy(base_, sizeof(base_), base);
    copy(prefix_, sizeof(prefix_), prefix);
    snprintf(commandFilter_, sizeof(commandFilter_), "%s/+/+/set", base_);
}

void HomeAssistant::setNames(NameLookup lookup, void *context) {
    names_ = lookup;
    namesContext_ = context;
}

bool HomeAssistant::kindOf(const Message &message, Kind &kind) const {
    const protocols::Protocol *protocol = hub_.protocol(message.protocol);
    if (!protocol) {
        return false;  // Protocol not enabled
    }
    if (message.command == Command::SetHeater) {
        // Only the heaters the gateway can command: a Sauter remote that is learned, not a neighbour's
        kind = Kind::Climate;
        Message command = message;
        command.unit = 0;
        if (command.heaterMode >= HeaterMode::Count) {
            command.heaterMode = HeaterMode::Off;
        }
        return hub_.canSend(command);
    }
    if ((message.command == Command::On || message.command == Command::Off) && !message.group) {
        const uint16_t onOff = protocols::commandBit(Command::On) | protocols::commandBit(Command::Off);
        // A device the gateway can command back is a switch; one of a receive-only protocol (door
        // sensor) a binary sensor. Doorbells (On only, can send) are not announced.
        const uint16_t commands = protocol->capabilities().commands;
        kind = commands == 0 ? Kind::BinarySensor : Kind::Switch;
        return commands == 0 || (commands & onOff) == onOff;
    }
    kind = Kind::Sensor;
    return message.command == Command::None && (message.fields & kSensorFields) != 0;
}

HomeAssistant::Device *HomeAssistant::find(const Message &message, Kind kind) {
    // Heaters: one device per remote, whatever the unit (Sauter remote frames and acknowledgements)
    const bool unitMatters = kind != Kind::Climate;
    for (size_t i = 0; i < count_; ++i) {
        Device &d = devices_[i];
        if (d.protocol == message.protocol && d.address == message.address && d.kind == kind &&
            (!unitMatters || d.unit == message.unit)) {
            return &d;
        }
    }
    return nullptr;
}

HomeAssistant::Device *HomeAssistant::add(const Message &message, Kind kind) {
    if (count_ >= kMaxDevices) {
        RF32_LOG_WARNING("Home Assistant: %u devices, %s %lX not added", static_cast<unsigned>(kMaxDevices),
                         protocolName(message.protocol), static_cast<unsigned long>(message.address));
        return nullptr;
    }
    Device &d = devices_[count_++];
    d = Device{message.protocol,
               message.address,
               kind == Kind::Climate ? static_cast<uint8_t>(0) : message.unit,
               kind,
               0,
               false,
               HeaterMode::Off,
               HeaterMode::Comfort,
               kDefaultSetpoint,
               0.0f,
               false};
    return &d;
}

void HomeAssistant::deviceId(const Device &device, char (&id)[40]) const {
    const bool withUnit = device.kind == Kind::Switch || device.kind == Kind::BinarySensor || device.unit != 0;
    if (withUnit) {
        snprintf(id, sizeof(id), "%s_%lX_%u", protocolName(device.protocol), static_cast<unsigned long>(device.address),
                 device.unit);
    } else {
        snprintf(id, sizeof(id), "%s_%lX", protocolName(device.protocol), static_cast<unsigned long>(device.address));
    }
}

void HomeAssistant::topic(char (&out)[96], const Device &device, const char *suffix) const {
    char id[40];
    deviceId(device, id);
    snprintf(out, sizeof(out), "%s/%s/%s", base_, id, suffix);
}

void HomeAssistant::onMessage(const Message &message) {
    Kind kind;
    if (!kindOf(message, kind)) {
        return;
    }
    Device *device = find(message, kind);
    const bool isNew = device == nullptr;
    if (isNew) {
        device = add(message, kind);
        if (!device) {
            return;
        }
    }
    const uint32_t newFields = kind == Kind::Sensor ? (message.fields & (kSensorFields | field::kRssi)) & ~device->fields
                                                    : 0;
    update(*device, message);
    if (isNew || newFields != 0) {
        publishConfig(*device, newFields);
    }
    if (kind == Kind::Sensor) {
        sensorState(*device, message);
    } else {
        publishState(*device);
    }
}

void HomeAssistant::sensorState(const Device &device, const Message &message) {
    char state[192];
    JsonWriter json(state, sizeof(state));
    json.add("{\"rssi\":%d", message.rssiDbm);
    if (message.has(field::kTemperature)) {
        json.addNumber("temperature", message.temperature, true);
    }
    if (message.has(field::kHumidity)) {
        json.addNumber("humidity", message.humidity, false);
    }
    if (message.has(field::kRain)) {
        json.addNumber("rain", message.rainMm, true);
    }
    if (message.has(field::kWind)) {
        json.addNumber("wind_speed", message.windSpeed, true);
        json.addNumber("wind_gust", message.windGust, true);
        json.add(",\"wind_direction\":%u", message.windDirection);
    }
    if (message.has(field::kTemperature2)) {
        json.addNumber("temperature_2", message.temperature2, true);
    }
    if (message.has(field::kPressure)) {
        json.addNumber("pressure", message.pressure, true);
    }
    if (message.has(field::kUv)) {
        json.addNumber("uv", message.uv, true);
    }
    if (message.has(field::kPower)) {
        json.addNumber("power", message.power, true);
    }
    if (message.has(field::kEnergy)) {
        json.addNumber("energy", message.energy, true);
    }
    if (message.has(field::kBattery)) {
        json.add(",\"battery_low\":%s", message.batteryLow ? "true" : "false");
    }
    json.add("}");
    char stateTopic[96];
    topic(stateTopic, device, "state");
    publish_(stateTopic, state, true, context_);
}

void HomeAssistant::update(Device &device, const Message &message) {
    switch (device.kind) {
        case Kind::Switch:
        case Kind::BinarySensor:
            device.on = message.command == Command::On;
            break;
        case Kind::Climate:
            if (message.heaterMode < HeaterMode::Count) {
                device.mode = message.heaterMode;
                device.preset = message.heaterMode != HeaterMode::Off ? message.heaterMode : device.preset;
            }
            if (message.has(field::kSetpoint)) {
                device.setpoint = message.setpoint;
            }
            if (message.has(field::kTemperature)) {
                device.roomTemperature = message.temperature;
                device.hasRoomTemperature = true;
            }
            break;
        case Kind::Sensor:
            break;
    }
}

void HomeAssistant::announce(const Message &message) {
    Kind kind;
    if (!kindOf(message, kind)) {
        return;
    }
    Device *device = find(message, kind);
    if (!device) {
        device = add(message, kind);
        if (!device) {
            return;
        }
        update(*device, message);
        if (device->kind == Kind::Climate && !message.has(field::kSetpoint)) {
            device->setpoint = kDefaultSetpoint;
        }
    }
    publishConfig(*device, kind == Kind::Sensor ? message.fields & (kSensorFields | field::kRssi) : 0);
    publishState(*device);
}

void HomeAssistant::connected() {
    // The gateway itself: the device the others are attached to, connected while online
    char configTopic[128];
    JsonWriter json(payload_, sizeof(payload_));
    json.add("{\"unique_id\":\"%s_gateway\",\"name\":null,\"device_class\":\"connectivity\","
             "\"entity_category\":\"diagnostic\",\"state_topic\":\"%s/status\",\"payload_on\":\"online\","
             "\"payload_off\":\"offline\",\"device\":{\"identifiers\":[\"%s\"],\"name\":\"rf32 Gateway %s\","
             "\"manufacturer\":\"rf32\",\"model\":\"rf32 Gateway\"}}",
             base_, base_, base_, base_);
    snprintf(configTopic, sizeof(configTopic), "%s/binary_sensor/%s_gateway/config", prefix_, base_);
    publish_(configTopic, payload_, true, context_);
    for (size_t i = 0; i < count_; ++i) {
        publishConfig(devices_[i], 0);
        publishState(devices_[i]);
    }
}

void HomeAssistant::beginConfig(const Device &device, const char *value) {
    char id[40];
    deviceId(device, id);
    char name[48];
    Message sample;
    sample.protocol = device.protocol;
    sample.address = device.address;
    sample.unit = device.unit;
    if (!names_ || !names_(sample, name, sizeof(name), namesContext_) || name[0] == '\0') {
        if (device.kind == Kind::Switch || device.kind == Kind::BinarySensor || device.unit != 0) {
            snprintf(name, sizeof(name), "%s %lX %u", protocolName(device.protocol),
                     static_cast<unsigned long>(device.address), device.unit);
        } else {
            snprintf(name, sizeof(name), "%s %lX", protocolName(device.protocol),
                     static_cast<unsigned long>(device.address));
        }
    }
    JsonWriter json(payload_, sizeof(payload_));
    json.add("{\"unique_id\":\"%s_%s%s%s\",\"device\":{\"identifiers\":[\"%s_%s\"],\"name\":\"", base_, id,
             value ? "_" : "", value ? value : "", base_, id);
    json.addEscaped(name);
    json.add("\",\"manufacturer\":\"rf32\",\"model\":\"%s\",\"via_device\":\"%s\"},\"availability_topic\":\"%s/status\"",
             protocolName(device.protocol), base_, base_);
    if (device.kind != Kind::Climate) {  // Climates have one state topic per value
        json.add(",\"state_topic\":\"%s/%s/state\"", base_, id);
    }
}

void HomeAssistant::sensorConfig(const Device &device, const char *value, const char *component, const char *extra) {
    char id[40];
    deviceId(device, id);
    beginConfig(device, value);
    JsonWriter json(payload_ + strlen(payload_), sizeof(payload_) - strlen(payload_));
    json.add("%s,\"value_template\":\"{{ value_json.%s }}\"}", extra, value);
    char configTopic[128];
    snprintf(configTopic, sizeof(configTopic), "%s/%s/%s_%s_%s/config", prefix_, component, base_, id, value);
    publish_(configTopic, payload_, true, context_);
}

void HomeAssistant::publishConfig(Device &device, uint32_t newFields) {
    char id[40];
    deviceId(device, id);
    char configTopic[128];
    if (device.kind == Kind::Sensor) {
        device.fields |= newFields;
        for (const SensorValue &v : kSensorValues) {
            // On (re)connection (newFields 0) every announced value again, otherwise the new ones
            if ((device.fields & v.field) && (newFields == 0 || (newFields & v.field))) {
                sensorConfig(device, v.key, v.component, v.extra);
            }
        }
        return;
    }

    beginConfig(device, nullptr);
    JsonWriter json(payload_ + strlen(payload_), sizeof(payload_) - strlen(payload_));
    if (device.kind == Kind::Switch) {
        json.add(",\"name\":null,\"command_topic\":\"%s/%s/power/set\",\"payload_on\":\"ON\",\"payload_off\":\"OFF\"}",
                 base_, id);
        snprintf(configTopic, sizeof(configTopic), "%s/switch/%s_%s/config", prefix_, base_, id);
    } else if (device.kind == Kind::BinarySensor) {
        json.add(",\"name\":null,\"payload_on\":\"ON\",\"payload_off\":\"OFF\"}");
        snprintf(configTopic, sizeof(configTopic), "%s/binary_sensor/%s_%s/config", prefix_, base_, id);
    } else {
        float min = 5.0f;
        float max = 30.0f;
        float step = 0.5f;
        const protocols::Protocol *protocol = hub_.protocol(device.protocol);
        if (protocol) {
            protocol->setpointRange(min, max, step);
        }
        json.add(",\"name\":null,\"modes\":[\"off\",\"heat\"],\"preset_modes\":[\"comfort\",\"eco\",\"boost\"],"
                 "\"mode_state_topic\":\"%s/%s/state\",\"mode_state_template\":\"{{ value_json.mode }}\","
                 "\"mode_command_topic\":\"%s/%s/mode/set\","
                 "\"preset_mode_state_topic\":\"%s/%s/state\",\"preset_mode_value_template\":\"{{ value_json.preset }}\","
                 "\"preset_mode_command_topic\":\"%s/%s/preset/set\","
                 "\"temperature_state_topic\":\"%s/%s/state\","
                 "\"temperature_state_template\":\"{{ value_json.setpoint }}\","
                 "\"temperature_command_topic\":\"%s/%s/temperature/set\","
                 "\"current_temperature_topic\":\"%s/%s/state\","
                 "\"current_temperature_template\":\"{{ value_json.temperature | default('None') }}\","
                 "\"temperature_unit\":\"C\",\"precision\":0.1",
                 base_, id, base_, id, base_, id, base_, id, base_, id, base_, id, base_, id);
        json.addNumber("min_temp", min, true);
        json.addNumber("max_temp", max, true);
        json.addNumber("temp_step", step, true);
        json.add("}");
        snprintf(configTopic, sizeof(configTopic), "%s/climate/%s_%s/config", prefix_, base_, id);
    }
    publish_(configTopic, payload_, true, context_);
}

void HomeAssistant::publishState(const Device &device) {
    char stateTopic[96];
    topic(stateTopic, device, "state");
    if (device.kind == Kind::Switch || device.kind == Kind::BinarySensor) {
        publish_(stateTopic, device.on ? "ON" : "OFF", true, context_);
        return;
    }
    if (device.kind == Kind::Climate) {
        char state[128];
        JsonWriter json(state, sizeof(state));
        const bool heating = device.mode != HeaterMode::Off;
        json.add("{\"mode\":\"%s\",\"preset\":\"%s\"", heating ? "heat" : "off",
                 heating ? kPresets[static_cast<uint8_t>(device.mode) - 1] : "none");
        json.addNumber("setpoint", device.setpoint, true);
        if (device.hasRoomTemperature) {
            json.addNumber("temperature", device.roomTemperature, true);
        }
        json.add("}");
        publish_(stateTopic, state, true, context_);
    }
}

void HomeAssistant::forget(const Message &message) {
    Kind kind;
    if (!kindOf(message, kind)) {
        return;
    }
    Device *device = find(message, kind);
    if (!device) {
        return;
    }
    char id[40];
    deviceId(*device, id);
    char configTopic[128];
    if (device->kind == Kind::Sensor) {
        for (const SensorValue &v : kSensorValues) {
            snprintf(configTopic, sizeof(configTopic), "%s/%s/%s_%s_%s/config", prefix_, v.component, base_, id, v.key);
            publish_(configTopic, "", true, context_);
        }
    } else {
        snprintf(configTopic, sizeof(configTopic), "%s/%s/%s_%s/config", prefix_,
                 device->kind == Kind::Switch         ? "switch"
                 : device->kind == Kind::BinarySensor ? "binary_sensor"
                                                      : "climate",
                 base_, id);
        publish_(configTopic, "", true, context_);
    }
    char stateTopic[96];
    topic(stateTopic, *device, "state");
    publish_(stateTopic, "", true, context_);
    *device = devices_[--count_];
}

void HomeAssistant::sendHeater(Device &device, HeaterMode mode) {
    Message message;
    message.protocol = device.protocol;
    message.address = device.address;
    message.command = Command::SetHeater;
    message.heaterMode = mode;
    if (mode != HeaterMode::Off) {
        message.setSetpoint(device.setpoint);
    }
    if (device.hasRoomTemperature) {
        message.setTemperature(device.roomTemperature);  // The heater may regulate on the remote's reading
    }
    const Result ret = hub_.queue(message);
    if (ret != kSuccess) {
        RF32_LOG_ERROR("Home Assistant: %s %lX not sent (%d)", protocolName(device.protocol),
                       static_cast<unsigned long>(device.address), ret);
    }
}

bool HomeAssistant::command(const char *topicName, const char *payload) {
    // <base>/<device id>/<what>/set
    const size_t baseLength = strlen(base_);
    if (strncmp(topicName, base_, baseLength) != 0 || topicName[baseLength] != '/') {
        return false;
    }
    const char *idStart = topicName + baseLength + 1;
    const char *idEnd = strchr(idStart, '/');
    if (!idEnd) {
        return false;
    }
    const char *what = idEnd + 1;
    for (size_t i = 0; i < count_; ++i) {
        Device &device = devices_[i];
        char id[40];
        deviceId(device, id);
        if (strlen(id) != static_cast<size_t>(idEnd - idStart) || strncmp(id, idStart, idEnd - idStart) != 0) {
            continue;
        }
        if (device.kind == Kind::Switch && strcmp(what, "power/set") == 0) {
            const bool on = strcmp(payload, "ON") == 0;
            if (!on && strcmp(payload, "OFF") != 0) {
                return false;
            }
            Message message;
            message.protocol = device.protocol;
            message.address = device.address;
            message.unit = device.unit;
            message.command = on ? Command::On : Command::Off;
            if (hub_.queue(message) == kSuccess) {
                device.on = on;  // Our own transmissions are not received: state assumed
                publishState(device);
            }
            return true;
        }
        if (device.kind != Kind::Climate) {
            return false;
        }
        HeaterMode mode = device.mode;
        if (strcmp(what, "mode/set") == 0) {
            if (strcmp(payload, "off") == 0) {
                mode = HeaterMode::Off;
            } else if (strcmp(payload, "heat") == 0) {
                mode = device.preset;
            } else {
                return false;
            }
        } else if (strcmp(what, "preset/set") == 0) {
            if (!parseHeaterMode(payload, mode) || mode == HeaterMode::Off || mode >= HeaterMode::Count) {
                return false;
            }
        } else if (strcmp(what, "temperature/set") == 0) {
            device.setpoint = static_cast<float>(atof(payload));
            if (mode == HeaterMode::Off) {
                publishState(device);  // Kept for the next heating mode
                return true;
            }
        } else {
            return false;
        }
        sendHeater(device, mode);
        // Assumed until the heater acknowledges (its acknowledgement is reported as a message)
        device.mode = mode;
        device.preset = mode != HeaterMode::Off ? mode : device.preset;
        publishState(device);
        return true;
    }
    return false;
}

}  // namespace bridge
}  // namespace rf32
