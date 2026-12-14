#pragma once

#include "heater_lib/transport/spi_transport.h"

#ifdef ARDUINO

#include <Arduino.h>
#include <SPI.h>

namespace heater_lib {
namespace transport {

class SpiTransportArduino : public SpiTransport {
public:
    // misoPin is read after CSn goes low to detect CHIP_RDYn.
    SpiTransportArduino(SPIClass &spi, uint8_t csPin, uint8_t misoPin = MISO, uint32_t clockHz = 1000000);

    Result open() override;
    Result close() override;
    Result select() override;
    void deselect() override;
    Result transfer(uint8_t *buffer, size_t size) override;

private:
    SPIClass &spi_;
    uint8_t csPin_;
    uint8_t misoPin_;
    SPISettings settings_;
};

}  // namespace transport
}  // namespace heater_lib

#endif
