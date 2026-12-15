#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"
#include "rf32/hal/flash.h"

// Generic key / value settings (strings).
// Used for the Somfy rolling codes, usable by the application for its own configuration.

namespace rf32 {
namespace storage {

class Settings {
public:
    static constexpr size_t kMaxKeyLength = 31;
    static constexpr size_t kMaxValueLength = 127;

    using Visitor = void (*)(const char *key, const char *value, void *context);

    virtual ~Settings() = default;

    // Opens the storage. Call once before anything else.
    virtual Result load() = 0;

    // Stored immediately (no separate save step). Key: 1..31 chars, value: 0..127 chars.
    virtual Result set(const char *key, const char *value) = 0;

    // Copies the value into `out` (terminated). kNoData when the key does not exist,
    // kInvalidParameters when `out` is too small.
    virtual Result get(const char *key, char *out, size_t size) const = 0;

    virtual Result remove(const char *key) = 0;
    virtual Result clear() = 0;

    // Calls `visitor` once per key (current value).
    virtual Result forEach(Visitor visitor, void *context) const = 0;

    // Helpers on top of set() / get()
    bool has(const char *key) const;
    int32_t getInt32(const char *key, int32_t defaultValue = 0) const;
    Result setInt32(const char *key, int32_t value);
};

// Settings stored as an append-only log on two flash pages (hal::FlashRegion):
//  - set() appends a record (key, value, CRC) after the last one: no erase, little wear.
//  - When the active page is full, the current values are copied to the other page, and only
//    then is that page marked active (header with a higher sequence number written last).
//  - A power cut never loses the previous values: a half-written record fails its CRC and is
//    ignored, a half-done copy leaves the old page active.
class FlashSettings : public Settings {
public:
    explicit FlashSettings(hal::FlashRegion &flash) : flash_(flash) {}

    Result load() override;
    Result set(const char *key, const char *value) override;
    Result get(const char *key, char *out, size_t size) const override;
    Result remove(const char *key) override;
    Result clear() override;
    Result forEach(Visitor visitor, void *context) const override;

    // Bytes used in the active page (header included), for diagnostics.
    size_t usedBytes() const { return end_; }

private:
    struct Record {
        size_t offset;
        size_t size;  // Bytes on flash, padding included
        uint8_t keyLength;
        uint8_t valueLength;
        bool removed;
    };

    Result append(const char *key, const char *value, bool removed);
    Result compact(const char *key, const char *value, bool removed);
    Result format(uint8_t page, uint32_t sequence);
    bool readRecord(uint8_t page, size_t offset, Record &record) const;
    size_t bodyAddress(uint8_t page, const Record &record) const;
    // Copies the key and / or the value (terminated) of a record; nullptr to skip one.
    bool readText(uint8_t page, const Record &record, char *key, char *value) const;
    bool keyEquals(uint8_t page, const Record &record, const char *key, size_t keyLength) const;
    bool isLatest(uint8_t page, const Record &record) const;
    Result writeRecord(uint8_t page, size_t offset, const char *key, const char *value, bool removed,
                       size_t &written);

    hal::FlashRegion &flash_;
    bool loaded_{false};
    uint8_t page_{0};
    uint32_t sequence_{0};
    size_t end_{0};      // First free byte in the active page
    bool dirty_{false};  // Unreadable bytes after the last record: compact before writing
};

}  // namespace storage
}  // namespace rf32
