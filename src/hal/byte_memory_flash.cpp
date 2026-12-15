#include "rf32/hal/flash.h"

namespace rf32 {
namespace hal {

Result ByteMemoryFlash::read(size_t address, void *data, size_t size) const {
    if (!data || address + size > 2 * pageSize_) {
        return kInvalidParameters;
    }
    uint8_t *bytes = static_cast<uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) {
        bytes[i] = readByte(address + i);
    }
    return kSuccess;
}

Result ByteMemoryFlash::write(size_t address, const void *data, size_t size) {
    if (!data || address + size > 2 * pageSize_) {
        return kInvalidParameters;
    }
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) {
        const uint8_t old = readByte(address + i);
        const uint8_t value = old & bytes[i];  // NOR flash: bits only go from 1 to 0
        if (value != old) {
            writeByte(address + i, value);
        }
    }
    return commit();
}

Result ByteMemoryFlash::erasePage(uint8_t page) {
    if (page > 1) {
        return kInvalidParameters;
    }
    const size_t start = page * pageSize_;
    for (size_t i = 0; i < pageSize_; ++i) {
        if (readByte(start + i) != 0xFF) {
            writeByte(start + i, 0xFF);
        }
    }
    return commit();
}

}  // namespace hal
}  // namespace rf32
