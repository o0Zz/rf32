#include "rf32/core/platform.h"

// Short critical section shared by the library (message copies between tasks). Not reentrant.

#if defined(ESP_PLATFORM)  // ESP-IDF, and Arduino on ESP32

#include "freertos/FreeRTOS.h"

namespace rf32 {
namespace {
portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;
}  // namespace

void critical_enter() { taskENTER_CRITICAL(&g_lock); }
void critical_exit() { taskEXIT_CRITICAL(&g_lock); }

}  // namespace rf32

#elif defined(ARDUINO)  // Single core boards: interrupts off

#include <Arduino.h>

namespace rf32 {

#if defined(__AVR__)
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

#else  // Host (tests)

#include <mutex>

namespace rf32 {
namespace {
std::mutex g_lock;
}  // namespace

void critical_enter() { g_lock.lock(); }
void critical_exit() { g_lock.unlock(); }

}  // namespace rf32

#endif
