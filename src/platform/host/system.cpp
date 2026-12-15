#include "rf32/core/platform.h"

// Host build (tests): critical section on a mutex. Logger and timer: the null ones of core/platform.cpp.

#if !defined(ESP_PLATFORM) && !defined(ARDUINO)

#include <mutex>

namespace rf32 {
namespace {
std::mutex g_lock;
}  // namespace

void critical_enter() { g_lock.lock(); }
void critical_exit() { g_lock.unlock(); }

}  // namespace rf32

#endif
