#ifdef ARDUINO

#include "rf32/platform/arduino/spi.h"

namespace rf32 {
namespace arduino {

namespace {
constexpr uint32_t kChipReadyTimeoutMs = 5;
}  // namespace

SpiTransport::SpiTransport(SPIClass &spi, OutputPin &cs, uint8_t misoPin, uint32_t clockHz)
    : spi_(spi), cs_(cs), misoPin_(misoPin), settings_(clockHz, MSBFIRST, SPI_MODE0) {}

#if defined(ESP32)
SpiTransport::SpiTransport(SPIClass &spi, int8_t sckPin, int8_t mosiPin, int8_t misoPin, OutputPin &cs,
                           uint32_t clockHz)
    : spi_(spi),
      cs_(cs),
      misoPin_(static_cast<uint8_t>(misoPin)),
      sckPin_(sckPin),
      mosiPin_(mosiPin),
      settings_(clockHz, MSBFIRST, SPI_MODE0) {}
#endif

Result SpiTransport::init() {
    const Result ret = cs_.init(true);
    if (ret != kSuccess) {
        return ret;
    }
#if defined(ESP32)
    if (sckPin_ >= 0) {
        spi_.begin(sckPin_, static_cast<int8_t>(misoPin_), mosiPin_, -1);  // Shared bus: SPI.begin() twice is harmless
        return kSuccess;
    }
#endif
    spi_.begin();
    return kSuccess;
}

void SpiTransport::uninit() {
    cs_.write(true);  // The bus may be shared: leave it running, CSn high
}

Result SpiTransport::select() {
    spi_.beginTransaction(settings_);
    cs_.write(false);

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
    cs_.write(true);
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
