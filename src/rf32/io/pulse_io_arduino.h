#pragma once

#include "rf32/io/edge_capture.h"
#include "rf32/io/pulse_io.h"

#ifdef ARDUINO

#include <Arduino.h>

namespace rf32 {
namespace io {

// Arduino GPIO: TX by digitalWrite, RX by attachInterrupt(CHANGE) timestamped with micros().
// One instance only (the interrupt handler has no argument on every core). rxPin must support
// interrupts (pins 2 or 3 on an AVR Uno).
class PulseIoArduino : public PulseIo {
public:
    PulseIoArduino(int txPin, int rxPin, uint32_t minPulseUs = 80);

    Result begin() override;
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

}  // namespace io
}  // namespace rf32

#endif
