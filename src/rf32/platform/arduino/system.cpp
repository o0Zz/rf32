#include "rf32/platform/system.h"

#ifdef ARDUINO

#include <Arduino.h>

namespace rf32 {

uint32_t time_now_ms() { return millis(); }
uint32_t time_now_us() { return micros(); }
void time_delay_ms(uint32_t ms) { delay(ms); }
void time_delay_us(uint32_t us) { delayMicroseconds(us); }

// Logs on Serial: "[rf32][E] ..."
void log_write(LogLevel level, const char *format, ...) {
    if (!Serial) {
        return;
    }
    char line[160];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    Serial.print("[rf32][");
    Serial.print(level == LogLevel::kError     ? 'E'
                 : level == LogLevel::kWarning ? 'W'
                 : level == LogLevel::kInfo    ? 'I'
                                               : 'D');
    Serial.print("] ");
    Serial.println(line);
}

void log_buffer(const uint8_t *buffer, size_t size) {
    if (!Serial || size == 0) {
        return;
    }
    Serial.print("[rf32][B]");
    for (size_t i = 0; i < size; ++i) {
        Serial.print(buffer[i] < 0x10 ? " 0" : " ");
        Serial.print(buffer[i], HEX);
    }
    Serial.println();
}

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
