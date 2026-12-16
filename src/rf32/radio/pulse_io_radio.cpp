#include "rf32/radio/pulse_io_radio.h"

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace radio {

// --- PulseIoRadio ---

void PulseIoRadio::play(const protocols::PulseProtocol &protocol, const Message &message) {
    io_.setCapture(false);  // Most receivers also hear our own transmitter
    hal::BitBangSink sink(io_);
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
