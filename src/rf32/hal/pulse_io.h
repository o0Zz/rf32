#pragma once

#include "rf32/core/pulse.h"
#include "rf32/core/result.h"

// Platform pins for OOK radios: one output (TX data) and one input captured on every edge (RX data).

namespace rf32 {
namespace hal {

class PulseIo {
public:
    virtual ~PulseIo() = default;

    virtual Result begin() = 0;

    // TX data pin. Kept low when not transmitting.
    virtual void setTx(bool level) = 0;

    // Enables or disables the RX edge interrupt. Enabling also clears the captured pulses.
    virtual void setCapture(bool enabled) = 0;

    // Next captured pulse, in order. False when empty. Called from the application loop.
    virtual bool readPulse(Pulse &pulse) = 0;

    // Pulses lost because the application did not read them fast enough.
    virtual uint32_t droppedPulses() const { return 0; }
};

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

}  // namespace hal
}  // namespace rf32
