#pragma once

#include "rf32/hal/pulse_io.h"
#include "rf32/radio/radio.h"

namespace rf32 {
namespace radio {

// Pulse radio whose data pins go through a PulseIo: capture with pulse merging, bit-banged TX.
class PulseIoRadio : public PulseRadio {
public:
    bool readPulse(Pulse &pulse) override { return merger_.next(io_, pulse); }

protected:
    explicit PulseIoRadio(hal::PulseIo &io) : io_(io) {}

    // Plays the protocol's pulses on the TX pin. Capture is stopped during the transmission.
    void play(const protocols::PulseProtocol &protocol, const Message &message);
    void startCapture();

    hal::PulseIo &io_;

private:
    hal::PulseMerger merger_;
};

// Plain 433 MHz modules without SPI (FS1000A transmitter, RXB6 / SRX882 receiver):
// fixed frequency, only the data pins.
class GpioPulseRadio : public PulseIoRadio {
public:
    explicit GpioPulseRadio(hal::PulseIo &io) : PulseIoRadio(io) {}

    Result begin() override;
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;
};

}  // namespace radio
}  // namespace rf32
