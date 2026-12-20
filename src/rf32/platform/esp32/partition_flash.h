#pragma once

#include "rf32/platform/flash.h"

#ifdef ESP_PLATFORM

#include "esp_partition.h"

namespace rf32 {
namespace esp32 {

// Settings flash (FlashRegion) on an ESP32 data partition of at least two 4 KB sectors (the first two are used).
// Works with ESP-IDF and with Arduino on ESP32 (the Arduino core is built on ESP-IDF): put a
// partitions.csv with this line next to the sketch.
// partitions.csv:   rf32,  data, 0x40,  ,  0x2000
class PartitionFlash : public rf32::FlashRegion {
public:
    explicit PartitionFlash(const char *label = "rf32") : label_(label) {}

    // Finds the partition. kDeviceNotFound when the partition table has no such label.
    Result init() override;
    void uninit() override { partition_ = nullptr; }

    size_t pageSize() const override { return 4096; }
    Result read(size_t address, void *data, size_t size) const override;
    Result write(size_t address, const void *data, size_t size) override;
    Result erasePage(uint8_t page) override;

private:
    const char *label_;
    const esp_partition_t *partition_{nullptr};
};

}  // namespace esp32
}  // namespace rf32

#endif
