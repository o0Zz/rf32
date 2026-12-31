#include "rf32/bridge/rfxtrx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rf32/core/settings.h"
#include "rf32/platform/system.h"
#include "rf32/protocols/arc.h"
#include "rf32/protocols/blyss.h"
#include "rf32/protocols/byron_sx.h"
#include "rf32/protocols/chacon_emw200.h"
#include "rf32/protocols/dooya.h"
#include "rf32/protocols/elro_ab400d.h"
#include "rf32/protocols/energenie5.h"
#include "rf32/protocols/energenie_ener002.h"
#include "rf32/protocols/homeeasy_eu.h"
#include "rf32/protocols/impuls.h"
#include "rf32/protocols/kambrook.h"
#include "rf32/protocols/lightwave_rf.h"
#include "rf32/protocols/livolo.h"
#include "rf32/protocols/rising_sun.h"
#include "rf32/protocols/select_plus.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/protocols/x10.h"
#include "rf32/protocols/x10_security.h"

namespace rf32 {
namespace bridge {

namespace {

// Receiving mode bit of a protocol in the 4 mode bytes (status bytes 7..10). A protocol without
// a mode bit is always reported.
struct ModeBit {
    ProtocolId id;
    uint8_t byte;
    uint8_t bit;
};

constexpr ModeBit kModeBits[] = {
    {ProtocolId::Nexus, 0, 1},       // Rubicson (Nexus format sensors)
    {ProtocolId::FineOffsetWh2, 0, 2},  // FineOffset / Viking
    {ProtocolId::Pt2262, 0, 3},      // Lighting4
    {ProtocolId::ByronSx, 0, 5},     // Byron SX
    {ProtocolId::SelectPlus, 0, 5},  // Byron SX mode, SelectPlus included
    {ProtocolId::Hideki, 1, 2},      // Hideki
    {ProtocolId::LaCrosseTx, 1, 3},    // La Crosse
    {ProtocolId::LaCrosseTx141, 1, 3},  // La Crosse
    {ProtocolId::X10, 2, 0},         // X10
    {ProtocolId::X10Security, 2, 0},  // X10, security sensors included
    {ProtocolId::Arc, 2, 1},         // ARC, with the other Lighting1 plugs:
    {ProtocolId::ElroAb400d, 2, 1},
    {ProtocolId::Impuls, 2, 1},
    {ProtocolId::ChaconEmw200, 2, 1},
    {ProtocolId::RisingSun, 2, 1},
    {ProtocolId::Energenie5, 2, 1},
    {ProtocolId::EnergenieEner002, 2, 1},
    {ProtocolId::ChaconDio, 2, 2},   // AC
    {ProtocolId::HomeEasyEu, 2, 3},  // HomeEasy EU
    {ProtocolId::Oregon, 2, 5},      // Oregon Scientific
    {ProtocolId::OregonV1, 2, 5},
};

const ModeBit *modeBit(ProtocolId id) {
    for (const ModeBit &mode : kModeBits) {
        if (mode.id == id) {
            return &mode;
        }
    }
    return nullptr;
}

// Sensor subtypes per rf32 protocol. They keep two protocols with the same id apart in the host;
// the RFXCOM model name the host shows for them is only a label.
struct SensorSubtypes {
    ProtocolId id;
    uint8_t temperature;  // 0x50
    uint8_t humidity;     // 0x51
    uint8_t tempHumidity; // 0x52
    uint8_t rain;         // 0x55
    uint8_t wind;         // 0x56
};

constexpr SensorSubtypes kSensorSubtypes[] = {
    {ProtocolId::Oregon, 0x02, 0x03, 0x01, 0x01, 0x02},
    {ProtocolId::Nexus, 0x09, 0x03, 0x0A, 0x03, 0x04},       // RUBiCSON, Rubicson
    {ProtocolId::Rs8706w, 0x0A, 0x03, 0x08, 0x03, 0x04},
    {ProtocolId::LaCrosseTx, 0x05, 0x01, 0x05, 0x03, 0x04},    // La Crosse TX2/TX3/TX4, LaCrosse TX3
    {ProtocolId::FineOffsetWh2, 0x07, 0x03, 0x0D, 0x03, 0x04},  // Viking 02811, Alecto WS1700
    {ProtocolId::Hideki, 0x06, 0x03, 0x07, 0x03, 0x04},         // TS15C, TFA TS34C / Cresta, TFA
    {ProtocolId::LaCrosseTx141, 0x08, 0x01, 0x0E, 0x05, 0x06},  // La Crosse WS2300
    {ProtocolId::AmbientF007th, 0x0A, 0x03, 0x0B, 0x03, 0x04},  // TFA 30.3133, EW109
    {ProtocolId::OregonV1, 0x01, 0x03, 0x01, 0x03, 0x04},       // THR128 / THR138 / THC138
    {ProtocolId::Wt450, 0x0B, 0x03, 0x08, 0x03, 0x04},          // WT0122, WT260 / WT450 (shared with Rs8706w)
};

const SensorSubtypes *sensorSubtypes(ProtocolId id) {
    for (const SensorSubtypes &subtypes : kSensorSubtypes) {
        if (subtypes.id == id) {
            return &subtypes;
        }
    }
    return nullptr;
}

// Signal byte of the received packets: battery level in the low nibble (0 = low .. 9 = full),
// signal level in the high nibble (0..15).
uint8_t signalByte(const Message &message, bool battery) {
    uint8_t level = 0;
    if (message.has(field::kRssi)) {
        const int value = (message.rssiDbm + 120) / 5;  // About -120 dBm .. -45 dBm
        level = static_cast<uint8_t>(value < 0 ? 0 : value > 15 ? 15 : value);
    }
    uint8_t low = 0;
    if (battery) {
        low = message.has(field::kBattery) && message.batteryLow ? 0 : 9;
    }
    return static_cast<uint8_t>(level << 4 | low);
}

// Tenths, rounded, absolute value.
uint32_t tenths(float value) {
    if (value < 0) {
        value = -value;
    }
    return static_cast<uint32_t>(value * 10.0f + 0.5f);
}

// Temperature in tenths of a degree, sign in bit 15.
void putTemperature(uint8_t *out, float celsius) {
    uint32_t value = tenths(celsius);
    if (value > 0x7FFF) {
        value = 0x7FFF;
    }
    out[0] = static_cast<uint8_t>((value >> 8) | (celsius < 0 ? 0x80 : 0));
    out[1] = static_cast<uint8_t>(value);
}

// Humidity status: normal, comfortable, dry, wet.
uint8_t humidityStatus(float humidity) {
    if (humidity < 30.0f) {
        return 0x02;
    }
    if (humidity > 70.0f) {
        return 0x03;
    }
    return humidity >= 40.0f && humidity <= 60.0f ? 0x01 : 0x00;
}

constexpr char kModesKey[] = "rfx_modes";

// RFY commands: the Somfy button, and how long it is held (0: a normal press).
// 0x06 (list remotes), 0x0D (erase this remote) and 0x0E (erase all remotes) configure rf32
// itself: Rfxtrx::rfyConfiguration().
constexpr uint8_t kRfyListRemotes = 0x06;
constexpr uint8_t kRfyEraseThis = 0x0D;
constexpr uint8_t kRfyEraseAll = 0x0E;

struct RfyCommand {
    uint8_t code;
    protocols::SomfyButton button;
    uint16_t holdMs;
};

using protocols::SomfyButton;
constexpr uint16_t kShortMs = 300;  // "< 0.5 s": venetian blinds, tilt only

// Normal presses first: encode() takes the first entry of a button.
constexpr RfyCommand kRfyCommands[] = {
    {0x00, SomfyButton::My, 0},           // Stop
    {0x01, SomfyButton::Up, 0},
    {0x02, SomfyButton::MyUp, 0},         // Up + stop
    {0x03, SomfyButton::Down, 0},
    {0x04, SomfyButton::MyDown, 0},       // Down + stop
    {0x05, SomfyButton::UpDown, 0},
    {0x07, SomfyButton::Prog, 0},
    {0x13, SomfyButton::SunFlag, 0},      // Sun and wind automation on
    {0x14, SomfyButton::Flag, 0},         // Sun automation off
    {0x08, SomfyButton::Prog, 2500},      // Program > 2 s
    {0x09, SomfyButton::Prog, 7500},      // Program > 7 s
    {0x0A, SomfyButton::My, 2500},        // Stop > 2 s
    {0x0B, SomfyButton::My, 5500},        // Stop > 5 s
    {0x0C, SomfyButton::UpDown, 5500},    // Up + down > 5 s
    {0x0F, SomfyButton::Up, kShortMs},    // Up < 0.5 s
    {0x10, SomfyButton::Down, kShortMs},  // Down < 0.5 s
    {0x11, SomfyButton::Up, 2500},        // Up > 2 s
    {0x12, SomfyButton::Down, 2500},      // Down > 2 s
    {0x15, SomfyButton::MyDown, 2500},    // Down + stop > 2 s
};

size_t encodeSomfy(const Message &message, uint8_t *p) {
    const SomfyButton button = static_cast<SomfyButton>(protocols::SomfyRts::buttonFor(message));
    const RfyCommand *found = nullptr;
    for (const RfyCommand &command : kRfyCommands) {
        if (command.button == button) {
            found = &command;
            break;
        }
    }
    if (!found) {
        return 0;  // No RFY command for the other buttons
    }
    const uint8_t command = found->code;
    const uint32_t id = (message.address >> 4) & 0xFFFFF;
    const uint8_t packet[] = {0x0C, Rfxtrx::kRfy, 0x00, 0,
                              static_cast<uint8_t>(id >> 16), static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id),
                              static_cast<uint8_t>(message.address & 0x0F), command, 0, 0, 0,
                              signalByte(message, false)};
    memcpy(p, packet, sizeof(packet));
    return sizeof(packet);
}

size_t encodeSensor(const Message &message, uint8_t *p) {
    const bool temperature = message.has(field::kTemperature);
    if (message.has(field::kTemperature2) && temperature) {  // Two probes: BBQ thermometer
        p[0] = 0x0A;
        p[1] = Rfxtrx::kBbq;
        p[2] = 0x01;  // Maverick ET-732
        p[4] = static_cast<uint8_t>(message.address >> 8);
        p[5] = static_cast<uint8_t>(message.address);
        const float probes[2] = {message.temperature, message.temperature2};
        for (int i = 0; i < 2; ++i) {
            const uint16_t c = static_cast<uint16_t>(probes[i] < 0 ? 0 : probes[i] + 0.5f);  // Whole degrees, no sign
            p[6 + 2 * i] = static_cast<uint8_t>(c >> 8);
            p[7 + 2 * i] = static_cast<uint8_t>(c);
        }
        p[10] = signalByte(message, true);
        return 11;
    }
    const SensorSubtypes *subtypes = sensorSubtypes(message.protocol);
    if (!subtypes) {
        return 0;
    }
    const uint16_t id = static_cast<uint16_t>((message.address & 0xFF) << 8 | message.unit);
    p[4] = static_cast<uint8_t>(id >> 8);
    p[5] = static_cast<uint8_t>(id);

    if (message.has(field::kPower)) {
        if (!message.has(field::kEnergy)) {
            return 0;  // No total in this frame
        }
        p[0] = 0x11;
        p[1] = Rfxtrx::kEnergy;
        p[2] = (message.address >> 20) == 0xC18 ? 0x02 : 0x01;  // CM180: ELEC3, CM119 / CM160: ELEC2
        p[4] = static_cast<uint8_t>(message.address >> 8);
        p[5] = static_cast<uint8_t>(message.address);
        p[6] = 0;  // Count
        const uint32_t watts = static_cast<uint32_t>(message.power < 0 ? 0 : message.power + 0.5f);
        for (int i = 0; i < 4; ++i) {
            p[7 + i] = static_cast<uint8_t>(watts >> (24 - 8 * i));
        }
        // Total in Wh x 223.666, as the hosts read it
        const uint64_t total = static_cast<uint64_t>((message.energy < 0 ? 0 : message.energy) * 1000.0 * 223.666 + 0.5);
        for (int i = 0; i < 6; ++i) {
            p[11 + i] = static_cast<uint8_t>(total >> (40 - 8 * i));
        }
        p[17] = signalByte(message, true);
        return 18;
    }
    if (message.has(field::kUv)) {
        p[0] = 0x09;
        p[1] = Rfxtrx::kUv;
        p[2] = (message.address >> 8) == 0xD874 ? 0x02 : 0x01;  // UVN800, UVN128
        const uint32_t uv = tenths(message.uv);
        p[6] = static_cast<uint8_t>(uv > 0xFF ? 0xFF : uv);
        p[7] = 0;  // Temperature: TFA subtype only
        p[8] = 0;
        p[9] = signalByte(message, true);
        return 10;
    }
    if (message.has(field::kPressure) && temperature && message.has(field::kHumidity)) {
        p[0] = 0x0D;
        p[1] = Rfxtrx::kTempHumidBaro;
        p[2] = (message.address >> 8) == 0x5D50 ? 0x01 : 0x02;  // BTHR918, BTHR968
        putTemperature(&p[6], message.temperature);
        const float humidity = message.humidity < 0 ? 0 : message.humidity > 100 ? 100 : message.humidity;
        p[8] = static_cast<uint8_t>(humidity + 0.5f);
        p[9] = humidityStatus(humidity);
        const uint32_t hpa = static_cast<uint32_t>(message.pressure < 0 ? 0 : message.pressure + 0.5f);
        p[10] = static_cast<uint8_t>(hpa >> 8);
        p[11] = static_cast<uint8_t>(hpa);
        p[12] = 0;  // Forecast: not reported
        p[13] = signalByte(message, true);
        return 14;
    }

    if (message.has(field::kWind)) {
        p[0] = 0x10;
        p[1] = Rfxtrx::kWind;
        p[2] = subtypes->wind;
        p[6] = static_cast<uint8_t>(message.windDirection >> 8);
        p[7] = static_cast<uint8_t>(message.windDirection);
        const uint32_t speed = tenths(message.windSpeed);
        const uint32_t gust = tenths(message.windGust);
        p[8] = static_cast<uint8_t>(speed >> 8);
        p[9] = static_cast<uint8_t>(speed);
        p[10] = static_cast<uint8_t>(gust >> 8);
        p[11] = static_cast<uint8_t>(gust);
        memset(&p[12], 0, 4);  // Temperature and chill: only for the TFA subtype
        p[16] = signalByte(message, true);
        return 17;
    }
    if (message.has(field::kRain) && temperature) {
        p[0] = 0x0A;
        p[1] = Rfxtrx::kTempRain;
        p[2] = 0x01;
        putTemperature(&p[6], message.temperature);
        uint32_t rain = tenths(message.rainMm);
        if (rain > 0x7FFF) {
            rain = 0x7FFF;
        }
        p[8] = static_cast<uint8_t>(rain >> 8);
        p[9] = static_cast<uint8_t>(rain);
        p[10] = signalByte(message, true);
        return 11;
    }
    if (message.has(field::kRain)) {
        p[0] = 0x0B;
        p[1] = Rfxtrx::kRain;
        p[2] = subtypes->rain;
        p[6] = 0;  // Rain rate: not measured
        p[7] = 0;
        const uint32_t rain = tenths(message.rainMm);
        p[8] = static_cast<uint8_t>(rain >> 16);
        p[9] = static_cast<uint8_t>(rain >> 8);
        p[10] = static_cast<uint8_t>(rain);
        p[11] = signalByte(message, true);
        return 12;
    }
    if (temperature && message.has(field::kHumidity)) {
        p[0] = 0x0A;
        p[1] = Rfxtrx::kTempHumidity;
        p[2] = subtypes->tempHumidity;
        putTemperature(&p[6], message.temperature);
        const float humidity = message.humidity < 0 ? 0 : message.humidity > 100 ? 100 : message.humidity;
        p[8] = static_cast<uint8_t>(humidity + 0.5f);
        p[9] = humidityStatus(humidity);
        p[10] = signalByte(message, true);
        return 11;
    }
    if (message.has(field::kHumidity) && !temperature) {
        p[0] = 0x08;
        p[1] = Rfxtrx::kHumidity;
        p[2] = subtypes->humidity;
        const float humidity = message.humidity < 0 ? 0 : message.humidity > 100 ? 100 : message.humidity;
        p[6] = static_cast<uint8_t>(humidity + 0.5f);
        p[7] = humidityStatus(humidity);
        p[8] = signalByte(message, true);
        return 9;
    }
    if (temperature) {
        p[0] = 0x08;
        p[1] = Rfxtrx::kTemperature;
        p[2] = subtypes->temperature;
        putTemperature(&p[6], message.temperature);
        p[8] = signalByte(message, true);
        return 9;
    }
    return 0;
}

// Lighting1 plugs with ten DIP switches (ELRO AB400D, IMPULS), RFXtrx User Guide: house = system
// switches 1..4, unit - 1 = switch 5 (bit 3), A (bit 2), B (bit 1), C (bit 0), D (bit 4), E (bit 5).
void rfxcomDip(uint8_t system, uint8_t device, uint8_t &house, uint8_t &unit) {
    house = static_cast<uint8_t>(system >> 1);
    unit = static_cast<uint8_t>(((system & 1u) << 3 | ((device >> 4) & 1u) << 2 | ((device >> 3) & 1u) << 1 |
                                 ((device >> 2) & 1u) | ((device >> 1) & 1u) << 4 | (device & 1u) << 5) + 1);
}

void dipSwitches(uint8_t house, uint8_t unit, uint8_t &system, uint8_t &device) {
    const uint8_t u = static_cast<uint8_t>(unit - 1);
    system = static_cast<uint8_t>(house << 1 | ((u >> 3) & 1u));
    device = static_cast<uint8_t>(((u >> 2) & 1u) << 4 | ((u >> 1) & 1u) << 3 | (u & 1u) << 2 | ((u >> 4) & 1u) << 1 |
                                  ((u >> 5) & 1u));
}

size_t encodeLighting1(const Message &message, uint8_t *p) {
    if ((message.command != Command::On && message.command != Command::Off) || message.address > 31) {
        return 0;
    }
    uint8_t subtype;
    uint8_t house = static_cast<uint8_t>(message.address);
    uint8_t unit = message.unit;
    switch (message.protocol) {
    case ProtocolId::ElroAb400d:
    case ProtocolId::Impuls:
        if (message.unit > 31) {
            return 0;
        }
        subtype = message.protocol == ProtocolId::ElroAb400d ? 0x02 : 0x05;
        rfxcomDip(static_cast<uint8_t>(message.address), message.unit, house, unit);
        break;
    case ProtocolId::ChaconEmw200:
        subtype = 0x04;
        break;
    case ProtocolId::RisingSun:
        subtype = 0x06;
        break;
    case ProtocolId::Energenie5:  // Jumper 5 open: buttons 6..10
        subtype = 0x09;
        house = static_cast<uint8_t>(message.address >> 1);
        unit = static_cast<uint8_t>(message.unit + ((message.address & 1u) ? 5 : 0));
        break;
    default:
        return 0;
    }
    if (house > 15 || unit < 1 || unit > 64) {
        return 0;
    }
    p[0] = 0x07;
    p[1] = Rfxtrx::kLighting1;
    p[2] = subtype;
    p[4] = static_cast<uint8_t>('A' + house);
    p[5] = unit;
    p[6] = message.command == Command::On ? 0x01 : 0x00;
    p[7] = signalByte(message, false);
    return 8;
}

// Livolo in Lighting5 subtype 0x0A ("Livolo 1-10"): commands of the RFXtrx SDK. The key code
// behind each command is not documented: buttons 1..10 of the full remote are assumed.
struct LivoloCommand {
    uint8_t command;
    uint8_t button;  // 0: key code instead
    uint8_t key;
};

constexpr LivoloCommand kLivoloCommands[] = {
    {0x00, 0, protocols::Livolo::kAllOff},
    {0x01, 1, 0}, {0x02, 2, 0}, {0x03, 3, 0}, {0x04, 4, 0}, {0x05, 5, 0}, {0x06, 6, 0}, {0x07, 7, 0},
    {0x0A, 8, 0}, {0x0B, 9, 0}, {0x0E, 10, 0},
    {0x0F, 0, 90}, {0x10, 0, 114}, {0x11, 0, 10}, {0x12, 0, 18},  // Scenes 1..4
};

// X10 security: subtype 0x00 door, 0x01 motion, 0x02 remote; id1 0, id2 / id3 the 16-bit id (rf32's
// choice); the status of the hosts (normal, alarm, motion, arm, disarm, panic, lights), tamper 0x80.
size_t encodeX10Security(const Message &message, uint8_t *p) {
    const uint8_t event = message.rawCommand;
    bool motion = false;
    uint8_t subtype;
    uint8_t status;
    if (protocols::X10Security::isSensorEvent(event, motion)) {
        const bool closed = (event & 0x80) != 0;
        const bool delayed = (event & protocols::X10Security::kNoDelay) == 0;
        if (motion) {
            subtype = 0x01;
            status = closed ? 0x05 : 0x04;  // No motion, motion
        } else {
            subtype = 0x00;
            status = static_cast<uint8_t>((closed ? 0x00 : 0x02) | (delayed ? 0x01 : 0x00));  // Normal, alarm
        }
        if (event & protocols::X10Security::kTamper) {
            status |= 0x80;
        }
    } else {
        subtype = 0x02;
        switch (event) {
            case 0x06: status = 0x09; break;  // Arm away
            case 0x82:
            case 0x86: status = 0x0D; break;  // Disarm
            case 0x26:
            case 0x88:
            case 0x98: status = 0x06; break;  // Panic
            case 0xC2: status = 0x10; break;  // Light 1 off
            case 0x42: status = 0x11; break;  // Light 1 on
            case 0xC6: status = 0x12; break;  // Light 2 off
            case 0x46: status = 0x13; break;  // Light 2 on
            default: return 0;
        }
    }
    p[0] = 0x08;
    p[1] = Rfxtrx::kSecurity1;
    p[2] = subtype;
    p[4] = 0;
    p[5] = static_cast<uint8_t>(message.address >> 8);
    p[6] = static_cast<uint8_t>(message.address);
    p[7] = status;
    p[8] = signalByte(message, true);
    return 9;
}

// LightwaveRF in Lighting5 subtype 0x00: id = transmitter id + sub id (24 bits), unit 1..16. Commands
// of the RFXtrx SDK: 0x00 off, 0x01 on, 0x02 group off, 0x03.. moods 1..5, 0x10 set level (0..31).
size_t encodeLightwave(const Message &message, uint8_t *p) {
    using protocols::LightwaveRf;
    const bool group = message.has(field::kGroup) && message.group;
    uint8_t command;
    uint8_t level = 0;
    uint8_t unit = message.unit;
    if (message.command == Command::On && !group) {
        command = 0x01;
    } else if (message.command == Command::Off) {
        command = group ? 0x02 : 0x00;
        unit = group ? 0 : unit;
    } else if (message.command == Command::Raw && message.rawCommand >= LightwaveRf::kLevel &&
               message.rawCommand < LightwaveRf::kLevel + 32) {
        command = 0x10;
        level = static_cast<uint8_t>(message.rawCommand - LightwaveRf::kLevel);
    } else if (message.command == Command::Raw && message.rawCommand > LightwaveRf::kMood &&
               message.rawCommand <= LightwaveRf::kMood + 5) {
        command = static_cast<uint8_t>(0x02 + message.rawCommand - LightwaveRf::kMood);
    } else {
        return 0;  // Dim up / down, other moods: no RFXtrx command
    }
    p[0] = 0x0A;
    p[1] = Rfxtrx::kLighting5;
    p[2] = 0x00;  // LightwaveRF
    p[4] = static_cast<uint8_t>(message.address >> 16);
    p[5] = static_cast<uint8_t>(message.address >> 8);
    p[6] = static_cast<uint8_t>(message.address);
    p[7] = unit;
    p[8] = command;
    p[9] = level;
    p[10] = signalByte(message, false);
    return 11;
}

size_t encodeLivolo(const Message &message, uint8_t *p) {
    const LivoloCommand *found = nullptr;
    for (const LivoloCommand &command : kLivoloCommands) {
        const bool match = message.command == Command::Toggle ? command.button == message.unit && command.button != 0
                           : message.command == Command::Off  ? command.key == protocols::Livolo::kAllOff
                           : message.command == Command::Raw  ? command.button == 0 && command.key == message.rawCommand
                                                              : false;
        if (match) {
            found = &command;
            break;
        }
    }
    if (!found || message.address > 0xFFFF) {
        return 0;  // Mini remote keys and unknown codes: no RFXCOM command
    }
    p[0] = 0x0A;
    p[1] = Rfxtrx::kLighting5;
    p[2] = 0x0A;  // Livolo 1-10
    p[4] = 0;
    p[5] = static_cast<uint8_t>(message.address >> 8);
    p[6] = static_cast<uint8_t>(message.address);
    p[7] = found->button;
    p[8] = found->command;
    p[9] = 0;  // Level
    p[10] = signalByte(message, false);
    return 11;
}

}  // namespace

Rfxtrx::Rfxtrx(Hub &hub, SerialPort &port) : hub_(hub), port_(&port), write_(writePort), context_(&port) {}

Rfxtrx::Rfxtrx(Hub &hub, Write write, void *context) : hub_(hub), write_(write), context_(context) {}

Result Rfxtrx::init() {
    if (port_) {
        const Result ret = port_->init();
        if (ret != kSuccess) {
            return ret;
        }
    }
    hub_.removeListener(*this);  // init() twice registers once
    return hub_.addListener(*this);
}

void Rfxtrx::uninit() {
    hub_.removeListener(*this);
    started_ = false;
    length_ = 0;
    if (port_) {
        port_->uninit();
    }
}

void Rfxtrx::poll() {
    if (!port_) {
        return;
    }
    uint8_t data[kMaxPacket];
    size_t size;
    while ((size = port_->read(data, sizeof(data))) > 0) {
        receive(data, size);
    }
}

void Rfxtrx::writePort(const uint8_t *data, size_t size, void *context) {
    static_cast<SerialPort *>(context)->write(data, size);
}

size_t Rfxtrx::encode(const Message &message, uint8_t sequence, uint8_t *packet, size_t size) {
    uint8_t p[kMaxPacket] = {};
    size_t length = 0;
    switch (message.protocol) {
    case ProtocolId::Arc:
        if (message.address > 15 || message.unit < 1 || message.unit > 16 ||
            (message.command != Command::On && message.command != Command::Off)) {
            return 0;
        }
        p[0] = 0x07;
        p[1] = kLighting1;
        p[2] = 0x01;  // ARC
        p[4] = static_cast<uint8_t>('A' + message.address);
        p[5] = message.unit;
        p[6] = message.command == Command::On ? 0x01 : 0x00;
        p[7] = signalByte(message, false);
        length = 8;
        break;
    case ProtocolId::X10: {
        if (message.address > 15) {
            return 0;
        }
        const bool group = message.has(field::kGroup) && message.group;
        uint8_t command;
        if (message.command == Command::Raw) {
            if (message.rawCommand != protocols::X10::kDim && message.rawCommand != protocols::X10::kBright) {
                return 0;
            }
            command = message.rawCommand == protocols::X10::kDim ? 0x02 : 0x03;
        } else if (message.command == Command::On || message.command == Command::Off) {
            command = group ? (message.command == Command::On ? 0x06 : 0x05)
                            : (message.command == Command::On ? 0x01 : 0x00);
        } else {
            return 0;
        }
        p[0] = 0x07;
        p[1] = kLighting1;
        p[2] = 0x00;  // X10 lighting
        p[4] = static_cast<uint8_t>('A' + message.address);
        p[5] = command <= 0x01 ? message.unit : 0;
        p[6] = command;
        p[7] = signalByte(message, false);
        length = 8;
        break;
    }
    case ProtocolId::HomeEasyEu: {
        if (message.unit > 63 || (message.command != Command::On && message.command != Command::Off)) {
            return 0;
        }
        const bool on = message.command == Command::On;
        const bool group = message.has(field::kGroup) && message.group;
        p[0] = 0x0B;
        p[1] = kLighting2;
        p[2] = 0x01;  // HomeEasy EU
        p[4] = static_cast<uint8_t>(message.address >> 24);
        p[5] = static_cast<uint8_t>(message.address >> 16);
        p[6] = static_cast<uint8_t>(message.address >> 8);
        p[7] = static_cast<uint8_t>(message.address);
        p[8] = message.unit;  // Channel as sent, 0..63
        p[9] = group ? (on ? 0x04 : 0x03) : (on ? 0x01 : 0x00);
        p[10] = 0;
        p[11] = signalByte(message, false);
        length = 12;
        break;
    }
    case ProtocolId::Dooya: {
        uint8_t command = 0;
        switch (message.command) {
            case Command::Up:   command = 0x00; break;  // Open
            case Command::Down: command = 0x01; break;  // Close
            case Command::Stop: command = 0x02; break;
            case Command::Prog: command = 0x03; break;  // Confirm (pairing)
            default:
                if (message.command != Command::Raw || message.rawCommand != protocols::Dooya::kLight) {
                    return 0;
                }
                command = 0x05;  // Light
                break;
        }
        if (message.address > 0xFFFFFFF || message.unit > 15) {
            return 0;
        }
        p[0] = 0x09;
        p[1] = kBlinds1;
        p[2] = 0x06;  // BlindsT6
        p[4] = static_cast<uint8_t>(message.address >> 20);
        p[5] = static_cast<uint8_t>(message.address >> 12);
        p[6] = static_cast<uint8_t>(message.address >> 4);
        p[7] = static_cast<uint8_t>((message.address & 0x0F) << 4 | message.unit);  // id4, unit (0 = all)
        p[8] = command;
        p[9] = signalByte(message, false);
        length = 10;
        break;
    }
    case ProtocolId::Kambrook: {
        if (message.address > 0x3FFFFFF || message.unit < 1 || message.unit > 5 ||
            (message.command != Command::On && message.command != Command::Off)) {
            return 0;
        }
        const bool on = message.command == Command::On;
        p[0] = 0x0B;
        p[1] = kLighting2;
        p[2] = 0x03;  // Kambrook
        p[4] = static_cast<uint8_t>(message.address >> 24);  // House 0..3 (A..D)
        p[5] = static_cast<uint8_t>(message.address >> 16);
        p[6] = static_cast<uint8_t>(message.address >> 8);
        p[7] = static_cast<uint8_t>(message.address);
        p[8] = message.unit;
        p[9] = on ? 0x01 : 0x00;
        p[10] = on ? 0x0F : 0x00;
        p[11] = signalByte(message, false);
        length = 12;
        break;
    }
    case ProtocolId::ByronSx:
        if (message.address > 0xFF || message.unit > 0x0F) {
            return 0;
        }
        p[0] = 0x07;
        p[1] = kChime;
        p[2] = 0x00;  // Byron SX
        p[4] = 0;
        p[5] = static_cast<uint8_t>(message.address);
        p[6] = message.unit;  // Sound
        p[7] = signalByte(message, false);
        length = 8;
        break;
    case ProtocolId::ChaconDio: {
        if (message.unit > 15 || (message.command != Command::On && message.command != Command::Off)) {
            return 0;
        }
        const bool on = message.command == Command::On;
        const bool group = message.has(field::kGroup) && message.group;
        const uint32_t id = message.address & 0x3FFFFFF;
        p[0] = 0x0B;
        p[1] = kLighting2;
        p[2] = 0x00;  // AC
        p[4] = static_cast<uint8_t>(id >> 24);
        p[5] = static_cast<uint8_t>(id >> 16);
        p[6] = static_cast<uint8_t>(id >> 8);
        p[7] = static_cast<uint8_t>(id);
        p[8] = static_cast<uint8_t>(message.unit + 1);
        p[9] = group ? (on ? 0x04 : 0x03) : (on ? 0x01 : 0x00);
        p[10] = 0;  // Dim level
        p[11] = signalByte(message, false);
        length = 12;
        break;
    }
    case ProtocolId::Pt2262: {
        const uint32_t code = (message.address << 4 | (message.rawCommand & 0x0F)) & 0xFFFFFF;
        const uint16_t pulse = message.has(field::kPulse) ? message.pulseUs : 0;
        p[0] = 0x09;
        p[1] = kLighting4;
        p[2] = 0x00;  // PT2262
        p[4] = static_cast<uint8_t>(code >> 16);
        p[5] = static_cast<uint8_t>(code >> 8);
        p[6] = static_cast<uint8_t>(code);
        p[7] = static_cast<uint8_t>(pulse >> 8);
        p[8] = static_cast<uint8_t>(pulse);
        p[9] = signalByte(message, false);
        length = 10;
        break;
    }
    case ProtocolId::EnergenieEner002: {
        // Houses A..P: Lighting1 ENER010 (rf32's choice of addresses); other remotes as Lighting4
        const uint8_t code = protocols::EnergenieEner002::commandCode(message);
        if (code == 0xFF) {
            return 0;
        }
        const uint32_t house = message.address - protocols::EnergenieEner002::kHouseBase;
        const bool group = message.has(field::kGroup) && message.group;
        p[1] = kLighting1;
        if (message.address >= protocols::EnergenieEner002::kHouseBase && house <= 15) {
            p[0] = 0x07;
            p[2] = 0x08;  // Energenie ENER010
            p[4] = static_cast<uint8_t>('A' + house);
            p[5] = group ? 0 : message.unit;
            p[6] = message.command == Command::On ? (group ? 0x06 : 0x01) : (group ? 0x05 : 0x00);
            p[7] = signalByte(message, false);
            length = 8;
            break;
        }
        const uint32_t raw = (message.address << 4 | code) & 0xFFFFFF;
        p[0] = 0x09;
        p[1] = kLighting4;
        p[2] = 0x00;  // PT2262
        p[4] = static_cast<uint8_t>(raw >> 16);
        p[5] = static_cast<uint8_t>(raw >> 8);
        p[6] = static_cast<uint8_t>(raw);
        p[7] = static_cast<uint8_t>(protocols::EnergenieEner002::kPulseUs >> 8);
        p[8] = static_cast<uint8_t>(protocols::EnergenieEner002::kPulseUs);
        p[9] = signalByte(message, false);
        length = 10;
        break;
    }
    case ProtocolId::SomfyRts:
        length = encodeSomfy(message, p);
        break;
    case ProtocolId::ElroAb400d:
    case ProtocolId::Impuls:
    case ProtocolId::ChaconEmw200:
    case ProtocolId::RisingSun:
    case ProtocolId::Energenie5:
        length = encodeLighting1(message, p);
        break;
    case ProtocolId::Livolo:
        length = encodeLivolo(message, p);
        break;
    case ProtocolId::LightwaveRf:
        length = encodeLightwave(message, p);
        break;
    case ProtocolId::Blyss: {
        // id1 / id2 = address, group code = global channel, unit 0..5, command = status, sequence
        // = index of the rolling code, seqnbr2 = token (RFXCOM does not document the last two)
        const bool group = message.has(field::kGroup) && message.group;
        const bool on = message.command == Command::On;
        if ((!on && message.command != Command::Off) || message.address > 0xFFFFF || message.unit > 5) {
            return 0;
        }
        const uint8_t index = protocols::Blyss::rollingIndex(static_cast<uint8_t>(message.rollingCode >> 8));
        p[0] = 0x0B;
        p[1] = kLighting6;
        p[2] = 0x00;  // Blyss
        p[4] = static_cast<uint8_t>(message.address >> 8);
        p[5] = static_cast<uint8_t>(message.address);
        p[6] = static_cast<uint8_t>('A' + ((message.address >> 16) & 0x0F));
        p[7] = group ? 0 : message.unit;
        p[8] = static_cast<uint8_t>((group ? 2 : 0) | (on ? 0 : 1));
        p[9] = index == 0xFF ? 0 : index;
        p[10] = static_cast<uint8_t>(message.rollingCode);
        p[11] = signalByte(message, false);
        length = 12;
        break;
    }
    case ProtocolId::X10Security:
        length = encodeX10Security(message, p);
        break;
    case ProtocolId::SelectPlus:  // The 13-bit address in id1 / id2, as rf32 chose (not documented by RFXCOM)
        if (message.address > 0x1FFF) {
            return 0;
        }
        p[0] = 0x07;
        p[1] = kChime;
        p[2] = 0x02;  // SelectPlus
        p[4] = static_cast<uint8_t>(message.address >> 8);
        p[5] = static_cast<uint8_t>(message.address);
        p[6] = 0x01;  // Sound: none on this bell
        p[7] = signalByte(message, false);
        length = 8;
        break;
    default:
        length = encodeSensor(message, p);
        break;
    }
    if (length == 0 || length > size) {
        return 0;
    }
    p[3] = sequence;
    memcpy(packet, p, length);
    return length;
}

Result Rfxtrx::decode(const uint8_t *p, size_t size, Message &message) {
    if (size < 4 || p[0] + 1u != size) {
        return kInvalidData;
    }
    message = Message();
    const uint8_t type = p[1];
    const uint8_t subtype = p[2];

    if (type == kLighting1) {
        if (size < 8) {
            return kInvalidData;
        }
        if (subtype == 0x00 && p[4] >= 'A' && p[4] <= 'P') {  // X10
            message.protocol = ProtocolId::X10;
            message.address = static_cast<uint32_t>(p[4] - 'A');
            switch (p[6]) {
            case 0x00:
            case 0x01:
                if (p[5] < 1 || p[5] > 16) {
                    return kNotSupported;
                }
                message.unit = p[5];
                message.command = p[6] == 0x01 ? Command::On : Command::Off;
                return kSuccess;
            case 0x02:
            case 0x03:
                message.command = Command::Raw;
                message.rawCommand = p[6] == 0x02 ? protocols::X10::kDim : protocols::X10::kBright;
                return kSuccess;
            case 0x05:
            case 0x06:
                message.command = p[6] == 0x06 ? Command::On : Command::Off;
                message.setGroup(true);
                return kSuccess;
            default:
                return kNotSupported;
            }
        }
        if (subtype == 0x08 && p[4] >= 'A' && p[4] <= 'P') {  // Energenie ENER010: houses at kHouseBase
            const uint32_t address = protocols::EnergenieEner002::kHouseBase + static_cast<uint32_t>(p[4] - 'A');
            if ((p[6] == 0x00 || p[6] == 0x01) && p[5] >= 1 && p[5] <= 4) {
                message = protocols::EnergenieEner002::message(address, p[5], p[6] == 0x01);
                return kSuccess;
            }
            if (p[6] == 0x05 || p[6] == 0x06) {
                message = protocols::EnergenieEner002::message(address, 0, p[6] == 0x06);
                return kSuccess;
            }
            return kNotSupported;
        }
        if (p[4] < 'A' || p[4] > 'P' || p[6] > 0x01) {
            return kNotSupported;  // The other Lighting1 types: on / off only
        }
        const uint8_t house = static_cast<uint8_t>(p[4] - 'A');
        const uint8_t unit = p[5];
        const bool on = p[6] == 0x01;
        switch (subtype) {
        case 0x01:  // ARC
        case 0x03:  // Waveman: same codes as ARC
            if (unit < 1 || unit > 16) {
                return kNotSupported;
            }
            message = protocols::Arc::message(static_cast<char>(p[4]), unit, on);
            return kSuccess;
        case 0x02:  // ELRO AB400D
        case 0x05: {  // IMPULS
            if (unit < 1 || unit > 64) {
                return kNotSupported;
            }
            uint8_t system;
            uint8_t device;
            dipSwitches(house, unit, system, device);
            message = subtype == 0x02 ? protocols::ElroAb400d::message(system, device, on)
                                      : protocols::Impuls::message(system, device, on);
            return kSuccess;
        }
        case 0x04:  // Chacon EMW200
            if (house > 2 || unit < 1 || unit > 4) {
                return kNotSupported;
            }
            message = protocols::ChaconEmw200::message(static_cast<char>(p[4]), unit, on);
            return kSuccess;
        case 0x06:  // RisingSun
        case 0x0A:  // COCO GDR2: same codes
            if (house > 3 || unit < 1 || unit > 4) {
                return kNotSupported;
            }
            message = protocols::RisingSun::message(house, unit, on);
            return kSuccess;
        case 0x09:  // Energenie 5-gang: units 6..10 = jumper 5 open
            if (unit < 1 || unit > 10) {
                return kNotSupported;
            }
            message = protocols::Energenie5::message(static_cast<uint8_t>(house << 1 | (unit > 5 ? 1 : 0)),
                                                     static_cast<uint8_t>(unit > 5 ? unit - 5 : unit), on);
            return kSuccess;
        default:
            return kNotSupported;  // Philips SBC, HQ COCO-20: codes unknown
        }
    }
    if (type == kBlinds1) {
        if (size < 10) {
            return kInvalidData;
        }
        if (subtype != 0x06) {
            return kNotSupported;  // Only BlindsT6 (Dooya)
        }
        static const Command kCommands[] = {Command::Up, Command::Down, Command::Stop, Command::Prog};
        if (p[8] > 0x05 || p[8] == 0x04) {
            return kNotSupported;  // Intermediate position: on-air code unknown
        }
        const uint32_t address = static_cast<uint32_t>(p[4]) << 20 | static_cast<uint32_t>(p[5]) << 12 |
                                 static_cast<uint32_t>(p[6]) << 4 | p[7] >> 4;
        message = protocols::Dooya::message(address, p[7] & 0x0F, p[8] == 0x05 ? Command::Raw : kCommands[p[8]]);
        if (p[8] == 0x05) {
            message.rawCommand = protocols::Dooya::kLight;
        }
        return kSuccess;
    }
    if (type == kLighting6) {
        if (size < 12) {
            return kInvalidData;
        }
        if (subtype != 0x00 || p[6] < 'A' || p[6] > 'P' || p[7] > 5 || p[8] > 3) {
            return kNotSupported;  // Only Blyss
        }
        const uint32_t address = static_cast<uint32_t>(p[6] - 'A') << 16 | static_cast<uint32_t>(p[4]) << 8 | p[5];
        const bool group = p[7] == 0 || p[8] >= 2;
        message = protocols::Blyss::message(address, group ? 0 : p[7], (p[8] & 1) == 0);
        message.setRollingCode(static_cast<uint16_t>(protocols::Blyss::rollingCode(p[9]) << 8 | p[10]));
        return kSuccess;
    }
    if (type == kLighting5) {
        if (size < 11) {
            return kInvalidData;
        }
        if (subtype == 0x00) {  // LightwaveRF
            using protocols::LightwaveRf;
            const uint32_t id = static_cast<uint32_t>(p[4]) << 16 | static_cast<uint32_t>(p[5]) << 8 | p[6];
            const uint8_t unit = p[7];
            const uint8_t command = p[8];
            if (command == 0x02) {
                message = LightwaveRf::message(id, 0, false);
                message.setGroup(true);
                return kSuccess;
            }
            if (command >= 0x03 && command <= 0x07) {
                message = LightwaveRf::message(id, 16, true);
                message.command = Command::Raw;
                message.rawCommand = static_cast<uint8_t>(LightwaveRf::kMood + command - 0x02);
                return kSuccess;
            }
            if (unit < 1 || unit > 16) {
                return kNotSupported;
            }
            if (command <= 0x01) {
                message = LightwaveRf::message(id, unit, command == 0x01);
                return kSuccess;
            }
            if (command == 0x10 && p[9] <= 0x1F) {
                message = LightwaveRf::level(id, unit, p[9]);
                return kSuccess;
            }
            return kNotSupported;  // Lock, unlock, open / close / stop of the inline relays
        }
        if ((subtype != 0x05 && subtype != 0x0A) || p[4] != 0) {
            return kNotSupported;  // Only LightwaveRF and Livolo
        }
        const uint16_t remote = static_cast<uint16_t>(p[5] << 8 | p[6]);
        const uint8_t command = p[8];
        if (subtype == 0x05) {  // Livolo: all off, gang 1..10 toggle
            if (command > 0x0A) {
                return kNotSupported;
            }
            if (command == 0x00) {
                message = protocols::Livolo::message(remote, 1);
                message.command = Command::Off;
                message.unit = 0;
            } else {
                message = protocols::Livolo::message(remote, command);
            }
            return kSuccess;
        }
        for (const LivoloCommand &entry : kLivoloCommands) {
            if (entry.command != command) {
                continue;
            }
            message = protocols::Livolo::message(remote, entry.button);
            if (entry.button == 0) {
                message.unit = 0;
                message.command = entry.key == protocols::Livolo::kAllOff ? Command::Off : Command::Raw;
                message.rawCommand = entry.key;
            }
            return kSuccess;
        }
        return kNotSupported;  // Dimming
    }
    if (type == kLighting2) {
        if (size < 12) {
            return kInvalidData;
        }
        const uint8_t command = p[9];
        if (subtype == 0x01) {  // HomeEasy EU
            if (p[8] > 63 || (command != 0x00 && command != 0x01 && command != 0x03 && command != 0x04)) {
                return kNotSupported;
            }
            message = protocols::HomeEasyEu::message(
                static_cast<uint32_t>(p[4]) << 24 | static_cast<uint32_t>(p[5]) << 16 |
                    static_cast<uint32_t>(p[6]) << 8 | p[7],
                p[8], command == 0x01 || command == 0x04, command >= 0x03);
            return kSuccess;
        }
        if (subtype == 0x03) {  // Kambrook: house in id1, on / off only
            if (p[4] > 0x03 || p[8] < 1 || p[8] > 5 || command > 0x01) {
                return kNotSupported;
            }
            message = protocols::Kambrook::message(static_cast<uint32_t>(p[4]) << 24 |
                                                       static_cast<uint32_t>(p[5]) << 16 |
                                                       static_cast<uint32_t>(p[6]) << 8 | p[7],
                                                   p[8], command == 0x01);
            return kSuccess;
        }
        if (subtype != 0x00 || p[4] > 0x03 || p[8] < 1 || p[8] > 16 ||
            (command != 0x00 && command != 0x01 && command != 0x03 && command != 0x04)) {
            return kNotSupported;  // Only AC on / off / group on / group off, no dimming
        }
        message.protocol = ProtocolId::ChaconDio;
        message.address = static_cast<uint32_t>(p[4]) << 24 | static_cast<uint32_t>(p[5]) << 16 |
                          static_cast<uint32_t>(p[6]) << 8 | p[7];
        message.unit = static_cast<uint8_t>(p[8] - 1);
        message.command = command == 0x01 || command == 0x04 ? Command::On : Command::Off;
        if (command >= 0x03) {
            message.unit = 0;
            message.setGroup(true);
        }
        return kSuccess;
    }
    if (type == kLighting4) {
        if (size < 10) {
            return kInvalidData;
        }
        if (subtype != 0x00) {
            return kNotSupported;
        }
        const uint32_t code = static_cast<uint32_t>(p[4]) << 16 | static_cast<uint32_t>(p[5]) << 8 | p[6];
        const uint16_t pulse = static_cast<uint16_t>(p[7] << 8 | p[8]);
        message.protocol = ProtocolId::Pt2262;
        message.address = code >> 4;
        message.command = Command::Raw;
        message.rawCommand = static_cast<uint8_t>(code & 0x0F);
        if (pulse != 0) {
            message.setPulse(pulse);
        }
        return kSuccess;
    }
    if (type == kChime) {
        if (size < 8) {
            return kInvalidData;
        }
        if (subtype == 0x02) {  // SelectPlus: the address in id1 / id2, sound ignored
            const uint16_t address = static_cast<uint16_t>(p[4] << 8 | p[5]);
            if (address < 1 || address > 0x1FFF) {
                return kNotSupported;
            }
            message = protocols::SelectPlus::message(address);
            return kSuccess;
        }
        if (subtype != 0x00 || p[4] != 0 || p[6] > 0x0F) {
            return kNotSupported;  // Only Byron SX and SelectPlus
        }
        message = protocols::ByronSx::message(p[5], p[6]);
        return kSuccess;
    }
    if (type == kRfy) {
        if (size < 9) {
            return kInvalidData;
        }
        if ((subtype != 0x00 && subtype != 0x01) || p[4] > 0x0F || p[7] > 0x0F) {
            return kNotSupported;  // RFY and RFY extended, 20-bit id, unit 0..15
        }
        const RfyCommand *found = nullptr;
        for (const RfyCommand &command : kRfyCommands) {
            if (command.code == p[8]) {
                found = &command;
                break;
            }
        }
        if (!found) {
            return kNotSupported;  // List / erase remotes: configuration, not a transmission
        }
        message.protocol = ProtocolId::SomfyRts;
        switch (found->button) {
        case SomfyButton::My: message.command = Command::Stop; break;
        case SomfyButton::Up: message.command = Command::Up; break;
        case SomfyButton::Down: message.command = Command::Down; break;
        case SomfyButton::Prog: message.command = Command::Prog; break;
        default:
            message.command = Command::Raw;
            message.rawCommand = static_cast<uint8_t>(found->button);
            break;
        }
        if (found->holdMs != 0) {
            message.repeat = protocols::SomfyRts::repeatForHoldMs(found->holdMs);
        }
        const uint32_t id = static_cast<uint32_t>(p[4]) << 16 | static_cast<uint32_t>(p[5]) << 8 | p[6];
        message.address = id << 4 | p[7];
        return kSuccess;  // rollingCode 0: the protocol takes the next one
    }
    return kNotSupported;
}

void Rfxtrx::receive(const uint8_t *data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        const uint32_t now = time_now_ms();
        if (length_ > 0 && now - lastByteMs_ > kPacketTimeoutMs) {
            length_ = 0;  // Incomplete packet: start again
        }
        lastByteMs_ = now;
        if (length_ == 0 && data[i] == 0) {
            continue;  // Empty packet
        }
        if (length_ < kMaxPacket) {
            buffer_[length_] = data[i];
        }
        ++length_;
        if (length_ == static_cast<size_t>(buffer_[0]) + 1) {
            const size_t packetSize = length_;
            length_ = 0;
            if (packetSize <= kMaxPacket) {
                handle(buffer_, packetSize);
            }  // else: too long for rf32, dropped
        }
    }
}

void Rfxtrx::handle(const uint8_t *packet, size_t size) {
    if (size < 5) {
        return;
    }
    if (packet[1] == kInterfaceControl) {
        interfaceCommand(packet);
        return;
    }
    if (rfyConfiguration(packet, size)) {
        return;
    }
    Message message;
    Result ret = decode(packet, size, message);
    // A long press lasts up to 8 s: answer first, the hosts wait 5 s at most.
    const bool answerFirst = ret == kSuccess && message.repeat != 0 && hub_.supports(message.protocol);
    if (answerFirst) {
        sendTransmitterAnswer(packet[3], true);
    }
    if (ret == kSuccess) {
        ret = hub_.send(message);
    }
    if (ret != kSuccess) {
        RF32_LOG_WARNING("rfxtrx: command 0x%02X/0x%02X not sent (%d)", packet[1], packet[2], ret);
    }
    if (!answerFirst) {
        sendTransmitterAnswer(packet[3], ret == kSuccess);
    }
}

void Rfxtrx::sendTransmitterAnswer(uint8_t sequence, bool ok) {
    uint8_t result = kNak;
    if (ok) {
        result = kAck;
    }
    const uint8_t answer[] = {0x04, kTransmitterMessage, 0x01, sequence, result};
    send(answer, sizeof(answer));
}

namespace {
struct RemoteList {
    Rfxtrx *bridge;
    uint8_t sequence;
    uint8_t number;
};
}  // namespace

bool Rfxtrx::rfyConfiguration(const uint8_t *packet, size_t size) {
    if (packet[1] != kRfy || size < 9 ||
        (packet[8] != kRfyListRemotes && packet[8] != kRfyEraseThis && packet[8] != kRfyEraseAll)) {
        return false;
    }
    Result ret = kInvalidState;
    if (somfy_) {
        if (packet[8] == kRfyListRemotes) {
            RemoteList list{this, packet[3], 0};
            somfy_->forEachRemote(sendRemote, &list);
            ret = kSuccess;
        } else if (packet[8] == kRfyEraseAll) {
            ret = somfy_->forgetAll();
        } else if (packet[4] <= 0x0F && packet[7] <= 0x0F) {
            const uint32_t id = static_cast<uint32_t>(packet[4]) << 16 | static_cast<uint32_t>(packet[5]) << 8 | packet[6];
            ret = somfy_->forget(id << 4 | packet[7]);
        } else {
            ret = kNotSupported;
        }
    }
    if (ret != kSuccess) {
        RF32_LOG_WARNING("rfxtrx: RFY command 0x%02X failed (%d)", packet[8], ret);
    }
    sendTransmitterAnswer(packet[3], ret == kSuccess);
    return true;
}

// One interface message per remote: number, id1..id3, unit (the layout the hosts read).
void Rfxtrx::sendRemote(uint32_t address, uint16_t nextCode, void *context) {
    (void) nextCode;
    RemoteList &list = *static_cast<RemoteList *>(context);
    const uint32_t id = address >> 4;
    const uint8_t packet[21] = {0x14, kInterfaceMessage, kRfyRemoteList, list.sequence, kRfyListRemotes, list.number,
                                static_cast<uint8_t>(id >> 16), static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id),
                                static_cast<uint8_t>(address & 0x0F)};
    ++list.number;
    list.bridge->send(packet, sizeof(packet));
}

void Rfxtrx::interfaceCommand(const uint8_t *packet) {
    const uint8_t sequence = packet[3];
    const uint8_t command = packet[4];
    switch (command) {
    case kReset:
        started_ = false;  // No answer: the host waits, then flushes what it received
        break;
    case kGetStatus:
        sendStatus(sequence, command);
        break;
    case kSetMode:
        if (packet[0] >= 0x0D) {
            uint8_t supported[kModeBytes];
            supportedModes(supported);
            for (uint8_t i = 0; i < kModeBytes; ++i) {
                modes_[i] = packet[7 + i] & supported[i];
            }
            modesSet_ = true;
        }
        sendStatus(sequence, command);
        break;
    case kSave:
        saveModes();
        sendStatus(sequence, command);
        break;
    case kStartReceiver: {
        started_ = true;
        uint8_t answer[21] = {0x14, kInterfaceMessage, kStartReceiver, sequence, kStartReceiver};
        memcpy(&answer[5], "Copyright RFXCOM", 16);  // Expected by the hosts
        send(answer, sizeof(answer));
        break;
    }
    default: {
        if (command >= kSelectFrequencyFirst && command <= kSelectFrequencyLast) {
            sendStatus(sequence, command);  // Each protocol has its own frequency
            break;
        }
        const uint8_t answer[] = {0x04, kInterfaceMessage, kWrongCommand, sequence, command};
        send(answer, sizeof(answer));
        break;
    }
    }
}

void Rfxtrx::setSettings(Settings &settings) {
    settings_ = &settings;
    char text[2 * kModeBytes + 1];
    if (settings.get(kModesKey, text, sizeof(text)) != kSuccess || strlen(text) != 2 * kModeBytes) {
        return;  // Never saved: every supported mode is on
    }
    char *end = nullptr;
    const unsigned long value = strtoul(text, &end, 16);
    if (!end || *end != '\0') {
        return;
    }
    for (uint8_t i = 0; i < kModeBytes; ++i) {
        modes_[i] = static_cast<uint8_t>(value >> (8 * (kModeBytes - 1 - i)));
    }
    modesSet_ = true;
}

void Rfxtrx::saveModes() {
    if (!settings_) {
        return;
    }
    uint8_t modes[kModeBytes];
    if (modesSet_) {
        memcpy(modes, modes_, sizeof(modes));
    } else {
        supportedModes(modes);
    }
    char text[2 * kModeBytes + 1];
    snprintf(text, sizeof(text), "%02X%02X%02X%02X", modes[0], modes[1], modes[2], modes[3]);
    const Result ret = settings_->set(kModesKey, text);
    if (ret != kSuccess) {
        RF32_LOG_WARNING("rfxtrx: modes not saved (%d)", ret);
    }
}

void Rfxtrx::supportedModes(uint8_t (&modes)[kModeBytes]) const {
    memset(modes, 0, sizeof(modes));
    for (const ModeBit &mode : kModeBits) {
        if (hub_.supports(mode.id)) {
            modes[mode.byte] |= static_cast<uint8_t>(1u << mode.bit);
        }
    }
}

bool Rfxtrx::enabled(ProtocolId id) const {
    const ModeBit *mode = modeBit(id);
    return !mode || !modesSet_ || (modes_[mode->byte] & (1u << mode->bit)) != 0;
}

void Rfxtrx::sendStatus(uint8_t sequence, uint8_t command) {
    uint8_t modes[kModeBytes];
    supportedModes(modes);
    if (modesSet_) {
        for (uint8_t i = 0; i < kModeBytes; ++i) {
            modes[i] &= modes_[i];
        }
    }
    const uint8_t status[21] = {0x14, kInterfaceMessage, 0x00, sequence, command,
                                kTransceiverType, kFirmwareVersion, modes[0], modes[1], modes[2], modes[3],
                                1, 0,  // Hardware version
                                0,     // Output power
                                kFirmwareType};
    send(status, sizeof(status));
}

void Rfxtrx::onMessage(const Message &message) {
    if (!started_ || !enabled(message.protocol)) {
        return;
    }
    uint8_t packet[kMaxPacket];
    const size_t size = encode(message, sequence_, packet, sizeof(packet));
    if (size > 0) {
        ++sequence_;
        send(packet, size);
    }
}

void Rfxtrx::send(const uint8_t *packet, size_t size) {
    if (write_) {
        write_(packet, size, context_);
    }
}

}  // namespace bridge
}  // namespace rf32
