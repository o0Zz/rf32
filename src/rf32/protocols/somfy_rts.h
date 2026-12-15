#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Somfy RTS buttons (4-bit code in the frame). Values as in ESPSomfy-RTS.
// A real remote shows its code in Message::rawCommand: check what your gate remote sends.
enum class SomfyButton : uint8_t {
    My = 0x1,  // Stop, or go to the favourite position
    Up = 0x2,
    MyUp = 0x3,
    Down = 0x4,
    MyDown = 0x5,
    UpDown = 0x6,
    MyUpDown = 0x7,
    Prog = 0x8,
    SunFlag = 0x9,
    Flag = 0xA,
    StepDown = 0xB,
    Toggle = 0xC,  // Gates and garage doors: one command that opens, stops or closes in turn
};

// Somfy RTS, 433.42 MHz OOK, Manchester, 56-bit obfuscated frame with a 16-bit rolling code
// (blinds, gates, garage doors). Frame layout: https://pushstack.wordpress.com/somfy-rts-protocol/
//
// Message mapping:
//   address      remote address (24 bits)   rollingCode  must increase by one on every send
//   command      Up / Down / Stop (My) / Prog / Toggle, or Raw with rawCommand = SomfyButton
// Sending needs a persistent rolling code: use devices::SomfyRemote rather than this class directly.
class SomfyRts : public PulseProtocol {
public:
    static constexpr uint8_t kFrameSize = 7;
    static constexpr uint8_t kDefaultRepeat = 4;  // First frame + 3 repeats
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    ProtocolId id() const override { return ProtocolId::SomfyRts; }
    uint32_t frequencyHz() const override { return kFrequency433_42; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    void encode(const Message &message, PulseSink &sink) const override;

    // Raw frame codec (frame = obfuscated bytes as sent on air)
    static void buildFrame(uint8_t button, uint16_t rollingCode, uint32_t address, uint8_t frame[kFrameSize]);
    static bool parseFrame(const uint8_t frame[kFrameSize], uint8_t &button, uint16_t &rollingCode,
                           uint32_t &address);
    static uint8_t buttonFor(const Message &message);  // 0 when the command has no Somfy button

private:
    enum class State : uint8_t { WaitSync, SyncHigh, Data };

    void addHalf(bool level);
    bool finish(Message &message);

    State state_{State::WaitSync};
    uint8_t syncCount_{0};
    bool skipLow_{false};      // The low half after the software sync is not data
    bool haveHalf_{false};
    bool firstHalf_{false};
    uint8_t bitCount_{0};
    bool error_{false};
    uint8_t frame_[kFrameSize]{};
};

}  // namespace protocols
}  // namespace rf32
