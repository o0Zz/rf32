// System services on a PC: simulated clock (no real waiting), silent logs, critical section on a mutex.

#include <mutex>

#include "rf32/platform/system.h"

namespace rf32 {

namespace {
uint64_t g_nowUs = 0;
std::mutex g_lock;
}  // namespace

uint32_t time_now_ms() { return static_cast<uint32_t>(g_nowUs / 1000); }
uint32_t time_now_us() { return static_cast<uint32_t>(g_nowUs++); }  // Advances: busy waits end
void time_delay_ms(uint32_t ms) { g_nowUs += ms * 1000ULL; }
void time_delay_us(uint32_t us) { g_nowUs += us; }

void log_write(LogLevel, const char *, ...) {}
void log_buffer(const uint8_t *, size_t) {}

void critical_enter() { g_lock.lock(); }
void critical_exit() { g_lock.unlock(); }

}  // namespace rf32
