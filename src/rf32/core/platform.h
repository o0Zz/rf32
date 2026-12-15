#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

namespace rf32 {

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
    virtual uint32_t now_us() = 0;  // Wraps every 71 minutes: compare with differences only
    virtual void delay_ms(uint32_t ms) = 0;
    virtual void delay_us(uint32_t us) = 0;
    virtual uint32_t elapsed_ms(uint32_t start_ms) { return now_ms() - start_ms; }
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

#if defined(ESP_PLATFORM) && !defined(ARDUINO)
LoggerInterface &esp32_logger();
TimerInterface &esp32_timer();
#endif

uint32_t time_now_ms();
uint32_t time_now_us();
uint32_t time_elapsed_ms(uint32_t start_ms);
void time_delay_ms(uint32_t ms);
void time_delay_us(uint32_t us);

// Short critical section (a few memory copies): safe between tasks on every platform.
void critical_enter();
void critical_exit();

class CriticalSection {
public:
    CriticalSection() { critical_enter(); }
    ~CriticalSection() { critical_exit(); }
    CriticalSection(const CriticalSection &) = delete;
    CriticalSection &operator=(const CriticalSection &) = delete;
};

void log_buffer(const uint8_t *buffer, size_t size);
void log_write(LogLevel level, const char *format, ...);

}  // namespace rf32

#define RF32_LOG_DEBUG(...) ::rf32::log_write(::rf32::LogLevel::kDebug, __VA_ARGS__)
#define RF32_LOG_INFO(...) ::rf32::log_write(::rf32::LogLevel::kInfo, __VA_ARGS__)
#define RF32_LOG_WARNING(...) ::rf32::log_write(::rf32::LogLevel::kWarning, __VA_ARGS__)
#define RF32_LOG_ERROR(...) ::rf32::log_write(::rf32::LogLevel::kError, __VA_ARGS__)
#define RF32_LOG_BUFFER(buffer, size) ::rf32::log_buffer(buffer, size)
