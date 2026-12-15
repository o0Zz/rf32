#ifdef ARDUINO

#include "rf32/platform/arduino/spi_transport.h"

namespace rf32 {
namespace arduino {

namespace {
constexpr uint32_t kChipReadyTimeoutMs = 5;
}  // namespace

SpiTransport::SpiTransport(SPIClass &spi, uint8_t csPin, uint8_t misoPin, uint32_t clockHz)
    : spi_(spi), csPin_(csPin), misoPin_(misoPin), settings_(clockHz, MSBFIRST, SPI_MODE0) {}

#if defined(ESP32)
SpiTransport::SpiTransport(SPIClass &spi, int8_t sckPin, int8_t mosiPin, int8_t misoPin,
                                         uint8_t csPin, uint32_t clockHz)
    : spi_(spi),
      csPin_(csPin),
      misoPin_(static_cast<uint8_t>(misoPin)),
      sckPin_(sckPin),
      mosiPin_(mosiPin),
      settings_(clockHz, MSBFIRST, SPI_MODE0) {}
#endif

void SpiTransport::holdDeselected(uint8_t csPin) {
    pinMode(csPin, OUTPUT);
    digitalWrite(csPin, HIGH);
}

Result SpiTransport::open() {
    pinMode(csPin_, OUTPUT);
    digitalWrite(csPin_, HIGH);
#if defined(ESP32)
    if (sckPin_ >= 0) {
        spi_.begin(sckPin_, static_cast<int8_t>(misoPin_), mosiPin_, -1);  // Shared bus: begin() twice is harmless
        return kSuccess;
    }
#endif
    spi_.begin();
    return kSuccess;
}

Result SpiTransport::close() {
    digitalWrite(csPin_, HIGH);
    return kSuccess;  // The bus may be shared: leave it running
}

Result SpiTransport::select() {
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

void SpiTransport::deselect() {
    digitalWrite(csPin_, HIGH);
    spi_.endTransaction();
}

Result SpiTransport::transfer(uint8_t *buffer, size_t size) {
    if (!buffer || size == 0) {
        return kInvalidParameters;
    }
    for (size_t i = 0; i < size; ++i) {
        buffer[i] = spi_.transfer(buffer[i]);
    }
    return kSuccess;
}

}  // namespace arduino
}  // namespace rf32

#endif  // ARDUINO
