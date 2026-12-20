#pragma once

#include "rf32/core/pulse.h"
#include "rf32/core/result.h"

// Platform pins for OOK radios: one output (TX data) and one input captured on every edge (RX data).

namespace rf32 {

class PulseIo {
public:
    virtual ~PulseIo() = default;

    virtual Result init() = 0;
    // Stops the capture, TX low, releases the pins and the interrupt. init() again to restart.
    virtual void uninit() = 0;

    // TX data pin. Kept low when not transmitting.
    virtual void setTx(bool level) = 0;

    // Enables or disables the RX edge interrupt. Enabling also clears the captured pulses.
    virtual void setCapture(bool enabled) = 0;

    // Next captured pulse, in order. False when empty. Called from the application loop.
    virtual bool readPulse(Pulse &pulse) = 0;

    // Pulses lost because the application did not read them fast enough.
    virtual uint32_t droppedPulses() const { return 0; }
};

}  // namespace rf32
