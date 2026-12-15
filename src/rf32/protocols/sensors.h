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

// Digoo R8H temperature / humidity sensor (Nexus format), 36 bits per row:
//   id (8) | battery ok (1) | unknown (1) | channel (2) | temperature x10, signed (12) | 0xF (4) | humidity (8)
//
// Message: address = id (changes when the battery is replaced), unit = channel 1..3,
// temperature, humidity, batteryLow.
class DigooR8h : public PulseDistanceSensor {
public:
    static constexpr uint8_t kDefaultRepeat = 6;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    DigooR8h();
    ProtocolId id() const override { return ProtocolId::DigooR8h; }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;  // Sensor emulation, for tests

protected:
    bool parse(uint64_t row, Message &message) const override;
};

// RS8706W weather station sensor (temperature, rain), 37 bits per row:
//   id (8) | temperature x10, signed (16) | rain (8) | check (5, ignored)
//
// Message: address = id, temperature, rainMm.
class Rs8706w : public PulseDistanceSensor {
public:
    static constexpr uint8_t kDefaultRepeat = 6;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    Rs8706w();
    ProtocolId id() const override { return ProtocolId::Rs8706w; }
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;  // Sensor emulation, for tests

protected:
    bool parse(uint64_t row, Message &message) const override;
};

}  // namespace protocols
}  // namespace rf32
