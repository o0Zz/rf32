#pragma once

#include "rf32/storage/rolling_code_store.h"

#ifdef ESP_PLATFORM

namespace rf32 {
namespace storage {

// ESP32 NVS (flash). The application must call nvs_flash_init() first (ESPHome and Arduino do it).
// One key per address in the namespace (default "rf32"): "rc_1A2B3C".
class NvsRollingCodeStore : public RollingCodeStore {
public:
    explicit NvsRollingCodeStore(const char *nvsNamespace = "rf32") : namespace_(nvsNamespace) {}

    uint16_t load(uint32_t address, uint16_t defaultValue) override;
    Result save(uint32_t address, uint16_t code) override;

private:
    const char *namespace_;
};

}  // namespace storage
}  // namespace rf32

#endif
