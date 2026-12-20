#include "rf32/platform/esp32/pulse_io.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_timer.h"

namespace rf32 {
namespace esp32 {

PulseIo::PulseIo(int txPin, int rxPin, uint32_t minPulseUs)
    : txPin_(txPin), rxPin_(rxPin), capture_(minPulseUs) {}

Result PulseIo::init() {
    if (txPin_ >= 0 && txPin_ != rxPin_) {
        gpio_config_t tx{};
        tx.pin_bit_mask = 1ULL << txPin_;
        tx.mode = GPIO_MODE_OUTPUT;
        if (gpio_config(&tx) != ESP_OK) {
            return kFailSetPin;
        }
        gpio_set_level(static_cast<gpio_num_t>(txPin_), 0);
    }

    if (rxPin_ >= 0) {
        gpio_config_t rx{};
        rx.pin_bit_mask = 1ULL << rxPin_;
        rx.mode = GPIO_MODE_INPUT;
        rx.intr_type = GPIO_INTR_ANYEDGE;
        if (gpio_config(&rx) != ESP_OK) {
            return kFailSetPin;
        }
        const esp_err_t err = gpio_install_isr_service(0);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {  // Already installed by someone else: fine
            return kDeviceInitFailed;
        }
        gpio_intr_disable(static_cast<gpio_num_t>(rxPin_));
        if (gpio_isr_handler_add(static_cast<gpio_num_t>(rxPin_), &PulseIo::onEdge, this) != ESP_OK) {
            return kDeviceInitFailed;
        }
    }
    return kSuccess;
}

void PulseIo::uninit() {
    if (rxPin_ >= 0) {
        setCapture(false);
        gpio_isr_handler_remove(static_cast<gpio_num_t>(rxPin_));
        gpio_reset_pin(static_cast<gpio_num_t>(rxPin_));
    }
    if (txPin_ >= 0 && txPin_ != rxPin_) {
        gpio_set_level(static_cast<gpio_num_t>(txPin_), 0);
        gpio_reset_pin(static_cast<gpio_num_t>(txPin_));
    }
}

void PulseIo::setTx(bool level) {
    if (txPin_ >= 0) {
        gpio_set_level(static_cast<gpio_num_t>(txPin_), level ? 1 : 0);
    }
}

void PulseIo::setCapture(bool enabled) {
    if (rxPin_ < 0) {
        return;
    }
    const gpio_num_t pin = static_cast<gpio_num_t>(rxPin_);
    if (enabled) {
        if (txPin_ == rxPin_) {
            gpio_set_direction(pin, GPIO_MODE_INPUT);
        }
        capture_.start(static_cast<uint32_t>(esp_timer_get_time()));
        gpio_intr_enable(pin);
    } else {
        gpio_intr_disable(pin);
        if (txPin_ == rxPin_) {  // Shared data pin: output, low, until the capture restarts
            gpio_set_level(pin, 0);
            gpio_set_direction(pin, GPIO_MODE_OUTPUT);
        }
    }
}

bool PulseIo::readPulse(Pulse &pulse) {
    return capture_.pop(pulse);
}

void IRAM_ATTR PulseIo::onEdge(void *arg) {
    PulseIo *self = static_cast<PulseIo *>(arg);
    self->capture_.edge(static_cast<uint32_t>(esp_timer_get_time()),
                        gpio_get_level(static_cast<gpio_num_t>(self->rxPin_)) != 0);
}

}  // namespace esp32
}  // namespace rf32

#endif
