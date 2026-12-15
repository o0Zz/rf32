#pragma once

#include <stdint.h>

// On-air pulses for OOK / ASK protocols: a level (carrier on or off) and how long it lasts.

namespace rf32 {

struct Pulse {
    bool level{false};  // true = carrier on
    uint32_t durationUs{0};
};

// Receives the pulses produced by a protocol encoder: a radio sends them, a test records them.
class PulseSink {
public:
    virtual ~PulseSink() = default;
    virtual void pulse(bool level, uint32_t durationUs) = 0;
};

inline bool within(uint32_t value, uint32_t min, uint32_t max) {
    return value >= min && value <= max;
}

}  // namespace rf32
