#pragma once

#include "rf32/platform/gpio.h"

#ifdef ARDUINO

namespace rf32 {
namespace arduino {

// Arduino pin: output, or input with an optional pull resistor (Pull::Down only on cores that have
// INPUT_PULLDOWN: ESP32, RP2040, STM32...; kNotSupported elsewhere).
class Pin : public OutputPin, public InputPin {
public:
    explicit Pin(int pin, Pull pull = Pull::None) : pin_(pin), pull_(pull) {}

    Result init(bool level) override;  // Output
    Result init() override;            // Input
    void uninit() override;            // Floating input
    void write(bool level) override;
    bool read() const override;

    int pin() const { return pin_; }

private:
    int pin_;
    Pull pull_;
};

}  // namespace arduino
}  // namespace rf32

#endif
