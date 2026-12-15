#pragma once

#include "rf32/protocols/protocol.h"

// 433.92 MHz weather sensors using pulse-distance coding (fixed high pulse, the low gap carries the bit).
// They have no checksum (or an unknown one): a reading is only reported when two consecutive rows of
// the same burst are identical, which filters out noise.

namespace rf32 {
namespace protocols {

// Common receiver for "sync gap, then N x (pulse, gap)" sensors.
class PulseDistanceSensor : public PulseProtocol {
public:
    struct Timing {
        uint8_t bits;          // Bits per row (max 64)
        uint32_t pulseMinUs, pulseMaxUs;
        uint32_t zeroMinUs, zeroMaxUs;
        uint32_t oneMinUs, oneMaxUs;
        uint32_t syncMinUs, syncMaxUs;
    };

    void reset() override;
    bool decode(const Pulse &pulse, Message &message) override;

protected:
    explicit PulseDistanceSensor(const Timing &timing) : timing_(timing) {}

    // Converts a confirmed row into a message. False when the content is not plausible.
    virtual bool parse(uint64_t row, Message &message) const = 0;

private:
    const Timing &timing_;
    bool synced_{false};
    bool expectHigh_{true};
    uint8_t count_{0};
    uint64_t row_{0};
    uint64_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
