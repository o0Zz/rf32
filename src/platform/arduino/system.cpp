#include "rf32/platform/arduino/system.h"

#ifdef ARDUINO

#include <Arduino.h>

namespace rf32 {
namespace {

const char *levelPrefix(LogLevel level) {
    switch (level) {
        case LogLevel::kDebug:   return "D";
        case LogLevel::kInfo:    return "I";
        case LogLevel::kWarning: return "W";
        case LogLevel::kError:   return "E";
        default:                 return "?";
    }
}

class ArduinoTimer final : public TimerInterface {
public:
    uint32_t now_ms() override { return static_cast<uint32_t>(millis()); }
    uint32_t now_us() override { return static_cast<uint32_t>(micros()); }
    void delay_ms(uint32_t ms) override { delay(ms); }
    void delay_us(uint32_t us) override { delayMicroseconds(us); }
};

class ArduinoLogger final : public LoggerInterface {
public:
    void log(LogLevel level, const char *format, va_list args) override {
        if (!Serial || !format) {
            return;
        }
        char buffer[160];
        const int written = vsnprintf(buffer, sizeof(buffer), format, args);
        if (written <= 0) {
            return;
        }
        Serial.print("[rf32][");
        Serial.print(levelPrefix(level));
        Serial.print("] ");
        Serial.println(buffer);
    }

    void log_buffer(const uint8_t *buffer, size_t size) override {
        if (!Serial || !buffer || size == 0) {
            return;
        }
        Serial.print("[rf32][B] ");
        for (size_t i = 0; i < size; ++i) {
            if (buffer[i] < 0x10) {
                Serial.print('0');
            }
            Serial.print(buffer[i], HEX);
            if (i + 1 < size) {
                Serial.print(' ');
            }
        }
        Serial.println();
    }
};

ArduinoTimer g_timer;
ArduinoLogger g_logger;

struct ArduinoPlatformBootstrap {
    ArduinoPlatformBootstrap() {
        set_timer(&g_timer);
        set_logger(&g_logger);
    }
};

ArduinoPlatformBootstrap g_bootstrap;

}  // namespace

namespace arduino {
LoggerInterface &logger() { return g_logger; }
TimerInterface &timer() { return g_timer; }
}  // namespace arduino

// Critical section: a FreeRTOS spinlock on ESP32, interrupts off on single core boards.
#if defined(ESP32)
namespace {
portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;
}  // namespace

void critical_enter() { taskENTER_CRITICAL(&g_lock); }
void critical_exit() { taskEXIT_CRITICAL(&g_lock); }
#elif defined(__AVR__)
namespace {
uint8_t g_sreg = 0;
}  // namespace

void critical_enter() {
    const uint8_t sreg = SREG;
    noInterrupts();
    g_sreg = sreg;
}
void critical_exit() { SREG = g_sreg; }
#else
void critical_enter() { noInterrupts(); }
void critical_exit() { interrupts(); }
#endif

}  // namespace rf32

#endif  // ARDUINO
