#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// LightwaveRF switches, dimmers and remotes (JSJSLW / Siemens), 433.92 MHz OOK.
// A 1 is a 280 us pulse and a 280 us gap, a 0 an extra 990 us gap. A message is a start 1, then 10
// nibbles, each a 1 then a byte of the table in lightwave_rf.cpp (never two 0 in a row), then an end 1.
// Repeated 6 (remotes) to 25 (WiFi link) times, 10 ms apart. Nibbles:
//   0-1  parameter (level, all off, mood)     2  device 0..15     3  command (0 off, 1 on, 2 mood)
//   4-8  transmitter id                       9  sub id (the room of the WiFi link)
//
// Message: address = transmitter id << 4 | sub id (24 bits), unit = device + 1 (1..16).
//   On / Off                       switch on (last level) / off
//   Off, group, unit 0             all off
//   Raw, rawCommand kLevel + 0..31 set the level (0..31)
//   Raw, kDimDown / kDimUp         decrease / increase the brightness
//   Raw, kMood + 1..             start a mood (device 16)
// No checksum: a message is reported once received twice in a row.
class LightwaveRf : public PulseProtocol {
public:
    static constexpr uint8_t kLevel = 0x80;  // + level 0..31
    static constexpr uint8_t kDimDown = 0xA0;
    static constexpr uint8_t kDimUp = 0xA1;
    static constexpr uint8_t kMood = 0xC0;  // + mood 1..62

    static Message message(uint32_t address, uint8_t unit, bool on);
    static Message level(uint32_t address, uint8_t unit, uint8_t level);  // 0..31

    ProtocolId id() const override { return ProtocolId::LightwaveRf; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFFF, 1, 16, commandBit(Command::On) | commandBit(Command::Off) | commandBit(Command::Raw)};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    uint8_t defaultRepeat() const override { return 10; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

private:
    static constexpr uint8_t kBits = 92;

    void addBit(bool bit);
    bool finish(Message &message);

    bool active_{false};
    bool broken_{false};
    uint8_t count_{0};
    uint8_t bits_[12]{};
    uint8_t nibbles_[10]{};
    uint8_t previous_[10]{};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
