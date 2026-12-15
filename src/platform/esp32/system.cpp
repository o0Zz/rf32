#include "rf32/platform/esp32/system.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rf32 {
namespace {

constexpr const char *kLogTag = "rf32";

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
        switch (level) {
            case LogLevel::kError:   ESP_LOGE(kLogTag, "%s", line); break;
            case LogLevel::kWarning: ESP_LOGW(kLogTag, "%s", line); break;
            case LogLevel::kInfo:    ESP_LOGI(kLogTag, "%s", line); break;
            default:                 ESP_LOGD(kLogTag, "%s", line); break;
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

portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;

}  // namespace

void critical_enter() { taskENTER_CRITICAL(&g_lock); }
void critical_exit() { taskEXIT_CRITICAL(&g_lock); }

namespace esp32 {
LoggerInterface &logger() { return g_logger; }
TimerInterface &timer() { return g_timer; }
}  // namespace esp32

}  // namespace rf32

#endif
