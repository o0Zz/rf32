#include "rf32/protocols/pulse_width_sensor.h"

namespace rf32 {
namespace protocols {

void PulseWidthSensor::reset() {
    count_ = 0;
    row_ = 0;
}

bool PulseWidthSensor::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        bool bit;
        if (within(us, timing_.oneMinUs, timing_.oneMaxUs)) {
            bit = true;
        } else if (within(us, timing_.zeroMinUs, timing_.zeroMaxUs)) {
            bit = false;
        } else {
            reset();
            return false;
        }
        row_ = (row_ << 1) | (bit ? 1u : 0u);
        if (count_ < 255) {
            ++count_;
        }
        return false;
    }
    if (within(us, timing_.gapMinUs, timing_.gapMaxUs)) {
        return false;
    }
    // Any other gap ends the row. Bits before the row (noise) are dropped: only the last ones count.
    const bool complete = us >= timing_.endMinUs && count_ >= timing_.bits;
    const uint64_t mask = timing_.bits >= 64 ? ~0ull : (1ull << timing_.bits) - 1;
    const uint64_t row = row_ & mask;
    reset();
    return complete && parse(row, message);
}

}  // namespace protocols
}  // namespace rf32
