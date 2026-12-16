#include "rf32/radio/pulse_io_radio.h"

#include "rf32/platform/system.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace radio {

namespace {
constexpr uint32_t kSleepAboveUs = 20000;
constexpr uint32_t kSpinMarginUs = 12000;  // Covers one RTOS tick of sleep inaccuracy
}  // namespace

// --- BitBangSink, PulseMerger ---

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

// --- PulseIoRadio ---

void PulseIoRadio::play(const protocols::PulseProtocol &protocol, const Message &message) {
    io_.setCapture(false);  // Most receivers also hear our own transmitter
    BitBangSink sink(io_);
    protocol.encode(message, sink);
    sink.finish();
}

void PulseIoRadio::startCapture() {
    merger_.clear();
    io_.setCapture(true);
}

// --- GpioPulseRadio ---

Result GpioPulseRadio::begin() {
    const Result ret = io_.begin();
    if (ret == kSuccess) {
        startCapture();
    }
    return ret;
}

Result GpioPulseRadio::transmit(const protocols::PulseProtocol &protocol, const Message &message) {
    play(protocol, message);
    startCapture();
    return kSuccess;
}

}  // namespace radio
}  // namespace rf32
