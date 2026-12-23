#pragma once

#include "rf32/protocols/protocol.h"

// 433.92 MHz sensors using pulse width coding: the carrier pulse length gives the bit (short = 1,
// long = 0), the gaps between pulses are fixed, a longer gap ends the row (La Crosse, Fine Offset).

namespace rf32 {
namespace protocols {

// Common receiver: collects the bits of a row, then gives its last `bits` bits to parse().
// The protocols have a checksum: one row is enough.
class PulseWidthSensor : public PulseProtocol {
public:
    struct Timing {
        uint8_t bits;  // Bits per row (max 64)
        uint32_t oneMinUs, oneMaxUs;
        uint32_t zeroMinUs, zeroMaxUs;
        uint32_t gapMinUs, gapMaxUs;  // Between two pulses of a row
        uint32_t endMinUs;            // Gap that ends a row
    };

    void reset() override;
    bool decode(const Pulse &pulse, Message &message) override;

protected:
    explicit PulseWidthSensor(const Timing &timing) : timing_(timing) {}

    // Converts a row into a message. False when its checks fail.
    virtual bool parse(uint64_t row, Message &message) const = 0;

private:
    const Timing &timing_;
    uint8_t count_{0};
    uint64_t row_{0};
};

}  // namespace protocols
}  // namespace rf32
