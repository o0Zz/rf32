#pragma once

#include "rf32/io/pulse_io.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

namespace rf32 {
namespace io {

// ESP-IDF GPIO: TX by gpio_set_level, RX by an any-edge interrupt timestamped with esp_timer.
// Edges closer than minPulseUs are treated as noise and dropped.
class PulseIoEsp32 : public PulseIo {
public:
    PulseIoEsp32(int txPin, int rxPin, uint32_t minPulseUs = 80);

    Result begin() override;
    void setTx(bool level) override;
    void setCapture(bool enabled) override;
    bool readPulse(Pulse &pulse) override;
    uint32_t droppedPulses() const override { return ring_.dropped(); }

private:
    static void onEdge(void *arg);

    int txPin_;
    int rxPin_;
    uint32_t minPulseUs_;
    volatile uint32_t lastEdgeUs_{0};
    PulseRing<512> ring_;
};

}  // namespace io
}  // namespace rf32

#endif
