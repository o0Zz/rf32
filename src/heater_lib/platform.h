#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

namespace heater_lib {

enum class LogLevel {
    kDebug,
    kInfo,
    kWarning,
    kError,
};

class LoggerInterface {
   public:
    virtual ~LoggerInterface() = default;
    virtual void log(LogLevel level, const char *format, va_list args) = 0;
    virtual void log_buffer(const uint8_t *buffer, size_t size) = 0;
};

class TimerInterface {
   public:
    virtual ~TimerInterface() = default;
    virtual uint32_t now_ms() = 0;
    virtual void delay_ms(uint32_t ms) = 0;
    virtual void delay_us(uint32_t us) = 0;
    virtual uint32_t elapsed_ms(uint32_t start_ms) {
        return now_ms() - start_ms;
    }
};

void set_logger(LoggerInterface *logger);
LoggerInterface *get_logger();
LoggerInterface &null_logger();

void set_timer(TimerInterface *timer);
TimerInterface *get_timer();
TimerInterface &null_timer();

#ifdef ARDUINO
LoggerInterface &arduino_logger();
TimerInterface &arduino_timer();
#endif

#ifdef ESP_PLATFORM
LoggerInterface &esp32_logger();
TimerInterface &esp32_timer();
#endif

uint32_t time_now_ms();
uint32_t time_elapsed_ms(uint32_t start_ms);
void time_delay_ms(uint32_t ms);
void time_delay_us(uint32_t us);

void log_buffer(const uint8_t *buffer, size_t size);
void log_write(LogLevel level, const char *format, ...);

}  // namespace heater_lib

#define HEATER_LOG_DEBUG(...) ::heater_lib::log_write(::heater_lib::LogLevel::kDebug, __VA_ARGS__)
#define HEATER_LOG_INFO(...) ::heater_lib::log_write(::heater_lib::LogLevel::kInfo, __VA_ARGS__)
#define HEATER_LOG_WARNING(...) ::heater_lib::log_write(::heater_lib::LogLevel::kWarning, __VA_ARGS__)
#define HEATER_LOG_ERROR(...) ::heater_lib::log_write(::heater_lib::LogLevel::kError, __VA_ARGS__)
#define HEATER_LOG_BUFFER(buffer, size) ::heater_lib::log_buffer(buffer, size)
