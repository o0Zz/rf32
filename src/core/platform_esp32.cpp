#include "rf32/core/platform.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rf32 {
namespace {

constexpr const char *kLogTag = "rf32";

esp_log_level_t toEspLevel(LogLevel level) {
    switch (level) {
        case LogLevel::kError:   return ESP_LOG_ERROR;
        case LogLevel::kWarning: return ESP_LOG_WARN;
        case LogLevel::kInfo:    return ESP_LOG_INFO;
        case LogLevel::kDebug:
        default:                 return ESP_LOG_DEBUG;
    }
}

class Esp32Timer final : public TimerInterface {
public:
    uint32_t now_ms() override { return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL); }
    uint32_t now_us() override { return static_cast<uint32_t>(esp_timer_get_time()); }

    void delay_ms(uint32_t ms) override {
        const TickType_t ticks = pdMS_TO_TICKS(ms);
        if (ticks == 0) {
            esp_rom_delay_us(ms * 1000U);  // Shorter than one RTOS tick
        } else {
            vTaskDelay(ticks);
        }
    }

    void delay_us(uint32_t us) override { esp_rom_delay_us(us); }
};

class Esp32Logger final : public LoggerInterface {
public:
    void log(LogLevel level, const char *format, va_list args) override {
        if (!format) {
            return;
        }
        // esp_log_writev does not add the prefix and newline of ESP_LOGx: build the line here.
        char line[192];
        vsnprintf(line, sizeof(line), format, args);
        switch (toEspLevel(level)) {
            case ESP_LOG_ERROR: ESP_LOGE(kLogTag, "%s", line); break;
            case ESP_LOG_WARN:  ESP_LOGW(kLogTag, "%s", line); break;
            case ESP_LOG_INFO:  ESP_LOGI(kLogTag, "%s", line); break;
            default:            ESP_LOGD(kLogTag, "%s", line); break;
        }
    }

    void log_buffer(const uint8_t *buffer, size_t size) override {
        if (!buffer || size == 0) {
            return;
        }
        ESP_LOG_BUFFER_HEXDUMP(kLogTag, buffer, size, ESP_LOG_DEBUG);
    }
};

Esp32Timer g_timer;
Esp32Logger g_logger;

struct Esp32PlatformBootstrap {
    Esp32PlatformBootstrap() {
        set_timer(&g_timer);
        set_logger(&g_logger);
    }
};

Esp32PlatformBootstrap g_bootstrap;

}  // namespace

LoggerInterface &esp32_logger() { return g_logger; }
TimerInterface &esp32_timer() { return g_timer; }

}  // namespace rf32

#endif
