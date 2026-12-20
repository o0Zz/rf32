#pragma once

#include "rf32/platform/flash.h"

// Settings storage (FlashRegion) in the EEPROM of the board, with the standard EEPROM library
// of the core: AVR (Uno: 1 KB, Mega: 4 KB), megaAVR, ESP8266, ESP32, RP2040 (arduino-pico), STM32
// (emulated), Renesas (Uno R4). Other cores: not built. Define RF32_NO_EEPROM to leave it out.
// On ESP32, esp32::PartitionFlash also works under Arduino.

#if defined(ARDUINO) && !defined(RF32_NO_EEPROM) && !defined(ARDUINO_ARCH_MBED) &&                      \
    (defined(ARDUINO_ARCH_AVR) || defined(ARDUINO_ARCH_MEGAAVR) || defined(ESP8266) || defined(ESP32) || \
     defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_STM32) || defined(ARDUINO_ARCH_RENESAS))
#define RF32_HAS_EEPROM 1
#endif

#ifdef RF32_HAS_EEPROM

namespace rf32 {
namespace arduino {

// Uses the EEPROM bytes [offset, offset + 2 * pageSize). Uno: EepromFlash(512) takes the whole 1 KB,
// about twenty Somfy rolling codes.
class EepromFlash : public rf32::ByteMemoryFlash {
public:
    explicit EepromFlash(size_t pageSize = 512, size_t offset = 0);

    // Call before FlashSettings::load(). Cores with a RAM buffered EEPROM (ESP8266, ESP32, RP2040):
    // EEPROM.begin(offset + 2 * pageSize). kInvalidParameters when the EEPROM is too small.
    Result init() override;
    // Buffered cores: EEPROM.end() frees the RAM copy.
    void uninit() override;

protected:
    uint8_t readByte(size_t address) const override;
    void writeByte(size_t address, uint8_t value) override;
    Result commit() override;

private:
    size_t offset_;
};

}  // namespace arduino
}  // namespace rf32

#endif
