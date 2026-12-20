#include "rf32/platform/arduino/pulse_io.h"

#ifdef ARDUINO

#if defined(ESP32) || defined(ESP8266)
#define RF32_ISR_ATTR IRAM_ATTR
#else
#define RF32_ISR_ATTR
#endif

namespace rf32 {
namespace arduino {

namespace {
PulseIo *g_instance = nullptr;
}  // namespace

PulseIo::PulseIo(int txPin, int rxPin, uint32_t minPulseUs)
    : txPin_(txPin), rxPin_(rxPin), capture_(minPulseUs) {}

Result PulseIo::init() {
    if (g_instance && g_instance != this) {
        return kInvalidState;
    }
    g_instance = this;
    if (txPin_ >= 0 && txPin_ != rxPin_) {
        pinMode(txPin_, OUTPUT);
        digitalWrite(txPin_, LOW);
    }
    if (rxPin_ >= 0) {
        pinMode(rxPin_, INPUT);
    }
    return kSuccess;
}

void PulseIo::uninit() {
    if (g_instance != this) {
        return;
    }
    setCapture(false);
    if (txPin_ >= 0) {
        digitalWrite(txPin_, LOW);
        pinMode(txPin_, INPUT);
    }
    g_instance = nullptr;
}

void PulseIo::setTx(bool level) {
    if (txPin_ >= 0) {
        digitalWrite(txPin_, level ? HIGH : LOW);
    }
}

void PulseIo::setCapture(bool enabled) {
    if (rxPin_ < 0) {
        return;
    }
    if (enabled) {
        if (txPin_ == rxPin_) {
            pinMode(rxPin_, INPUT);
        }
        capture_.start(micros());
        attachInterrupt(digitalPinToInterrupt(rxPin_), &PulseIo::onEdge, CHANGE);
    } else {
        detachInterrupt(digitalPinToInterrupt(rxPin_));
        if (txPin_ == rxPin_) {  // Shared data pin: output, low, until the capture restarts
            digitalWrite(rxPin_, LOW);
            pinMode(rxPin_, OUTPUT);
        }
    }
}

bool PulseIo::readPulse(Pulse &pulse) {
#if defined(__AVR__)
    noInterrupts();  // 16-bit indexes are not atomic on AVR
    const bool ok = capture_.pop(pulse);
    interrupts();
    return ok;
#else
    return capture_.pop(pulse);
#endif
}

void RF32_ISR_ATTR PulseIo::onEdge() {
    PulseIo *self = g_instance;
    if (!self) {
        return;
    }
    self->capture_.edge(micros(), digitalRead(self->rxPin_) == HIGH);
}

}  // namespace arduino
}  // namespace rf32

#endif
