#include "rf32/protocols/pulse_distance_sensor.h"

namespace rf32 {
namespace protocols {

void PulseDistanceSensor::reset() {
    synced_ = false;
    expectHigh_ = true;
    count_ = 0;
    row_ = 0;
    havePrevious_ = false;
}

bool PulseDistanceSensor::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;

    if (!pulse.level && within(us, timing_.syncMinUs, timing_.syncMaxUs)) {
        // Row separator: the next pulse starts a row
        if (synced_ && count_ != timing_.bits) {
            havePrevious_ = false;  // Broken row: do not compare across it
        }
        synced_ = true;
        expectHigh_ = true;
        count_ = 0;
        row_ = 0;
        return false;
    }
    if (!synced_) {
        return false;
    }

    if (expectHigh_) {
        if (!pulse.level || !within(us, timing_.pulseMinUs, timing_.pulseMaxUs)) {
            reset();
            return false;
        }
        expectHigh_ = false;
        return false;
    }

    if (pulse.level) {
        reset();
        return false;
    }
    bool bit;
    if (within(us, timing_.zeroMinUs, timing_.zeroMaxUs)) {
        bit = false;
    } else if (within(us, timing_.oneMinUs, timing_.oneMaxUs)) {
        bit = true;
    } else {
        reset();
        return false;
    }
    row_ = (row_ << 1) | (bit ? 1u : 0u);
    ++count_;
    expectHigh_ = true;

    if (count_ < timing_.bits) {
        return false;
    }

    // Complete row: wait for the sync before the next one
    synced_ = false;
    const uint64_t row = row_;
    const bool confirmed = havePrevious_ && previous_ == row;
    previous_ = row;
    havePrevious_ = true;
    if (!confirmed) {
        return false;
    }
    havePrevious_ = false;  // Report once per pair of identical rows
    return parse(row, message);
}

}  // namespace protocols
}  // namespace rf32
