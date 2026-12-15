#include "rf32/storage/nvs_rolling_code_store.h"
#include "rf32/storage/rolling_code_store.h"

#include <stdio.h>

#ifdef ESP_PLATFORM
#include "nvs.h"
#endif

namespace rf32 {
namespace storage {

constexpr size_t MemoryRollingCodeStore::kCapacity;

uint16_t MemoryRollingCodeStore::load(uint32_t address, uint16_t defaultValue) {
    for (const Entry &entry : entries_) {
        if (entry.used && entry.address == address) {
            return entry.code;
        }
    }
    return defaultValue;
}

Result MemoryRollingCodeStore::save(uint32_t address, uint16_t code) {
    Entry *free = nullptr;
    for (Entry &entry : entries_) {
        if (entry.used && entry.address == address) {
            entry.code = code;
            return kSuccess;
        }
        if (!entry.used && !free) {
            free = &entry;
        }
    }
    if (!free) {
        return kFull;
    }
    *free = {address, code, true};
    return kSuccess;
}

#ifdef ESP_PLATFORM

namespace {
void keyFor(uint32_t address, char (&key)[16]) {
    snprintf(key, sizeof(key), "rc_%06lX", static_cast<unsigned long>(address & 0xFFFFFF));
}
}  // namespace

uint16_t NvsRollingCodeStore::load(uint32_t address, uint16_t defaultValue) {
    nvs_handle_t handle;
    if (nvs_open(namespace_, NVS_READONLY, &handle) != ESP_OK) {
        return defaultValue;
    }
    char key[16];
    keyFor(address, key);
    uint16_t value = defaultValue;
    if (nvs_get_u16(handle, key, &value) != ESP_OK) {
        value = defaultValue;
    }
    nvs_close(handle);
    return value;
}

Result NvsRollingCodeStore::save(uint32_t address, uint16_t code) {
    nvs_handle_t handle;
    if (nvs_open(namespace_, NVS_READWRITE, &handle) != ESP_OK) {
        return kWriteError;
    }
    char key[16];
    keyFor(address, key);
    esp_err_t err = nvs_set_u16(handle, key, code);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err == ESP_OK ? kSuccess : kWriteError;
}

#endif

}  // namespace storage
}  // namespace rf32
