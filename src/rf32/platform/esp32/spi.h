#pragma once

#include "rf32/platform/gpio.h"
#include "rf32/platform/spi.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "driver/spi_master.h"

namespace rf32 {
namespace esp32 {

// ESP-IDF SPI master. Several instances (one per CC1101) can share the same host and pins:
// the first one initialises the bus, the others join it. CSn is an OutputPin (esp32::Pin), driven
// by hand: the CC1101 needs a MISO check after CSn goes low (misoHigh()).
// Shared bus: call init(true) on every CSn pin before the first radio starts, a floating CSn lets
// the other chip answer on MISO.
class SpiTransport : public rf32::SpiTransport {
public:
    SpiTransport(spi_host_device_t host, int sckPin, int mosiPin, int misoPin, OutputPin &cs, int clockHz = 1000000);

    Result init() override;
    void uninit() override;  // CSn stays high (not released): see the shared bus note above
    Result select() override;
    void deselect() override;
    bool misoHigh() override;
    Result transfer(uint8_t *buffer, size_t size) override;

private:
    spi_host_device_t host_;
    int sckPin_;
    int mosiPin_;
    int misoPin_;
    OutputPin &cs_;
    int clockHz_;
    spi_device_handle_t device_{nullptr};
    bool busOwner_{false};
    bool selected_{false};
};

}  // namespace esp32
}  // namespace rf32

#endif
