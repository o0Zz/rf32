#pragma once

#include "rf32/platform/edge_capture.h"
#include "rf32/platform/pulse_io.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

namespace rf32 {
namespace esp32 {

// ESP-IDF GPIO: TX by gpio_set_level, RX by an any-edge interrupt timestamped with esp_timer.
// Edges closer than minPulseUs are treated as noise and dropped.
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
    static void onEdge(void *arg);

    int txPin_;
    int rxPin_;
    EdgeCapture<512> capture_;
};

}  // namespace esp32
}  // namespace rf32

#endif
