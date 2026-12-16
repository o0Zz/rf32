#pragma once

#include <vector>

#include "rf32/platform/flash.h"

namespace test {

// NOR flash in RAM. Can simulate a power cut.
class RamFlash : public rf32::FlashRegion {
public:
    explicit RamFlash(size_t pageSize = 1024) : pageSize_(pageSize), data_(2 * pageSize, 0xFF) {}

    size_t pageSize() const override { return pageSize_; }

    rf32::Result read(size_t address, void *data, size_t size) const override {
        if (address + size > data_.size()) {
            return rf32::kInvalidParameters;
        }
        for (size_t i = 0; i < size; ++i) {
            static_cast<uint8_t *>(data)[i] = data_[address + i];
        }
        return rf32::kSuccess;
    }

    rf32::Result write(size_t address, const void *data, size_t size) override {
        if (address + size > data_.size()) {
            return rf32::kInvalidParameters;
        }
        for (size_t i = 0; i < size; ++i) {
            if (limited_) {
                if (budget_ == 0) {
                    return rf32::kWriteError;
                }
                --budget_;
            }
            data_[address + i] &= static_cast<const uint8_t *>(data)[i];  // Bits only go from 1 to 0
        }
        return rf32::kSuccess;
    }

    rf32::Result erasePage(uint8_t page) override {
        if (page > 1) {
            return rf32::kInvalidParameters;
        }
        if (limited_ && budget_ == 0) {
            return rf32::kWriteError;
        }
        for (size_t i = 0; i < pageSize_; ++i) {
            data_[page * pageSize_ + i] = 0xFF;
        }
        return rf32::kSuccess;
    }

    // The next `bytes` written bytes succeed, then writes and erases fail (power cut).
    void cutPowerAfter(size_t bytes) { budget_ = bytes; limited_ = true; }
    void restorePower() { limited_ = false; }

private:
    size_t pageSize_;
    std::vector<uint8_t> data_;
    size_t budget_{0};
    bool limited_{false};
};

}  // namespace test
