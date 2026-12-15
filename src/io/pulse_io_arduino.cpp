#include "rf32/io/pulse_io_arduino.h"

#ifdef ARDUINO

#if defined(ESP32) || defined(ESP8266)
#define RF32_ISR_ATTR IRAM_ATTR
#else
#define RF32_ISR_ATTR
#endif

namespace rf32 {
namespace io {

namespace {
PulseIoArduino *g_instance = nullptr;
}  // namespace

PulseIoArduino::PulseIoArduino(int txPin, int rxPin, uint32_t minPulseUs)
    : txPin_(txPin), rxPin_(rxPin), minPulseUs_(minPulseUs) {}

Result PulseIoArduino::begin() {
    if (g_instance && g_instance != this) {
        return kInvalidState;
    }
    g_instance = this;
    if (txPin_ >= 0) {
        pinMode(txPin_, OUTPUT);
        digitalWrite(txPin_, LOW);
    }
    if (rxPin_ >= 0) {
        pinMode(rxPin_, INPUT);
    }
    return kSuccess;
}

void PulseIoArduino::setTx(bool level) {
    if (txPin_ >= 0) {
        digitalWrite(txPin_, level ? HIGH : LOW);
    }
}

void PulseIoArduino::setCapture(bool enabled) {
    if (rxPin_ < 0) {
        return;
    }
    if (enabled) {
        ring_.clear();
        lastEdgeUs_ = micros();
        attachInterrupt(digitalPinToInterrupt(rxPin_), &PulseIoArduino::onEdge, CHANGE);
    } else {
        detachInterrupt(digitalPinToInterrupt(rxPin_));
    }
}

bool PulseIoArduino::readPulse(Pulse &pulse) {
#if defined(__AVR__)
    noInterrupts();  // 16-bit indexes are not atomic on AVR
    const bool ok = ring_.pop(pulse);
    interrupts();
    return ok;
#else
    return ring_.pop(pulse);
#endif
}

void RF32_ISR_ATTR PulseIoArduino::onEdge() {
    PulseIoArduino *self = g_instance;
    if (!self) {
        return;
    }
    const uint32_t now = micros();
    const uint32_t duration = now - self->lastEdgeUs_;
    if (duration < self->minPulseUs_) {
        return;  // Glitch: the pulse continues
    }
    self->lastEdgeUs_ = now;
    const bool level = digitalRead(self->rxPin_) == LOW;  // Level of the pulse that just ended
    self->ring_.push(level, duration);
}

}  // namespace io
}  // namespace rf32

#endif
