#pragma once

#include <stdint.h>

#include "rf32/core/pulse.h"

// Encoding helpers shared by the OOK protocols.

namespace rf32 {
namespace protocols {

// Pulse distance coding, MSB first: each bit is a fixed carrier pulse, then a gap whose length
// gives the bit value (Chacon DIO, Nexus sensors, RS8706W).
inline void sendPulseDistance(PulseSink &sink, uint64_t value, uint8_t bits, uint32_t pulseUs, uint32_t zeroGapUs,
                              uint32_t oneGapUs) {
    for (int i = bits - 1; i >= 0; --i) {
        sink.pulse(true, pulseUs);
        sink.pulse(false, ((value >> i) & 1u) ? oneGapUs : zeroGapUs);
    }
}

// Temperature in tenths of a degree, rounded half away from zero.
inline int16_t roundTenths(float value) {
    return static_cast<int16_t>(value >= 0 ? value * 10.0f + 0.5f : value * 10.0f - 0.5f);
}

}  // namespace protocols
}  // namespace rf32
