#include "rf32/core/message.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace rf32 {

const char *protocolName(ProtocolId id) {
    switch (id) {
        case ProtocolId::Sauter:    return "sauter";
        case ProtocolId::SomfyRts:  return "somfy_rts";
        case ProtocolId::ChaconDio: return "chacon_dio";
        case ProtocolId::Seamaid:   return "seamaid";
        case ProtocolId::Nexus:     return "nexus";
        case ProtocolId::Rs8706w:   return "rs8706w";
        case ProtocolId::Pt2262:    return "pt2262";
        case ProtocolId::Arc:       return "arc";
        case ProtocolId::Oregon:    return "oregon";
        case ProtocolId::LaCrosseTx:  return "lacrosse_tx";
        case ProtocolId::FineOffsetWh2: return "fine_offset_wh2";
        case ProtocolId::HomeEasyEu: return "homeeasy_eu";
        case ProtocolId::X10:       return "x10";
        case ProtocolId::ByronSx:   return "byron_sx";
        case ProtocolId::ElroAb400d: return "elro_ab400d";
        case ProtocolId::Impuls:    return "impuls";
        case ProtocolId::ChaconEmw200: return "chacon_emw200";
        case ProtocolId::RisingSun: return "rising_sun";
        case ProtocolId::Energenie5: return "energenie5";
        case ProtocolId::Hideki:    return "hideki";
        case ProtocolId::LaCrosseTx141: return "lacrosse_tx141";
        case ProtocolId::AmbientF007th: return "ambient_f007th";
        case ProtocolId::Livolo:    return "livolo";
        case ProtocolId::SelectPlus: return "select_plus";
        case ProtocolId::Unknown:
        default:                    return "unknown";
    }
}

const char *commandName(Command command) {
    switch (command) {
        case Command::Off:       return "off";
        case Command::On:        return "on";
        case Command::Up:        return "up";
        case Command::Down:      return "down";
        case Command::Stop:      return "stop";
        case Command::Prog:      return "prog";
        case Command::Toggle:    return "toggle";
        case Command::Raw:       return "raw";
        case Command::SetHeater: return "set_heater";
        case Command::None:
        default:                 return "none";
    }
}

const char *heaterModeName(HeaterMode mode) {
    switch (mode) {
        case HeaterMode::Off:     return "off";
        case HeaterMode::Comfort: return "comfort";
        case HeaterMode::Eco:     return "eco";
        case HeaterMode::Boost:   return "boost";
        default:                  return "unknown";
    }
}

bool parseProtocol(const char *name, ProtocolId &id) {
    for (unsigned i = 1; name && i < 256; ++i) {
        const ProtocolId candidate = static_cast<ProtocolId>(i);
        const char *known = protocolName(candidate);
        if (strcmp(known, "unknown") != 0 && strcmp(known, name) == 0) {
            id = candidate;
            return true;
        }
    }
    return false;
}

bool parseCommand(const char *name, Command &command) {
    for (unsigned i = 0; name && i <= static_cast<unsigned>(Command::SetHeater); ++i) {
        if (strcmp(commandName(static_cast<Command>(i)), name) == 0) {
            command = static_cast<Command>(i);
            return true;
        }
    }
    return false;
}

bool parseHeaterMode(const char *name, HeaterMode &mode) {
    for (unsigned i = 0; name && i < static_cast<unsigned>(HeaterMode::Count); ++i) {
        if (strcmp(heaterModeName(static_cast<HeaterMode>(i)), name) == 0) {
            mode = static_cast<HeaterMode>(i);
            return true;
        }
    }
    return false;
}

namespace {

bool sameFloat(float a, float b) {
    return fabsf(a - b) < 0.001f;
}

// Appends to a fixed buffer, keeps it terminated, counts what was written.
class Writer {
public:
    Writer(char *out, size_t size) : out_(out), size_(size) {
        if (size_ > 0) {
            out_[0] = '\0';
        }
    }

    void add(const char *format, ...) {
        if (used_ + 1 >= size_) {
            return;
        }
        va_list args;
        va_start(args, format);
        const int n = vsnprintf(out_ + used_, size_ - used_, format, args);
        va_end(args);
        if (n > 0) {
            used_ += static_cast<size_t>(n);
            if (used_ >= size_) {
                used_ = size_ - 1;
            }
        }
    }

    // ,"name":value with one decimal (or none), without %f: avr-libc's printf prints "?" for floats.
    void addNumber(const char *name, float value, bool oneDecimal) {
        const float scaled = oneDecimal ? value * 10.0f : value;
        long rounded = static_cast<long>(scaled < 0 ? scaled - 0.5f : scaled + 0.5f);
        const char *sign = "";
        if (rounded < 0) {
            sign = "-";
            rounded = -rounded;
        }
        if (oneDecimal) {
            add(",\"%s\":%s%ld.%ld", name, sign, rounded / 10, rounded % 10);
        } else {
            add(",\"%s\":%s%ld", name, sign, rounded);
        }
    }

    size_t length() const { return used_; }

private:
    char *out_;
    size_t size_;
    size_t used_{0};
};

}  // namespace

bool sameContent(const Message &a, const Message &b) {
    const uint32_t values = ~(field::kRssi | field::kPulse);  // Measured: differ between two copies
    if (a.protocol != b.protocol || a.address != b.address || a.unit != b.unit || a.command != b.command ||
        a.rawCommand != b.rawCommand || a.group != b.group || a.rollingCode != b.rollingCode ||
        a.heaterMode != b.heaterMode || (a.fields & values) != (b.fields & values)) {
        return false;
    }
    if (a.has(field::kTemperature) && !sameFloat(a.temperature, b.temperature)) return false;
    if (a.has(field::kHumidity) && !sameFloat(a.humidity, b.humidity)) return false;
    if (a.has(field::kRain) && !sameFloat(a.rainMm, b.rainMm)) return false;
    if (a.has(field::kSetpoint) && !sameFloat(a.setpoint, b.setpoint)) return false;
    if (a.has(field::kWind) && (!sameFloat(a.windSpeed, b.windSpeed) || !sameFloat(a.windGust, b.windGust) ||
                                a.windDirection != b.windDirection)) {
        return false;
    }
    if (a.has(field::kBattery) && a.batteryLow != b.batteryLow) return false;
    return true;
}

size_t toJson(const Message &m, char *out, size_t size) {
    if (!out || size == 0) {
        return 0;
    }
    Writer w(out, size);
    w.add("{\"protocol\":\"%s\",\"address\":\"0x%lX\",\"unit\":%u", protocolName(m.protocol),
          static_cast<unsigned long>(m.address), static_cast<unsigned>(m.unit));
    if (m.command != Command::None) {
        w.add(",\"command\":\"%s\",\"raw\":%u", commandName(m.command), static_cast<unsigned>(m.rawCommand));
    }
    if (m.has(field::kGroup)) {
        w.add(",\"group\":%s", m.group ? "true" : "false");
    }
    if (m.has(field::kRollingCode)) {
        w.add(",\"rolling_code\":%u", static_cast<unsigned>(m.rollingCode));
    }
    if (m.command == Command::SetHeater) {
        w.add(",\"mode\":\"%s\"", heaterModeName(m.heaterMode));
    }
    if (m.has(field::kSetpoint)) w.addNumber("setpoint", m.setpoint, true);
    if (m.has(field::kTemperature)) w.addNumber("temperature", m.temperature, true);
    if (m.has(field::kHumidity)) w.addNumber("humidity", m.humidity, false);
    if (m.has(field::kRain)) w.addNumber("rain_mm", m.rainMm, true);
    if (m.has(field::kWind)) {
        w.addNumber("wind_speed", m.windSpeed, true);
        w.addNumber("wind_gust", m.windGust, true);
        w.add(",\"wind_direction\":%u", static_cast<unsigned>(m.windDirection));
    }
    if (m.has(field::kPulse)) w.add(",\"pulse_us\":%u", static_cast<unsigned>(m.pulseUs));
    if (m.has(field::kBattery)) w.add(",\"battery_low\":%s", m.batteryLow ? "true" : "false");
    if (m.has(field::kRssi)) w.add(",\"rssi\":%d", static_cast<int>(m.rssiDbm));
    w.add("}");
    return w.length();
}

}  // namespace rf32
