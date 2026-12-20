#pragma once

#include "rf32/platform/gpio.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

namespace rf32 {
namespace esp32 {

// ESP-IDF GPIO: output, or input with an optional pull resistor.
class Pin : public OutputPin, public InputPin {
public:
    explicit Pin(int gpio, Pull pull = Pull::None) : gpio_(gpio), pull_(pull) {}

    Result init(bool level) override;  // Output
    Result init() override;            // Input
    void uninit() override;            // Reset: floating input
    void write(bool level) override;
    bool read() const override;

    int gpio() const { return gpio_; }

private:
    int gpio_;
    Pull pull_;
};

}  // namespace esp32
}  // namespace rf32

#endif
