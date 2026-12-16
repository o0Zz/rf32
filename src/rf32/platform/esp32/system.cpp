#include "rf32/platform/system.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include <stdio.h>

#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rf32 {

namespace {
constexpr const char *kLogTag = "rf32";
portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;
}  // namespace

uint32_t time_now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL); }
uint32_t time_now_us() { return static_cast<uint32_t>(esp_timer_get_time()); }

void time_delay_ms(uint32_t ms) {
    const TickType_t ticks = pdMS_TO_TICKS(ms);
    if (ticks == 0) {
        esp_rom_delay_us(ms * 1000U);  // Shorter than one RTOS tick
    } else {
        vTaskDelay(ticks);
    }
}

void time_delay_us(uint32_t us) { esp_rom_delay_us(us); }

void log_write(LogLevel level, const char *format, ...) {
    // esp_log_writev does not add the prefix and newline of ESP_LOGx: build the line here.
    char line[192];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    switch (level) {
        case LogLevel::kError:   ESP_LOGE(kLogTag, "%s", line); break;
        case LogLevel::kWarning: ESP_LOGW(kLogTag, "%s", line); break;
        case LogLevel::kInfo:    ESP_LOGI(kLogTag, "%s", line); break;
        default:                 ESP_LOGD(kLogTag, "%s", line); break;
    }
}

void log_buffer(const uint8_t *buffer, size_t size) { ESP_LOG_BUFFER_HEXDUMP(kLogTag, buffer, size, ESP_LOG_DEBUG); }

void critical_enter() { taskENTER_CRITICAL(&g_lock); }
void critical_exit() { taskEXIT_CRITICAL(&g_lock); }

}  // namespace rf32

#endif
