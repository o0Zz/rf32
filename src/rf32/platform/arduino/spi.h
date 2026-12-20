#pragma once

#include "rf32/platform/gpio.h"
#include "rf32/platform/spi.h"

#ifdef ARDUINO

#include <Arduino.h>
#include <SPI.h>

namespace rf32 {
namespace arduino {

// CSn is an OutputPin (arduino::Pin). Shared bus: call init(true) on every CSn pin before the
// first radio starts, a floating CSn lets the other chip answer on MISO.
class SpiTransport : public rf32::SpiTransport {
public:
    // Default SPI pins of the board. misoPin is read by misoHigh() (CC1101 CHIP_RDYn).
    SpiTransport(SPIClass &spi, OutputPin &cs, uint8_t misoPin = MISO, uint32_t clockHz = 1000000);

#if defined(ESP32)
    // ESP32: any pins.
    SpiTransport(SPIClass &spi, int8_t sckPin, int8_t mosiPin, int8_t misoPin, OutputPin &cs,
                 uint32_t clockHz = 1000000);
#endif

    Result init() override;
    void uninit() override;
    Result select() override;
    void deselect() override;
    bool misoHigh() override;
    Result transfer(uint8_t *buffer, size_t size) override;

private:
    SPIClass &spi_;
    OutputPin &cs_;
    uint8_t misoPin_;
    int8_t sckPin_{-1};
    int8_t mosiPin_{-1};
    SPISettings settings_;
};

}  // namespace arduino
}  // namespace rf32

#endif
