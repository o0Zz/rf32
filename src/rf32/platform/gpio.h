#pragma once

#include "rf32/core/result.h"

// Single digital pins, for chips driven by bit-banged lines (the TH71221 3-wire bus).

namespace rf32 {

class OutputPin {
public:
    virtual ~OutputPin() = default;
    virtual Result init(bool level) = 0;  // Output, starting at `level`
    virtual void uninit() = 0;            // Back to a floating input
    virtual void write(bool level) = 0;
};

class InputPin {
public:
    virtual ~InputPin() = default;
    virtual Result init() = 0;
    virtual void uninit() = 0;  // Floating input, no pull
    virtual bool read() const = 0;
};

}  // namespace rf32
