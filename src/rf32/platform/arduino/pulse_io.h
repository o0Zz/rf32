#pragma once

#include "rf32/platform/edge_capture.h"
#include "rf32/platform/pulse_io.h"

#ifdef ARDUINO

#include <Arduino.h>

namespace rf32 {
namespace arduino {

// Arduino GPIO: TX by digitalWrite, RX by attachInterrupt(CHANGE) timestamped with micros().
// One instance only (the interrupt handler has no argument on every core). rxPin must support
// interrupts (pins 2 or 3 on an AVR Uno).
// txPin == rxPin: one data pin for both (RFM69 DIO2), an input while capturing, an output otherwise.
class PulseIo : public rf32::PulseIo {
public:
    PulseIo(int txPin, int rxPin, uint32_t minPulseUs = 80);

    Result init() override;
    void uninit() override;
    void setTx(bool level) override;
    void setCapture(bool enabled) override;
    bool readPulse(Pulse &pulse) override;
    uint32_t droppedPulses() const override { return capture_.dropped(); }

private:
    static void onEdge();

    int txPin_;
    int rxPin_;
#if defined(__AVR__)
    EdgeCapture<128> capture_;
#else
    EdgeCapture<512> capture_;
#endif
};

}  // namespace arduino
}  // namespace rf32

#endif
