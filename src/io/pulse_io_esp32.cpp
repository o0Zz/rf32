#include "rf32/io/pulse_io_esp32.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_timer.h"

namespace rf32 {
namespace io {

PulseIoEsp32::PulseIoEsp32(int txPin, int rxPin, uint32_t minPulseUs)
    : txPin_(txPin), rxPin_(rxPin), minPulseUs_(minPulseUs) {}

Result PulseIoEsp32::begin() {
    if (txPin_ >= 0) {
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
        if (gpio_isr_handler_add(static_cast<gpio_num_t>(rxPin_), &PulseIoEsp32::onEdge, this) != ESP_OK) {
            return kDeviceInitFailed;
        }
    }
    return kSuccess;
}

void PulseIoEsp32::setTx(bool level) {
    if (txPin_ >= 0) {
        gpio_set_level(static_cast<gpio_num_t>(txPin_), level ? 1 : 0);
    }
}

void PulseIoEsp32::setCapture(bool enabled) {
    if (rxPin_ < 0) {
        return;
    }
    const gpio_num_t pin = static_cast<gpio_num_t>(rxPin_);
    if (enabled) {
        ring_.clear();
        lastEdgeUs_ = static_cast<uint32_t>(esp_timer_get_time());
        gpio_intr_enable(pin);
    } else {
        gpio_intr_disable(pin);
    }
}

bool PulseIoEsp32::readPulse(Pulse &pulse) {
    return ring_.pop(pulse);
}

void IRAM_ATTR PulseIoEsp32::onEdge(void *arg) {
    PulseIoEsp32 *self = static_cast<PulseIoEsp32 *>(arg);
    const uint32_t now = static_cast<uint32_t>(esp_timer_get_time());
    const uint32_t duration = now - self->lastEdgeUs_;
    if (duration < self->minPulseUs_) {
        return;  // Glitch: the pulse continues
    }
    self->lastEdgeUs_ = now;
    // The pin already shows the new level: the pulse that just ended had the other one.
    const bool level = gpio_get_level(static_cast<gpio_num_t>(self->rxPin_)) == 0;
    self->ring_.push(level, duration);
}

}  // namespace io
}  // namespace rf32

#endif
