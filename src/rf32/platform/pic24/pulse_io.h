#pragma once

#include "rf32/platform/edge_capture.h"
#include "rf32/platform/pic24/pins.h"
#include "rf32/platform/pulse_io.h"

#if defined(__XC16__)

namespace rf32 {
namespace pic24 {

// TX by the port latch, RX by the change notification interrupt timestamped with time_now_us().
// One instance only (one interrupt vector for every CN pin). invertRx: the receiver outputs low
// while it hears a carrier.
class PulseIo : public rf32::PulseIo {
public:
    PulseIo(PinName tx, PinName rx, uint32_t minPulseUs = 80, bool invertRx = false)
        : tx_(tx), rx_(rx), invertRx_(invertRx), capture_(minPulseUs) {}

    Result init() override;
    void uninit() override;
    void setTx(bool level) override { tx_.write(level); }
    void setCapture(bool enabled) override;
    bool readPulse(Pulse &pulse) override { return capture_.pop(pulse); }
    uint32_t droppedPulses() const override { return capture_.dropped(); }

    void onEdge();  // Called by the CN interrupt

private:
    Pin tx_;
    Pin rx_;
    bool invertRx_;
    EdgeCapture<256> capture_;
};

}  // namespace pic24
}  // namespace rf32

#endif
