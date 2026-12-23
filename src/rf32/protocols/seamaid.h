#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Seamaid pool light command codes.
enum class SeamaidCode : uint8_t {
    On = 0x80,
    Off = 0x8F,
    White = 0x20,
    Blue = 0x21,
    Cyan = 0x22,
    Green = 0x23,
    Yellow = 0x24,
    Orange = 0x25,
    Purple = 0x26,
    SmoothSlow = 0x27,  // Colour cycle, slow fade
    Smooth = 0x28,      // Colour cycle, fade
    Blink = 0x29,       // Colour cycle, jumps
};

// Seamaid pool light remote, 433.92 MHz OOK: 16-bit address + 8-bit command.
//
// Message mapping:
//   address  remote address (16 bits, 0x800E on the tested light)
//   command  On / Off, or Raw with rawCommand = SeamaidCode (colours, effects)
class Seamaid : public PulseProtocol {
public:
    static constexpr uint16_t kDefaultAddress = 0x800E;
    static constexpr uint8_t kDefaultRepeat = 4;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    static Message message(SeamaidCode code, uint16_t address = kDefaultAddress);

    ProtocolId id() const override { return ProtocolId::Seamaid; }
    Capabilities capabilities() const override {
        return {0, 0xFFFF, 0, 0, commandBit(Command::On) | commandBit(Command::Off) | commandBit(Command::Raw), 0};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

    static uint8_t codeFor(const Message &message);

private:
    enum class State : uint8_t { WaitHeader, HeaderLow, BitHigh, BitLow };

    State state_{State::WaitHeader};
    uint8_t count_{0};
    uint32_t bits_{0};
    uint32_t highUs_{0};
};

}  // namespace protocols
}  // namespace rf32
