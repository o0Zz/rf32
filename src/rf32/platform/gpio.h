#pragma once

#include "rf32/core/result.h"

// Single digital pins, for chips driven by bit-banged lines (the TH71221 3-wire bus).

namespace rf32 {

class OutputPin {
public:
    virtual ~OutputPin() = default;
    virtual Result begin(bool level) = 0;  // Output, starting at `level`
    virtual void write(bool level) = 0;
};

class InputPin {
public:
    virtual ~InputPin() = default;
    virtual Result begin() = 0;
    virtual bool read() const = 0;
};

}  // namespace rf32
