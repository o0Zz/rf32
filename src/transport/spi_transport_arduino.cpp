#ifdef ARDUINO

#include "heater_lib/transport/spi_transport_arduino.h"

namespace heater_lib {
namespace transport {

namespace {
constexpr uint32_t kChipReadyTimeoutMs = 5;
}  // namespace

SpiTransportArduino::SpiTransportArduino(SPIClass &spi, uint8_t csPin, uint8_t misoPin, uint32_t clockHz)
    : spi_(spi), csPin_(csPin), misoPin_(misoPin), settings_(clockHz, MSBFIRST, SPI_MODE0) {}

Result SpiTransportArduino::open() {
    pinMode(csPin_, OUTPUT);
    digitalWrite(csPin_, HIGH);
    spi_.begin();
    return kSuccess;
}

Result SpiTransportArduino::close() {
    digitalWrite(csPin_, HIGH);
    spi_.end();
    return kSuccess;
}

Result SpiTransportArduino::select() {
    spi_.beginTransaction(settings_);
    digitalWrite(csPin_, LOW);

    const uint32_t start = millis();
    while (digitalRead(misoPin_) != LOW) {
        if (millis() - start > kChipReadyTimeoutMs) {
            deselect();
            return kTimeout;
        }
    }
    return kSuccess;
}

void SpiTransportArduino::deselect() {
    digitalWrite(csPin_, HIGH);
    spi_.endTransaction();
}

Result SpiTransportArduino::transfer(uint8_t *buffer, size_t size) {
    if (!buffer || size == 0) {
        return kInvalidParameters;
    }
    for (size_t i = 0; i < size; ++i) {
        buffer[i] = spi_.transfer(buffer[i]);
    }
    return kSuccess;
}

}  // namespace transport
}  // namespace heater_lib

#endif  // ARDUINO
