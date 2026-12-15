#pragma once

#include "rf32/transport/spi_transport.h"

#ifdef ARDUINO

#include <Arduino.h>
#include <SPI.h>

namespace rf32 {
namespace transport {

class SpiTransportArduino : public SpiTransport {
public:
    // Default SPI pins of the board. misoPin is read after CSn goes low to detect CHIP_RDYn.
    SpiTransportArduino(SPIClass &spi, uint8_t csPin, uint8_t misoPin = MISO, uint32_t clockHz = 1000000);

#if defined(ESP32)
    // ESP32: any pins.
    SpiTransportArduino(SPIClass &spi, int8_t sckPin, int8_t mosiPin, int8_t misoPin, uint8_t csPin,
                        uint32_t clockHz = 1000000);
#endif

    Result open() override;
    Result close() override;
    Result select() override;
    void deselect() override;
    Result transfer(uint8_t *buffer, size_t size) override;

    // Drives a CSn pin high (see esp32::SpiTransport::holdDeselected).
    static void holdDeselected(uint8_t csPin);

private:
    SPIClass &spi_;
    uint8_t csPin_;
    uint8_t misoPin_;
    int8_t sckPin_{-1};
    int8_t mosiPin_{-1};
    SPISettings settings_;
};

}  // namespace transport
}  // namespace rf32

#endif
