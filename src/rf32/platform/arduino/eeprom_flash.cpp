#include "rf32/platform/arduino/eeprom_flash.h"

#ifdef RF32_HAS_EEPROM

#include <EEPROM.h>

// Cores whose EEPROM library is a RAM copy of a flash area: EEPROM.begin(size) first, commit() to save.
#if defined(ESP8266) || defined(ESP32) || defined(ARDUINO_ARCH_RP2040)
#define RF32_EEPROM_BUFFERED 1
#endif

namespace rf32 {
namespace arduino {

EepromFlash::EepromFlash(size_t pageSize, size_t offset) : ByteMemoryFlash(pageSize), offset_(offset) {}

Result EepromFlash::init() {
    const size_t size = offset_ + 2 * pageSize();
#ifdef RF32_EEPROM_BUFFERED
    EEPROM.begin(size);
#endif
    return static_cast<size_t>(EEPROM.length()) >= size ? kSuccess : kInvalidParameters;
}

void EepromFlash::uninit() {
#ifdef RF32_EEPROM_BUFFERED
    EEPROM.end();
#endif
}

uint8_t EepromFlash::readByte(size_t address) const { return EEPROM.read(static_cast<int>(offset_ + address)); }

void EepromFlash::writeByte(size_t address, uint8_t value) { EEPROM.write(static_cast<int>(offset_ + address), value); }

Result EepromFlash::commit() {
#ifdef RF32_EEPROM_BUFFERED
    return EEPROM.commit() ? kSuccess : kWriteError;
#else
    return kSuccess;
#endif
}

}  // namespace arduino
}  // namespace rf32

#endif
