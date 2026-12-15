#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"

namespace rf32 {
namespace storage {

// Persistent counters (Somfy RTS rolling codes). The receiver rejects codes it already saw, so the
// value must survive reboots: store it in flash (NvsRollingCodeStore, ESPHome preferences, ...).
class RollingCodeStore {
public:
    virtual ~RollingCodeStore() = default;
    virtual uint16_t load(uint32_t address, uint16_t defaultValue) = 0;
    virtual Result save(uint32_t address, uint16_t code) = 0;
};

// RAM only: lost on reboot. For tests, or when the application persists the codes itself.
class MemoryRollingCodeStore : public RollingCodeStore {
public:
    static constexpr size_t kCapacity = 8;

    uint16_t load(uint32_t address, uint16_t defaultValue) override;
    Result save(uint32_t address, uint16_t code) override;

private:
    struct Entry {
        uint32_t address;
        uint16_t code;
        bool used;
    };
    Entry entries_[kCapacity]{};
};

}  // namespace storage
}  // namespace rf32
