#include "rf32/storage/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Flash layout (each of the 2 pages):
//   0  page header: magic "R32S" (4 bytes), sequence number (4 bytes, little endian)
//   8  records, back to back, each padded to 4 bytes:
//        byte 0  key length (1..31), | 0x40 when the record removes the key. 0xFF = free space
//        byte 1  value length (0..127)
//        byte 2-3 CRC-16/CCITT of bytes 0-1, key and value (little endian)
//        key, value (no terminator), padding 0xFF
// The active page is the one with a valid header and the highest sequence number.

namespace rf32 {
namespace storage {

namespace {

constexpr uint8_t kMagic[4] = {'R', '3', '2', 'S'};
constexpr size_t kHeaderSize = 8;
constexpr size_t kRecordHeaderSize = 4;
constexpr uint8_t kRemovedFlag = 0x40;
constexpr uint8_t kLengthMask = 0x3F;
constexpr uint8_t kFree = 0xFF;

// Page header, written in two steps: sequence first, magic last. A page whose header write was
// cut has no valid magic and is ignored.

constexpr size_t padded(size_t size) {
    return (size + 3u) & ~static_cast<size_t>(3u);
}

uint16_t crc16(uint16_t crc, const uint8_t *data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
        }
    }
    return crc;
}

bool validKey(const char *key, size_t &length) {
    if (!key) {
        return false;
    }
    length = strlen(key);
    return length >= 1 && length <= Settings::kMaxKeyLength;
}

Result writeHeader(FlashRegion &flash, uint8_t page, uint32_t sequence) {
    uint8_t seq[4];
    for (int i = 0; i < 4; ++i) {
        seq[i] = static_cast<uint8_t>(sequence >> (8 * i));
    }
    const size_t base = page * flash.pageSize();
    const Result ret = flash.write(base + 4, seq, sizeof(seq));
    return ret == kSuccess ? flash.write(base, kMagic, sizeof(kMagic)) : ret;
}

}  // namespace

constexpr size_t Settings::kMaxKeyLength;
constexpr size_t Settings::kMaxValueLength;
constexpr size_t RamFlash::kMaxPageSize;

// --- Settings helpers ---

bool Settings::has(const char *key) const {
    char value[kMaxValueLength + 1];
    return get(key, value, sizeof(value)) == kSuccess;
}

int32_t Settings::getInt32(const char *key, int32_t defaultValue) const {
    char value[kMaxValueLength + 1];
    if (get(key, value, sizeof(value)) != kSuccess || value[0] == '\0') {
        return defaultValue;
    }
    char *end = nullptr;
    const long parsed = strtol(value, &end, 0);
    return (end && *end == '\0') ? static_cast<int32_t>(parsed) : defaultValue;
}

Result Settings::setInt32(const char *key, int32_t value) {
    char text[16];
    snprintf(text, sizeof(text), "%ld", static_cast<long>(value));
    return set(key, text);
}

// --- FlashSettings ---

Result FlashSettings::format(uint8_t page, uint32_t sequence) {
    const Result ret = flash_.erasePage(page);
    return ret == kSuccess ? writeHeader(flash_, page, sequence) : ret;
}

Result FlashSettings::load() {
    loaded_ = false;
    const size_t pageSize = flash_.pageSize();
    if (pageSize < 64) {
        return kInvalidParameters;
    }

    bool found = false;
    for (uint8_t page = 0; page < 2; ++page) {
        uint8_t header[kHeaderSize];
        if (flash_.read(page * pageSize, header, sizeof(header)) != kSuccess || memcmp(header, kMagic, 4) != 0) {
            continue;
        }
        uint32_t sequence = 0;
        for (int i = 0; i < 4; ++i) {
            sequence |= static_cast<uint32_t>(header[4 + i]) << (8 * i);
        }
        if (sequence == 0xFFFFFFFFu) {
            continue;  // Header not completely written
        }
        if (!found || sequence > sequence_) {
            page_ = page;
            sequence_ = sequence;
            found = true;
        }
    }

    if (!found) {
        // Blank (or unrecognisable) flash: start an empty store
        page_ = 0;
        sequence_ = 1;
        const Result ret = format(page_, sequence_);
        if (ret != kSuccess) {
            return ret;
        }
    }

    // Find the end of the log
    end_ = kHeaderSize;
    dirty_ = false;
    Record record;
    while (readRecord(page_, end_, record)) {
        end_ += record.size;
    }
    if (end_ < pageSize) {
        uint8_t marker = 0;
        flash_.read(page_ * pageSize + end_, &marker, 1);
        dirty_ = marker != kFree;  // Interrupted write: do not append after it
    }

    loaded_ = true;
    return kSuccess;
}

bool FlashSettings::readRecord(uint8_t page, size_t offset, Record &record) const {
    const size_t pageSize = flash_.pageSize();
    if (offset + kRecordHeaderSize > pageSize) {
        return false;
    }
    uint8_t header[kRecordHeaderSize];
    if (flash_.read(page * pageSize + offset, header, sizeof(header)) != kSuccess || header[0] == kFree) {
        return false;
    }
    const uint8_t keyLength = header[0] & kLengthMask;
    const uint8_t valueLength = header[1];
    if ((header[0] & ~(kLengthMask | kRemovedFlag)) != 0 || keyLength == 0 || keyLength > kMaxKeyLength ||
        valueLength > kMaxValueLength) {
        return false;
    }
    const size_t size = padded(kRecordHeaderSize + keyLength + valueLength);
    if (offset + size > pageSize) {
        return false;
    }

    uint8_t body[kMaxKeyLength + kMaxValueLength];
    if (flash_.read(page * pageSize + offset + kRecordHeaderSize, body, keyLength + valueLength) != kSuccess) {
        return false;
    }
    uint16_t crc = crc16(0xFFFF, header, 2);
    crc = crc16(crc, body, keyLength + valueLength);
    if (crc != static_cast<uint16_t>(header[2] | (header[3] << 8))) {
        return false;
    }

    record.offset = offset;
    record.size = size;
    record.keyLength = keyLength;
    record.valueLength = valueLength;
    record.removed = (header[0] & kRemovedFlag) != 0;
    return true;
}

bool FlashSettings::keyEquals(uint8_t page, const Record &record, const char *key, size_t keyLength) const {
    if (record.keyLength != keyLength) {
        return false;
    }
    char stored[kMaxKeyLength];
    if (const_cast<FlashRegion &>(flash_).read(page * flash_.pageSize() + record.offset + kRecordHeaderSize, stored,
                                               keyLength) != kSuccess) {
        return false;
    }
    return memcmp(stored, key, keyLength) == 0;
}

bool FlashSettings::isLatest(uint8_t page, const Record &record) const {
    char key[kMaxKeyLength];
    if (const_cast<FlashRegion &>(flash_).read(page * flash_.pageSize() + record.offset + kRecordHeaderSize, key,
                                               record.keyLength) != kSuccess) {
        return false;
    }
    Record later;
    for (size_t offset = record.offset + record.size; readRecord(page, offset, later); offset += later.size) {
        if (keyEquals(page, later, key, record.keyLength)) {
            return false;
        }
    }
    return true;
}

Result FlashSettings::writeRecord(uint8_t page, size_t offset, const char *key, const char *value, bool removed,
                                  size_t &written) {
    const size_t keyLength = strlen(key);
    const size_t valueLength = value ? strlen(value) : 0;
    const size_t size = padded(kRecordHeaderSize + keyLength + valueLength);
    if (offset + size > flash_.pageSize()) {
        return kFull;
    }

    uint8_t buffer[padded(kRecordHeaderSize + kMaxKeyLength + kMaxValueLength)];
    memset(buffer, kFree, sizeof(buffer));
    buffer[0] = static_cast<uint8_t>(keyLength | (removed ? kRemovedFlag : 0));
    buffer[1] = static_cast<uint8_t>(valueLength);
    memcpy(&buffer[kRecordHeaderSize], key, keyLength);
    if (valueLength) {
        memcpy(&buffer[kRecordHeaderSize + keyLength], value, valueLength);
    }
    uint16_t crc = crc16(0xFFFF, buffer, 2);
    crc = crc16(crc, &buffer[kRecordHeaderSize], keyLength + valueLength);
    buffer[2] = static_cast<uint8_t>(crc & 0xFF);
    buffer[3] = static_cast<uint8_t>(crc >> 8);

    written = size;
    return flash_.write(page * flash_.pageSize() + offset, buffer, size);
}

// Copies the current values to the other page, with `key` replaced by `value` (or dropped when
// removed), then commits that page by writing its header. Nothing is lost if the power fails before.
Result FlashSettings::compact(const char *key, const char *value, bool removed) {
    const uint8_t target = static_cast<uint8_t>(1 - page_);
    Result ret = flash_.erasePage(target);
    if (ret != kSuccess) {
        return ret;
    }

    const size_t keyLength = strlen(key);
    size_t offset = kHeaderSize;
    Record record;
    for (size_t at = kHeaderSize; readRecord(page_, at, record); at += record.size) {
        if (record.removed || !isLatest(page_, record) || keyEquals(page_, record, key, keyLength)) {
            continue;
        }
        char oldKey[kMaxKeyLength + 1];
        char oldValue[kMaxValueLength + 1];
        const size_t base = page_ * flash_.pageSize() + record.offset + kRecordHeaderSize;
        flash_.read(base, oldKey, record.keyLength);
        oldKey[record.keyLength] = '\0';
        flash_.read(base + record.keyLength, oldValue, record.valueLength);
        oldValue[record.valueLength] = '\0';

        size_t written = 0;
        ret = writeRecord(target, offset, oldKey, oldValue, false, written);
        if (ret != kSuccess) {
            return ret;
        }
        offset += written;
    }
    if (!removed) {
        size_t written = 0;
        ret = writeRecord(target, offset, key, value, false, written);
        if (ret != kSuccess) {
            return ret;  // kFull: the old page stays active, unchanged
        }
        offset += written;
    }

    // Header last: until it is written, the old page stays the active one.
    const uint32_t sequence = sequence_ + 1;
    ret = writeHeader(flash_, target, sequence);
    if (ret != kSuccess) {
        return ret;
    }

    page_ = target;
    sequence_ = sequence;
    end_ = offset;
    dirty_ = false;
    return kSuccess;
}

Result FlashSettings::append(const char *key, const char *value, bool removed) {
    if (!loaded_) {
        return kInvalidState;
    }
    size_t keyLength = 0;
    if (!validKey(key, keyLength) || (value && strlen(value) > kMaxValueLength)) {
        return kInvalidParameters;
    }

    const size_t size = padded(kRecordHeaderSize + keyLength + (value ? strlen(value) : 0));
    if (dirty_ || end_ + size > flash_.pageSize()) {
        return compact(key, value, removed);
    }

    size_t written = 0;
    const Result ret = writeRecord(page_, end_, key, value, removed, written);
    if (ret != kSuccess) {
        dirty_ = true;
        return ret;
    }
    end_ += written;
    return kSuccess;
}

Result FlashSettings::set(const char *key, const char *value) {
    if (!value) {
        return kInvalidParameters;
    }
    char current[kMaxValueLength + 1];
    if (get(key, current, sizeof(current)) == kSuccess && strcmp(current, value) == 0) {
        return kSuccess;  // Unchanged: no flash write
    }
    return append(key, value, false);
}

Result FlashSettings::remove(const char *key) {
    if (!has(key)) {
        return kSuccess;
    }
    return append(key, nullptr, true);
}

Result FlashSettings::get(const char *key, char *out, size_t size) const {
    if (!loaded_) {
        return kInvalidState;
    }
    size_t keyLength = 0;
    if (!validKey(key, keyLength) || !out || size == 0) {
        return kInvalidParameters;
    }

    bool found = false;
    Record match{};
    Record record;
    for (size_t offset = kHeaderSize; readRecord(page_, offset, record); offset += record.size) {
        if (keyEquals(page_, record, key, keyLength)) {
            match = record;
            found = true;
        }
    }
    if (!found || match.removed) {
        return kNoData;
    }
    if (match.valueLength + 1u > size) {
        return kInvalidParameters;
    }
    const size_t base = page_ * flash_.pageSize() + match.offset + kRecordHeaderSize + match.keyLength;
    if (const_cast<FlashRegion &>(flash_).read(base, out, match.valueLength) != kSuccess) {
        return kReadError;
    }
    out[match.valueLength] = '\0';
    return kSuccess;
}

Result FlashSettings::clear() {
    if (!loaded_) {
        return kInvalidState;
    }
    // Empty page with a higher sequence: the old page is ignored from now on
    const uint8_t target = static_cast<uint8_t>(1 - page_);
    const Result ret = format(target, sequence_ + 1);
    if (ret != kSuccess) {
        return ret;
    }
    page_ = target;
    ++sequence_;
    end_ = kHeaderSize;
    dirty_ = false;
    return kSuccess;
}

Result FlashSettings::forEach(Visitor visitor, void *context) const {
    if (!loaded_) {
        return kInvalidState;
    }
    if (!visitor) {
        return kInvalidParameters;
    }
    Record record;
    for (size_t offset = kHeaderSize; readRecord(page_, offset, record); offset += record.size) {
        if (record.removed || !isLatest(page_, record)) {
            continue;
        }
        char key[kMaxKeyLength + 1];
        char value[kMaxValueLength + 1];
        const size_t base = page_ * flash_.pageSize() + record.offset + kRecordHeaderSize;
        const_cast<FlashRegion &>(flash_).read(base, key, record.keyLength);
        key[record.keyLength] = '\0';
        const_cast<FlashRegion &>(flash_).read(base + record.keyLength, value, record.valueLength);
        value[record.valueLength] = '\0';
        visitor(key, value, context);
    }
    return kSuccess;
}

// --- RamFlash ---

RamFlash::RamFlash(size_t pageSize) : pageSize_(pageSize > kMaxPageSize ? kMaxPageSize : pageSize) {
    memset(data_, kFree, sizeof(data_));
}

Result RamFlash::read(size_t address, void *data, size_t size) {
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

}  // namespace storage
}  // namespace rf32
