#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"

// Protocol-independent message, like an RFXCOM frame: every protocol decodes into it and encodes
// from it. A gateway (MQTT, ESPHome, ...) only needs to handle this one type.

namespace rf32 {

enum class ProtocolId : uint8_t {
    Unknown = 0,
    Sauter,     // 868.38 MHz electric heaters (2-FSK packets)
    SomfyRts,   // 433.42 MHz blinds, gates, garage doors (rolling code)
    ChaconDio,  // 433.92 MHz Chacon DIO / HomeEasy plugs and switches
    Seamaid,    // 433.92 MHz Seamaid pool light
    Nexus,      // 433.92 MHz Nexus format sensors: Digoo R8H, Rubicson, FreeTec... (temperature, humidity)
    Rs8706w,    // 433.92 MHz RS8706W weather station sensor (temperature, rain)
    Pt2262,     // 433.92 MHz PT2262 / EV1527 fixed code remotes, door and motion sensors
    Arc,        // 433.92 MHz plugs with code wheels (older KlikAanKlikUit, Chacon / DI.O)
    Oregon,     // 433.92 MHz Oregon Scientific weather sensors
    LaCrosseTx,   // 433.92 MHz La Crosse TX2 / TX3 / TX4 temperature and humidity sensors
    FineOffsetWh2, // 433.92 MHz Fine Offset WH2 temperature / humidity sensors (Alecto, TFA, Telldus)
    HomeEasyEu, // 433.92 MHz HomeEasy EU plugs, switches, sensors
    X10,        // 433.92 MHz X10 RF lighting remotes
    ByronSx,    // 433.92 MHz Byron SX doorbells
    ElroAb400d, // 433.92 MHz ELRO AB400D plugs with DIP switches (Flamingo, Sartano, Brennenstuhl)
    Impuls,     // 433.92 MHz IMPULS plugs with DIP switches
    ChaconEmw200, // 433.92 MHz Chacon EMW200 plugs (channel A..C, button 1..4)
    RisingSun,  // 433.92 MHz Rising Sun RSL366, COCO GDR2, PROmax plugs (system I..IV, unit 1..4)
    Energenie5, // 433.92 MHz Energenie 5-gang, Etekcity ZAP plugs
    Hideki,     // 433.92 MHz Hideki weather sensors (Cresta, TFA, Bresser, Auriol)
    LaCrosseTx141, // 433.92 MHz La Crosse TX141 sensors (TX141TH-Bv2, TX141W, ThermoPro, TFA 30.3221)
    AmbientF007th, // 433.92 MHz Ambient Weather F007TH thermo-hygrometers (TFA 30.3208)
    Livolo,     // 433.92 MHz Livolo wall switches
    SelectPlus, // 433.92 MHz SelectPlus doorbells (Quhwa, 1 by One)
    X10Security, // 433.92 MHz X10 security door / motion sensors and remotes
    Wt450,      // 433.92 MHz WT450 / WT260H / WT440H thermo-hygrometers
    MaverickEt73x, // 433.92 MHz Maverick ET-732 / ET-733 BBQ thermometers
    EnergenieEner002, // 433.92 MHz Energenie ENER002 / ENER010 sockets
    LightwaveRf, // 433.92 MHz LightwaveRF switches, dimmers and remotes
    Blyss,      // 433.92 MHz Blyss remotes, switches and sockets
    OregonV1,   // 433.92 MHz Oregon Scientific version 1.0 thermometers
    Kambrook,   // 433.92 MHz Kambrook remote power points
    Dooya,      // 433.92 MHz Dooya one-way blind motor remotes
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

// Bits of Message::fields: which optional values are valid (reported in the JSON).
namespace field {
constexpr uint32_t kTemperature = 1ul << 0;  // Message::temperature (sensor or room temperature, Celsius)
constexpr uint32_t kHumidity = 1ul << 1;     // Message::humidity (%)
constexpr uint32_t kRain = 1ul << 2;         // Message::rainMm
constexpr uint32_t kBattery = 1ul << 3;      // Message::batteryLow
constexpr uint32_t kSetpoint = 1ul << 4;     // Message::setpoint (Celsius)
constexpr uint32_t kRssi = 1ul << 5;         // Message::rssiDbm
constexpr uint32_t kGroup = 1ul << 6;        // Message::group
constexpr uint32_t kRollingCode = 1ul << 7;  // Message::rollingCode
constexpr uint32_t kWind = 1ul << 8;         // Message::windSpeed, windGust (m/s), windDirection (degrees)
constexpr uint32_t kPulse = 1ul << 9;        // Message::pulseUs
constexpr uint32_t kPressure = 1ul << 10;    // Message::pressure (hPa)
constexpr uint32_t kUv = 1ul << 11;          // Message::uv (UV index)
constexpr uint32_t kPower = 1ul << 12;       // Message::power (W)
constexpr uint32_t kEnergy = 1ul << 13;      // Message::energy (kWh, total counted by the meter)
constexpr uint32_t kTemperature2 = 1ul << 14;  // Message::temperature2 (second probe, Celsius)
}  // namespace field

struct Message {
    ProtocolId protocol{ProtocolId::Unknown};
    uint32_t address{0};      // Remote, sender or sensor id
    uint8_t unit{0};          // Unit, channel or button (protocol specific)
    Command command{Command::None};
    uint8_t rawCommand{0};    // Command code as sent on air
    bool group{false};        // Group command (Chacon DIO)
    uint16_t rollingCode{0};  // Somfy RTS (0 when sending: next code)
    HeaterMode heaterMode{HeaterMode::Off};

    uint32_t fields{0};
    float temperature{0.0f};
    float humidity{0.0f};
    float rainMm{0.0f};
    float setpoint{0.0f};
    float windSpeed{0.0f};    // Average
    float windGust{0.0f};
    uint16_t windDirection{0};
    float pressure{0.0f};
    float uv{0.0f};
    float power{0.0f};
    float energy{0.0f};
    float temperature2{0.0f};
    uint16_t pulseUs{0};      // Short pulse length of the remote (PT2262)
    bool batteryLow{false};
    int16_t rssiDbm{0};

    uint8_t repeat{0};  // Transmit only: number of frames, 0 = protocol default

    bool has(uint32_t mask) const { return (fields & mask) == mask; }
    void setTemperature(float value) { temperature = value; fields |= field::kTemperature; }
    void setHumidity(float value) { humidity = value; fields |= field::kHumidity; }
    void setRain(float value) { rainMm = value; fields |= field::kRain; }
    void setBatteryLow(bool value) { batteryLow = value; fields |= field::kBattery; }
    void setSetpoint(float value) { setpoint = value; fields |= field::kSetpoint; }
    void setRssi(int16_t value) { rssiDbm = value; fields |= field::kRssi; }
    void setGroup(bool value) { group = value; fields |= field::kGroup; }
    void setRollingCode(uint16_t value) { rollingCode = value; fields |= field::kRollingCode; }
    void setPulse(uint16_t value) { pulseUs = value; fields |= field::kPulse; }
    void setPressure(float value) { pressure = value; fields |= field::kPressure; }
    void setUv(float value) { uv = value; fields |= field::kUv; }
    void setPower(float value) { power = value; fields |= field::kPower; }
    void setEnergy(float value) { energy = value; fields |= field::kEnergy; }
    void setTemperature2(float value) { temperature2 = value; fields |= field::kTemperature2; }
    void setWind(float speed, float gust, uint16_t direction) {
        windSpeed = speed;
        windGust = gust;
        windDirection = direction;
        fields |= field::kWind;
    }
};

const char *protocolName(ProtocolId id);  // "somfy_rts", ...
const char *commandName(Command command);  // "up", ...
const char *heaterModeName(HeaterMode mode);

// Inverse of the *Name() functions. False when the name is unknown.
bool parseProtocol(const char *name, ProtocolId &id);
bool parseCommand(const char *name, Command &command);
bool parseHeaterMode(const char *name, HeaterMode &mode);

// Same device and same content (RSSI, pulse length and repeat ignored). Used to drop the repeats of one transmission.
bool sameContent(const Message &a, const Message &b);

// One-line JSON, ready for MQTT. Returns the length written (truncated to size - 1).
// {"protocol":"somfy_rts","address":"0x1A2B3C","unit":0,"command":"up","raw":2,"rolling_code":42}
size_t toJson(const Message &message, char *out, size_t size);

// Message from a JSON object with the keys of toJson() (e.g. an MQTT command):
//   {"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}
//   {"protocol":"chacon_dio","address":"0xC33C12","unit":3,"command":"on"}
//   {"protocol":"sauter","address":"0x5AB507","mode":"comfort","setpoint":21}
// "protocol" is required. "address" is a number or a string ("0x..." for hex). Unknown keys are
// ignored (wind too: it is only received). Also accepts "repeat". Without "command": Raw when "raw" is given, SetHeater when "mode"
// is given. kInvalidData when the JSON or a value is not valid.
Result fromJson(const char *json, Message &message);

}  // namespace rf32
