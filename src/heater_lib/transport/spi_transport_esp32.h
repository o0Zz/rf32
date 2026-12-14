#pragma once

#include "heater_lib/transport/spi_transport.h"

#ifdef ESP_PLATFORM

#include "driver/spi_master.h"

namespace heater_lib {
namespace transport {

class SpiTransportESP32 : public SpiTransport {
public:
    SpiTransportESP32(spi_host_device_t host,
                      int sckPin,
                      int mosiPin,
                      int misoPin,
                      int csPin,
                      int clockHz = 1000000);

    Result open() override;
    Result close() override;
    Result select() override;
    void deselect() override;
    Result transfer(uint8_t *buffer, size_t size) override;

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
}  // namespace heater_lib

#endif
