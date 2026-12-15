#include <string.h>

#include "rf32/hal/flash.h"

namespace rf32 {
namespace hal {

namespace {
constexpr uint8_t kFree = 0xFF;  // Erased NOR flash
}  // namespace

constexpr size_t RamFlash::kMaxPageSize;

RamFlash::RamFlash(size_t pageSize) : pageSize_(pageSize > kMaxPageSize ? kMaxPageSize : pageSize) {
    memset(data_, kFree, sizeof(data_));
}

Result RamFlash::read(size_t address, void *data, size_t size) const {
    if (address + size > 2 * pageSize_) {
        return kInvalidParameters;
    }
    memcpy(data, &data_[address], size);
    return kSuccess;
}

Result RamFlash::write(size_t address, const void *data, size_t size) {
    if (address + size > 2 * pageSize_) {
        return kInvalidParameters;
    }
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) {
        if (limited_) {
            if (budget_ == 0) {
                return kWriteError;
            }
            --budget_;
        }
        data_[address + i] &= bytes[i];  // NOR flash: bits only go from 1 to 0
    }
    return kSuccess;
}

Result RamFlash::erasePage(uint8_t page) {
    if (page > 1) {
        return kInvalidParameters;
    }
    if (limited_ && budget_ == 0) {
        return kWriteError;
    }
    memset(&data_[page * pageSize_], kFree, pageSize_);
    return kSuccess;
}

}  // namespace hal
}  // namespace rf32
