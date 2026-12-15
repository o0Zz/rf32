#pragma once

#include "rf32/core/platform.h"

// ESP-IDF logger (esp_log, tag "rf32") and timer (esp_timer, FreeRTOS delays). Both are installed
// automatically at start-up; set_logger() / set_timer() replace them.

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

namespace rf32 {
namespace esp32 {

LoggerInterface &logger();
TimerInterface &timer();

}  // namespace esp32
}  // namespace rf32

#endif
