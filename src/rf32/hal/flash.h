#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"

namespace rf32 {
namespace hal {

// Flash area made of two erase pages. NOR flash rules: erase sets every byte to 0xFF,
// writes can only clear bits.
class FlashRegion {
public:
    virtual ~FlashRegion() = default;
    virtual size_t pageSize() const = 0;  // Bytes per page; the region holds 2 pages
    virtual Result read(size_t address, void *data, size_t size) const = 0;
    virtual Result write(size_t address, const void *data, size_t size) = 0;
    virtual Result erasePage(uint8_t page) = 0;
};

// RAM flash, for tests and boards without spare flash. Can simulate a power cut.
class RamFlash : public FlashRegion {
public:
    static constexpr size_t kMaxPageSize = 4096;

    explicit RamFlash(size_t pageSize = 1024);

    size_t pageSize() const override { return pageSize_; }
    Result read(size_t address, void *data, size_t size) const override;
    Result write(size_t address, const void *data, size_t size) override;
    Result erasePage(uint8_t page) override;

    // The next `bytes` written bytes succeed, then writes and erases fail (power cut).
    void cutPowerAfter(size_t bytes) { budget_ = bytes; limited_ = true; }
    void restorePower() { limited_ = false; }

private:
    size_t pageSize_;
    uint8_t data_[2 * kMaxPageSize];
    size_t budget_{0};
    bool limited_{false};
};

// FlashRegion on a byte-writable memory (EEPROM): emulates the NOR rules on top of it, so that
// FlashSettings keeps its power-cut safety. Erase writes 0xFF, write stores (old & new). Only the
// bytes that change are written (EEPROM wear). A target implements readByte() / writeByte(), and
// commit() when its EEPROM is buffered in RAM.
class ByteMemoryFlash : public FlashRegion {
public:
    explicit ByteMemoryFlash(size_t pageSize) : pageSize_(pageSize) {}

    size_t pageSize() const override { return pageSize_; }
    Result read(size_t address, void *data, size_t size) const override;
    Result write(size_t address, const void *data, size_t size) override;
    Result erasePage(uint8_t page) override;

protected:
    // address: 0 .. 2 * pageSize - 1
    virtual uint8_t readByte(size_t address) const = 0;
    virtual void writeByte(size_t address, uint8_t value) = 0;
    // Called once at the end of every write() / erasePage().
    virtual Result commit() { return kSuccess; }

private:
    size_t pageSize_;
};

}  // namespace hal
}  // namespace rf32
