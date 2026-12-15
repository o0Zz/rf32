#pragma once

#include <stdint.h>

#if !defined(__GNUC__)
#include <atomic>
#endif

#include "rf32/core/pulse.h"

// Edge capture shared by the PulseIo implementations: the interrupt timestamps each edge of the
// RX data pin, this turns the edges into pulses and queues them for the application loop.

namespace rf32 {
namespace hal {

// Orders memory accesses around the ring indexes (compiler and CPU). Without it the compiler may
// move a data_ access across the volatile index update, and the interrupt could overwrite a slot
// still being read.
#if defined(__GNUC__)
#define RF32_MEMORY_BARRIER() __atomic_thread_fence(__ATOMIC_SEQ_CST)
#else
#define RF32_MEMORY_BARRIER() std::atomic_thread_fence(std::memory_order_seq_cst)
#endif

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
        RF32_MEMORY_BARRIER();  // Slot written before it is published
        head_ = next;
        return true;
    }

    bool pop(Pulse &pulse) {
        const uint16_t tail = tail_;
        if (tail == head_) {
            return false;
        }
        RF32_MEMORY_BARRIER();  // Slot read after head_
        const uint32_t raw = data_[tail];
        RF32_MEMORY_BARRIER();  // Slot read before it is released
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

// Edges -> pulses, with a glitch filter. N = queue size (power of two).
template <uint16_t N>
class EdgeCapture {
public:
    explicit EdgeCapture(uint32_t minPulseUs) : minPulseUs_(minPulseUs) {}

    // Application side, interrupt disabled: drops the queued pulses, the next pulse starts now.
    void start(uint32_t nowUs) {
        ring_.clear();
        lastEdgeUs_ = nowUs;
    }

    // Interrupt side. `pinHigh` is the pin level after the edge: the pulse that just ended had
    // the other level. Edges closer than minPulseUs are noise: the pulse continues.
    void edge(uint32_t nowUs, bool pinHigh) {
        const uint32_t duration = nowUs - lastEdgeUs_;
        if (duration < minPulseUs_) {
            return;
        }
        lastEdgeUs_ = nowUs;
        ring_.push(!pinHigh, duration);
    }

    bool pop(Pulse &pulse) { return ring_.pop(pulse); }
    uint32_t dropped() const { return ring_.dropped(); }

private:
    uint32_t minPulseUs_;
    volatile uint32_t lastEdgeUs_{0};
    PulseRing<N> ring_;
};

}  // namespace hal
}  // namespace rf32
