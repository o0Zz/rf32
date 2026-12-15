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

// value within nominal +/- percent
inline bool near(uint32_t value, uint32_t nominal, uint32_t percent) {
    const uint32_t delta = nominal * percent / 100;
    return within(value, nominal - delta, nominal + delta);
}

// Single producer (interrupt) / single consumer (poll) FIFO of pulses. N must be a power of two.
template <uint16_t N>
class PulseRing {
public:
    static_assert((N & (N - 1)) == 0, "N must be a power of two");

    // Interrupt side. Returns false (pulse dropped) when full.
    bool push(bool level, uint32_t durationUs) {
        const uint16_t head = head_;
        const uint16_t next = static_cast<uint16_t>((head + 1) & (N - 1));
        if (next == tail_) {
            dropped_ = dropped_ + 1;
            return false;
        }
        data_[head] = (durationUs & 0x7FFFFFFFu) | (level ? 0x80000000u : 0u);
        head_ = next;
        return true;
    }

    bool pop(Pulse &pulse) {
        const uint16_t tail = tail_;
        if (tail == head_) {
            return false;
        }
        const uint32_t raw = data_[tail];
        tail_ = static_cast<uint16_t>((tail + 1) & (N - 1));
        pulse.level = (raw & 0x80000000u) != 0;
        pulse.durationUs = raw & 0x7FFFFFFFu;
        return true;
    }

    void clear() { tail_ = head_; }
    uint32_t dropped() const { return dropped_; }

private:
    uint32_t data_[N]{};
    volatile uint16_t head_{0};
    volatile uint16_t tail_{0};
    volatile uint32_t dropped_{0};
};

}  // namespace rf32
