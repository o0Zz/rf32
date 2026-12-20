#include "rf32/platform/arduino/pins.h"

#ifdef ARDUINO

#include <Arduino.h>

namespace rf32 {
namespace arduino {

Result Pin::init(bool level) {
    if (pin_ < 0) {
        return kInvalidParameters;
    }
    digitalWrite(pin_, level ? HIGH : LOW);  // AVR: latched before the pin becomes an output
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, level ? HIGH : LOW);
    return kSuccess;
}

Result Pin::init() {
    if (pin_ < 0) {
        return kInvalidParameters;
    }
    switch (pull_) {
        case Pull::None: pinMode(pin_, INPUT); break;
        case Pull::Up: pinMode(pin_, INPUT_PULLUP); break;
        case Pull::Down:
#ifdef INPUT_PULLDOWN
            pinMode(pin_, INPUT_PULLDOWN);
            break;
#else
            return kNotSupported;
#endif
    }
    return kSuccess;
}

void Pin::uninit() {
    if (pin_ >= 0) {
        pinMode(pin_, INPUT);
    }
}

void Pin::write(bool level) { digitalWrite(pin_, level ? HIGH : LOW); }

bool Pin::read() const { return digitalRead(pin_) == HIGH; }

}  // namespace arduino
}  // namespace rf32

#endif
