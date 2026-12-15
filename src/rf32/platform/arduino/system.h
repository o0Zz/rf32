#pragma once

#include "rf32/core/platform.h"

// Arduino logger (Serial, "[rf32][I] ...") and timer (millis / micros). Both are installed
// automatically at start-up; set_logger() / set_timer() replace them.

#ifdef ARDUINO

namespace rf32 {
namespace arduino {

LoggerInterface &logger();
TimerInterface &timer();

}  // namespace arduino
}  // namespace rf32

#endif
