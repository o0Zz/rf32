#pragma once

#include <stddef.h>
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

// Pulse width coding, MSB first: the carrier pulse length gives the bit, the gaps between pulses
// are fixed (La Crosse, Fine Offset). No gap after the last pulse: the caller ends the row.
inline void sendPulseWidth(PulseSink &sink, uint64_t value, uint8_t bits, uint32_t oneUs, uint32_t zeroUs,
                           uint32_t gapUs) {
    for (int i = bits - 1; i >= 0; --i) {
        sink.pulse(true, ((value >> i) & 1u) ? oneUs : zeroUs);
        if (i > 0) {
            sink.pulse(false, gapUs);
        }
    }
}

// CRC-8, MSB first (not reflected), no final XOR.
inline uint8_t crc8(const uint8_t *data, size_t size, uint8_t polynomial, uint8_t init) {
    uint8_t crc = init;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = static_cast<uint8_t>(crc & 0x80 ? (crc << 1) ^ polynomial : crc << 1);
        }
    }
    return crc;
}

// Temperature in tenths of a degree, rounded half away from zero.
inline int16_t roundTenths(float value) {
    return static_cast<int16_t>(value >= 0 ? value * 10.0f + 0.5f : value * 10.0f - 0.5f);
}

}  // namespace protocols
}  // namespace rf32
