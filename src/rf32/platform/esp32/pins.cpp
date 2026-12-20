#include "rf32/platform/esp32/pins.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "driver/gpio.h"

namespace rf32 {
namespace esp32 {

Result Pin::init(bool level) {
    if (gpio_ < 0) {
        return kInvalidParameters;
    }
    const gpio_num_t pin = static_cast<gpio_num_t>(gpio_);
    gpio_set_level(pin, level ? 1 : 0);  // Latched before the driver is on: no glitch
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << gpio_;
    config.mode = GPIO_MODE_OUTPUT;
    if (gpio_config(&config) != ESP_OK) {
        return kFailSetPin;
    }
    gpio_set_level(pin, level ? 1 : 0);
    return kSuccess;
}

Result Pin::init() {
    if (gpio_ < 0) {
        return kInvalidParameters;
    }
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << gpio_;
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = pull_ == Pull::Up ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
    config.pull_down_en = pull_ == Pull::Down ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE;
    return gpio_config(&config) == ESP_OK ? kSuccess : kFailSetPin;
}

void Pin::uninit() {
    if (gpio_ >= 0) {
        gpio_reset_pin(static_cast<gpio_num_t>(gpio_));
    }
}

void Pin::write(bool level) { gpio_set_level(static_cast<gpio_num_t>(gpio_), level ? 1 : 0); }

bool Pin::read() const { return gpio_get_level(static_cast<gpio_num_t>(gpio_)) != 0; }

}  // namespace esp32
}  // namespace rf32

#endif
