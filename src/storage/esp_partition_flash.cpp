#include "rf32/storage/esp_partition_flash.h"

#ifdef ESP_PLATFORM

#include "esp_partition.h"

namespace rf32 {
namespace storage {

Result EspPartitionFlash::begin() {
    partition_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, label_);
    if (!partition_) {
        return kDeviceNotFound;
    }
    if (partition_->size < 2 * pageSize()) {
        partition_ = nullptr;
        return kInvalidParameters;
    }
    return kSuccess;
}

Result EspPartitionFlash::read(size_t address, void *data, size_t size) const {
    if (!partition_) {
        return kInvalidState;
    }
    return esp_partition_read(partition_, address, data, size) == ESP_OK ? kSuccess : kReadError;
}

Result EspPartitionFlash::write(size_t address, const void *data, size_t size) {
    if (!partition_) {
        return kInvalidState;
    }
    return esp_partition_write(partition_, address, data, size) == ESP_OK ? kSuccess : kWriteError;
}

Result EspPartitionFlash::erasePage(uint8_t page) {
    if (!partition_ || page > 1) {
        return kInvalidState;
    }
    return esp_partition_erase_range(partition_, page * pageSize(), pageSize()) == ESP_OK ? kSuccess : kWriteError;
}

}  // namespace storage
}  // namespace rf32

#endif
