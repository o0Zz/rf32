#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

// System services the library needs. Plain functions, implemented once per target in
// platform/<target>/system.cpp (test/host_system.cpp for the tests on a PC).

namespace rf32 {

uint32_t time_now_ms();
uint32_t time_now_us();  // Wraps every 71 minutes: compare with differences only
void time_delay_ms(uint32_t ms);
void time_delay_us(uint32_t us);
inline uint32_t time_elapsed_ms(uint32_t start_ms) { return time_now_ms() - start_ms; }

enum class LogLevel {
    kDebug,
    kInfo,
    kWarning,
    kError,
};

void log_write(LogLevel level, const char *format, ...);
void log_buffer(const uint8_t *buffer, size_t size);

// Short critical section (a few memory copies): safe between tasks on every target. Not reentrant.
void critical_enter();
void critical_exit();

class CriticalSection {
public:
    CriticalSection() { critical_enter(); }
    ~CriticalSection() { critical_exit(); }
    CriticalSection(const CriticalSection &) = delete;
    CriticalSection &operator=(const CriticalSection &) = delete;
};

}  // namespace rf32

#define RF32_LOG_DEBUG(...) ::rf32::log_write(::rf32::LogLevel::kDebug, __VA_ARGS__)
#define RF32_LOG_INFO(...) ::rf32::log_write(::rf32::LogLevel::kInfo, __VA_ARGS__)
#define RF32_LOG_WARNING(...) ::rf32::log_write(::rf32::LogLevel::kWarning, __VA_ARGS__)
#define RF32_LOG_ERROR(...) ::rf32::log_write(::rf32::LogLevel::kError, __VA_ARGS__)
#define RF32_LOG_BUFFER(buffer, size) ::rf32::log_buffer(buffer, size)
