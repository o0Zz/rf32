#pragma once

#include <stddef.h>
#include <stdint.h>

// Protocol-independent message, like an RFXCOM frame: every protocol decodes into it and encodes
// from it. A gateway (MQTT, ESPHome, ...) only needs to handle this one type.

namespace rf32 {

enum class ProtocolId : uint8_t {
    Unknown = 0,
    Sauter,     // 868.25 MHz electric heaters (2-FSK packets)
    SomfyRts,   // 433.42 MHz blinds, gates, garage doors (rolling code)
    ChaconDio,  // 433.92 MHz Chacon DIO / HomeEasy plugs and switches
    Seamaid,    // 433.92 MHz Seamaid pool light
    DigooR8h,   // 433.92 MHz Digoo R8H temperature / humidity sensor (Nexus format)
    Rs8706w,    // 433.92 MHz RS8706W weather station sensor (temperature, rain)
};

enum class Command : uint8_t {
    None = 0,   // Sensor reading, no command
    Off,
    On,
    Up,
    Down,
    Stop,       // Somfy "My"
    Prog,
    Toggle,     // One-button devices (gates, garage doors): open / stop / close in turn
    Raw,        // Protocol specific code in Message::rawCommand
    SetHeater,  // Heater mode in Message::heaterMode, target in Message::setpoint
};

enum class HeaterMode : uint8_t {
    Off = 0,
    Comfort,
    Eco,
    Boost,
    Count
};

// Bits of Message::fields: which optional values are valid.
namespace field {
constexpr uint8_t kTemperature = 1 << 0;  // Message::temperature (sensor or room temperature, Celsius)
constexpr uint8_t kHumidity = 1 << 1;     // Message::humidity (%)
constexpr uint8_t kRain = 1 << 2;         // Message::rainMm
constexpr uint8_t kBattery = 1 << 3;      // Message::batteryLow
constexpr uint8_t kSetpoint = 1 << 4;     // Message::setpoint (Celsius)
constexpr uint8_t kRssi = 1 << 5;         // Message::rssiDbm
}  // namespace field

struct Message {
    ProtocolId protocol{ProtocolId::Unknown};
    uint32_t address{0};      // Remote, sender or sensor id
    uint8_t unit{0};          // Unit, channel or button (protocol specific)
    Command command{Command::None};
    uint8_t rawCommand{0};    // Command code as sent on air
    bool group{false};        // Group command (Chacon DIO)
    uint16_t rollingCode{0};  // Somfy RTS
    HeaterMode heaterMode{HeaterMode::Off};

    uint8_t fields{0};
    float temperature{0.0f};
    float humidity{0.0f};
    float rainMm{0.0f};
    float setpoint{0.0f};
    bool batteryLow{false};
    int16_t rssiDbm{0};

    uint8_t repeat{0};  // Transmit only: number of frames, 0 = protocol default

    bool has(uint8_t mask) const { return (fields & mask) == mask; }
    void setTemperature(float value) { temperature = value; fields |= field::kTemperature; }
    void setHumidity(float value) { humidity = value; fields |= field::kHumidity; }
    void setRain(float value) { rainMm = value; fields |= field::kRain; }
    void setBatteryLow(bool value) { batteryLow = value; fields |= field::kBattery; }
    void setSetpoint(float value) { setpoint = value; fields |= field::kSetpoint; }
    void setRssi(int16_t value) { rssiDbm = value; fields |= field::kRssi; }
};

const char *protocolName(ProtocolId id);  // "somfy_rts", ...
const char *commandName(Command command);  // "up", ...
const char *heaterModeName(HeaterMode mode);

// Same device and same content (RSSI and repeat ignored). Used to drop the repeats of one transmission.
bool sameContent(const Message &a, const Message &b);

// One-line JSON, ready for MQTT. Returns the length written (truncated to size - 1).
// {"protocol":"somfy_rts","address":"0x1A2B3C","unit":0,"command":"up","raw":2,"rolling_code":42}
size_t toJson(const Message &message, char *out, size_t size);

}  // namespace rf32
