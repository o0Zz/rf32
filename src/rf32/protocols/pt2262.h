#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// 24-bit fixed code remotes and sensors, 433.92 MHz OOK: PT2262, EV1527 and compatible chips (cheap
// remotes, door contacts, motion detectors). RFXCOM calls it Lighting4.
//
// The code has no agreed meaning, so it is reported as it is:
//   address     first 20 bits (EV1527: the chip id)
//   rawCommand  last 4 bits (EV1527: the button), command is always Raw
//   pulseUs     short pulse length T. Set by the resistor of the remote: send it back with the code.
// There is no checksum: a code is only reported when two consecutive rows are identical.
class Pt2262 : public PulseProtocol {
public:
    static constexpr uint8_t kDefaultRepeat = 8;
    static constexpr uint16_t kDefaultPulseUs = 350;
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    static Message message(uint32_t code, uint16_t pulseUs = kDefaultPulseUs);  // 24-bit code
    static uint32_t codeFor(const Message &message);

    ProtocolId id() const override { return ProtocolId::Pt2262; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFF, 0, 0, commandBit(Command::Raw), 0};
    }
    uint32_t frequencyHz() const override { return kFrequency433_92; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

protected:
    // Converts a confirmed code into a message. False when it is not a code of this protocol.
    virtual bool parse(uint32_t code, uint16_t pulseUs, Message &message) const;
    static void sendCode(PulseSink &sink, uint32_t code, uint32_t pulseUs, uint8_t repeat);

    // The 24 bits as the 12 tri-state inputs of the chip, first sent first: '0' (bits 00),
    // 'F' (floating, 01), '1' (11). '?' for 10, which no PT2262 sends.
    static char symbolAt(uint32_t code, uint8_t index);
    static uint32_t withSymbol(uint32_t code, uint8_t index, char symbol);
    // Code of 12 symbols, e.g. "0FFF0FFF0FF1"
    static uint32_t codeOf(const char *symbols);
    // Position of the only '0' among `count` symbols from `first`, the others 'F'. -1 otherwise.
    static int selectedSymbol(uint32_t code, uint8_t first, uint8_t count);

private:
    void startRow(bool started);

    bool started_{false};  // A gap was seen: bits are being received
    uint8_t count_{0};
    uint32_t highUs_{0};         // Last carrier pulse
    uint32_t firstPeriodUs_{0};  // Duration of the first bit, the others must match it
    uint32_t totalUs_{0};        // Duration of all the bits
    uint32_t code_{0};
    uint32_t previous_{0};
    bool havePrevious_{false};
};

}  // namespace protocols
}  // namespace rf32
