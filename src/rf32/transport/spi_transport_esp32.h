#pragma once

#include "rf32/transport/spi_transport.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "driver/spi_master.h"

namespace rf32 {
namespace transport {

// ESP-IDF SPI master. Several instances (one per CC1101) can share the same host and pins:
// the first one initialises the bus, the others join it.
class SpiTransportESP32 : public SpiTransport {
public:
    SpiTransportESP32(spi_host_device_t host, int sckPin, int mosiPin, int misoPin, int csPin, int clockHz = 1000000);

    Result open() override;
    Result close() override;
    Result select() override;
    void deselect() override;
    Result transfer(uint8_t *buffer, size_t size) override;

    // Drives a CSn pin high. Call it for every radio on a shared bus before the first one is
    // initialised: a floating CSn lets the other chip answer on MISO.
    static void holdDeselected(int csPin);

private:
    spi_host_device_t host_;
    int sckPin_;
    int mosiPin_;
    int misoPin_;
    int csPin_;
    int clockHz_;
    spi_device_handle_t device_{nullptr};
    bool busOwner_{false};
    bool selected_{false};
};

}  // namespace transport
}  // namespace rf32

#endif
