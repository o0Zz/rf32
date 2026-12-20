#pragma once

#include "rf32/platform/pulse_io.h"
#include "rf32/radio/radio.h"

namespace rf32 {
namespace radio {

// Plays pulses on the TX pin with absolute deadlines, so the delays do not drift.
// Long pulses (> 20 ms) sleep instead of spinning.
class BitBangSink : public PulseSink {
public:
    explicit BitBangSink(PulseIo &io);
    void pulse(bool level, uint32_t durationUs) override;
    void finish();  // TX pin low

private:
    PulseIo &io_;
    uint32_t deadlineUs_;
    bool level_{false};
};

// Merges consecutive pulses with the same level (left over when the edge filter drops a glitch).
// Returns a pulse once the next one, with the other level, has started.
class PulseMerger {
public:
    bool next(PulseIo &io, Pulse &pulse);
    void clear() { pending_ = false; }

private:
    Pulse current_{};
    bool pending_{false};
};

// Pulse radio whose data pins go through a PulseIo: capture with pulse merging, bit-banged TX.
class PulseIoRadio : public PulseRadio {
public:
    bool readPulse(Pulse &pulse) override { return merger_.next(io_, pulse); }

protected:
    explicit PulseIoRadio(PulseIo &io) : io_(io) {}

    // Plays the protocol's pulses on the TX pin. Capture is stopped during the transmission.
    void play(const protocols::PulseProtocol &protocol, const Message &message);
    void startCapture();

    PulseIo &io_;

private:
    PulseMerger merger_;
};

// Plain 433 MHz modules without SPI (FS1000A transmitter, RXB6 / SRX882 receiver):
// fixed frequency, only the data pins.
class GpioPulseRadio : public PulseIoRadio {
public:
    explicit GpioPulseRadio(PulseIo &io) : PulseIoRadio(io) {}

    Result init() override;
    void uninit() override { io_.uninit(); }
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;
};

}  // namespace radio
}  // namespace rf32
