#include "rf32/hal/pulse_io.h"

#include "rf32/core/platform.h"

namespace rf32 {
namespace hal {

namespace {
constexpr uint32_t kSleepAboveUs = 20000;
constexpr uint32_t kSpinMarginUs = 12000;  // Covers one RTOS tick of sleep inaccuracy
}  // namespace

BitBangSink::BitBangSink(PulseIo &io) : io_(io), deadlineUs_(time_now_us()) {
    io_.setTx(false);
}

void BitBangSink::pulse(bool level, uint32_t durationUs) {
    if (level != level_) {
        io_.setTx(level);
        level_ = level;
    }
    deadlineUs_ += durationUs;

    int32_t remaining = static_cast<int32_t>(deadlineUs_ - time_now_us());
    if (remaining > static_cast<int32_t>(kSleepAboveUs)) {
        time_delay_ms((static_cast<uint32_t>(remaining) - kSpinMarginUs) / 1000);
    }
    while (static_cast<int32_t>(deadlineUs_ - time_now_us()) > 0) {
    }
}

void BitBangSink::finish() {
    io_.setTx(false);
    level_ = false;
}

bool PulseMerger::next(PulseIo &io, Pulse &pulse) {
    Pulse incoming;
    while (io.readPulse(incoming)) {
        if (!pending_) {
            current_ = incoming;
            pending_ = true;
            continue;
        }
        if (incoming.level == current_.level) {
            current_.durationUs += incoming.durationUs;
            continue;
        }
        pulse = current_;
        current_ = incoming;
        return true;
    }
    return false;
}

}  // namespace hal
}  // namespace rf32
