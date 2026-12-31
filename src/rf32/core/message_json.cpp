// fromJson: small parser for flat JSON objects (strings, numbers, true / false / null).

#include <stdlib.h>
#include <string.h>

#include "rf32/core/message.h"

namespace rf32 {

namespace {

constexpr size_t kMaxText = 32;

class Parser {
public:
    explicit Parser(const char *text) : p_(text) {}

    void skipSpace() {
        while (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n') {
            ++p_;
        }
    }

    bool consume(char c) {
        skipSpace();
        if (*p_ != c) {
            return false;
        }
        ++p_;
        return true;
    }

    bool atEnd() {
        skipSpace();
        return *p_ == '\0';
    }

    char peek() {
        skipSpace();
        return *p_;
    }

    // String value, without the quotes. Escapes \" \\ \/ only. False when longer than kMaxText.
    bool string(char (&out)[kMaxText + 1]) {
        if (!consume('"')) {
            return false;
        }
        size_t n = 0;
        while (*p_ && *p_ != '"') {
            char c = *p_++;
            if (c == '\\') {
                c = *p_++;
                if (c != '"' && c != '\\' && c != '/') {
                    return false;
                }
            }
            if (n >= kMaxText) {
                return false;
            }
            out[n++] = c;
        }
        out[n] = '\0';
        return consume('"');
    }

    bool number(double &value) {
        skipSpace();
        char *end = nullptr;
        value = strtod(p_, &end);
        if (end == p_) {
            return false;
        }
        p_ = end;
        return true;
    }

    bool literal(const char *word) {
        skipSpace();
        const size_t n = strlen(word);
        if (strncmp(p_, word, n) != 0) {
            return false;
        }
        p_ += n;
        return true;
    }

private:
    const char *p_;
};

// Any JSON value read as text: strings as is, numbers / literals as written.
struct Value {
    enum class Type : uint8_t { String, Number, Bool, Null } type;
    char text[kMaxText + 1];
    double number;
    bool flag;
};

bool readValue(Parser &parser, Value &value) {
    const char c = parser.peek();
    if (c == '"') {
        value.type = Value::Type::String;
        return parser.string(value.text);
    }
    if (parser.literal("true")) {
        value.type = Value::Type::Bool;
        value.flag = true;
        return true;
    }
    if (parser.literal("false")) {
        value.type = Value::Type::Bool;
        value.flag = false;
        return true;
    }
    if (parser.literal("null")) {
        value.type = Value::Type::Null;
        return true;
    }
    value.type = Value::Type::Number;
    return parser.number(value.number);
}

bool toUnsigned(const Value &value, uint32_t max, uint32_t &out) {
    if (value.type == Value::Type::Number) {
        if (value.number < 0 || value.number > max || value.number != static_cast<double>(static_cast<uint32_t>(value.number))) {
            return false;
        }
        out = static_cast<uint32_t>(value.number);
        return true;
    }
    if (value.type == Value::Type::String && value.text[0] != '\0') {
        char *end = nullptr;
        const unsigned long parsed = strtoul(value.text, &end, 0);
        if (*end != '\0' || parsed > max) {
            return false;
        }
        out = static_cast<uint32_t>(parsed);
        return true;
    }
    return false;
}

bool toFloat(const Value &value, float &out) {
    if (value.type != Value::Type::Number) {
        return false;
    }
    out = static_cast<float>(value.number);
    return true;
}

}  // namespace

Result fromJson(const char *json, Message &message) {
    if (!json) {
        return kInvalidParameters;
    }
    message = Message();
    Parser parser(json);
    if (!parser.consume('{')) {
        return kInvalidData;
    }

    bool haveProtocol = false;
    bool haveCommand = false;
    bool haveRaw = false;
    bool haveMode = false;

    if (!parser.consume('}')) {
        do {
            char key[kMaxText + 1];
            Value value;
            if (!parser.string(key) || !parser.consume(':') || !readValue(parser, value)) {
                return kInvalidData;
            }
            uint32_t u = 0;
            float f = 0.0f;
            bool ok = true;
            if (strcmp(key, "protocol") == 0) {
                ok = value.type == Value::Type::String && parseProtocol(value.text, message.protocol);
                haveProtocol = ok;
            } else if (strcmp(key, "address") == 0) {
                ok = toUnsigned(value, 0xFFFFFFFFu, message.address);
            } else if (strcmp(key, "unit") == 0) {
                ok = toUnsigned(value, 0xFF, u);
                message.unit = static_cast<uint8_t>(u);
            } else if (strcmp(key, "command") == 0) {
                ok = value.type == Value::Type::String && parseCommand(value.text, message.command);
                haveCommand = ok;
            } else if (strcmp(key, "raw") == 0) {
                ok = toUnsigned(value, 0xFF, u);
                message.rawCommand = static_cast<uint8_t>(u);
                haveRaw = ok;
            } else if (strcmp(key, "group") == 0) {
                ok = value.type == Value::Type::Bool;
                message.setGroup(value.flag);
            } else if (strcmp(key, "rolling_code") == 0) {
                ok = toUnsigned(value, 0xFFFF, u);
                message.setRollingCode(static_cast<uint16_t>(u));
            } else if (strcmp(key, "mode") == 0) {
                ok = value.type == Value::Type::String && parseHeaterMode(value.text, message.heaterMode);
                haveMode = ok;
            } else if (strcmp(key, "setpoint") == 0) {
                ok = toFloat(value, f);
                message.setSetpoint(f);
            } else if (strcmp(key, "temperature") == 0) {
                ok = toFloat(value, f);
                message.setTemperature(f);
            } else if (strcmp(key, "humidity") == 0) {
                ok = toFloat(value, f);
                message.setHumidity(f);
            } else if (strcmp(key, "rain_mm") == 0) {
                ok = toFloat(value, f);
                message.setRain(f);
            } else if (strcmp(key, "temperature_2") == 0) {
                ok = toFloat(value, f);
                message.setTemperature2(f);
            } else if (strcmp(key, "pressure") == 0) {
                ok = toFloat(value, f);
                message.setPressure(f);
            } else if (strcmp(key, "uv") == 0) {
                ok = toFloat(value, f);
                message.setUv(f);
            } else if (strcmp(key, "power") == 0) {
                ok = toFloat(value, f);
                message.setPower(f);
            } else if (strcmp(key, "energy") == 0) {
                ok = toFloat(value, f);
                message.setEnergy(f);
            } else if (strcmp(key, "battery_low") == 0) {
                ok = value.type == Value::Type::Bool;
                message.setBatteryLow(value.flag);
            } else if (strcmp(key, "pulse_us") == 0) {
                ok = toUnsigned(value, 0xFFFF, u);
                message.setPulse(static_cast<uint16_t>(u));
            } else if (strcmp(key, "repeat") == 0) {
                ok = toUnsigned(value, 0xFF, u);
                message.repeat = static_cast<uint8_t>(u);
            }
            if (!ok) {
                return kInvalidData;
            }
        } while (parser.consume(','));
        if (!parser.consume('}')) {
            return kInvalidData;
        }
    }
    if (!parser.atEnd() || !haveProtocol) {
        return kInvalidData;
    }
    if (!haveCommand) {
        message.command = haveMode ? Command::SetHeater : haveRaw ? Command::Raw : Command::None;
    }
    return kSuccess;
}

}  // namespace rf32
