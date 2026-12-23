#pragma once

#include "rf32/protocols/protocol.h"
#include "rf32/core/settings.h"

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
//
// Rolling code: with settings, a message sent with rollingCode = 0 gets the next code of its
// address, saved under "rts_<address>" (e.g. "rts_1A2B3C") before the transmission. Any sender
// (application, MQTT, console) then keeps the motor in sync. A non-zero rollingCode is sent as is,
// and the counter moves past it.
class SomfyRts : public PulseProtocol {
public:
    explicit SomfyRts(Settings *settings = nullptr) : settings_(settings) {}
    void setSettings(Settings &settings) { settings_ = &settings; }

    // One press of a virtual remote (24-bit address of your choice): hub.send(SomfyRts::message(...)).
    // Pairing: hold PROG on a remote already paired with the motor until it jogs, then send Prog.
    static Message message(uint32_t address, SomfyButton button);

    // Next code sent for this address (1 for a new remote). Set it to take over an existing remote.
    uint16_t nextRollingCode(uint32_t address) const;
    Result setNextRollingCode(uint32_t address, uint16_t code);
    static void settingsKey(uint32_t address, char (&key)[12]);

    // Virtual remotes known to the settings (one rolling code each), in the settings order.
    // Returns how many were visited.
    using RemoteVisitor = void (*)(uint32_t address, uint16_t nextCode, void *context);
    size_t forEachRemote(RemoteVisitor visitor, void *context) const;
    // Forgets a remote: its next code goes back to 1. Pair it again with the motor before use.
    Result forget(uint32_t address);
    Result forgetAll();

    // Frames to send for a button held this long (e.g. 2000 ms PROG to pair, 7000 ms to clear
    // the motor memory). Put it in Message::repeat.
    static uint8_t repeatForHoldMs(uint32_t holdMs);

    static constexpr uint8_t kFrameSize = 7;
    static constexpr uint8_t kDefaultRepeat = 4;  // First frame + 3 repeats
    uint8_t defaultRepeat() const override { return kDefaultRepeat; }

    ProtocolId id() const override { return ProtocolId::SomfyRts; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFFF, 0, 0, commandBit(Command::Up) | commandBit(Command::Down) |
                commandBit(Command::Stop) | commandBit(Command::Prog) | commandBit(Command::Toggle), 0};
    }
    uint32_t frequencyHz() const override { return 433420000; }
    bool decode(const Pulse &pulse, Message &message) override;
    void reset() override;
    Result validate(const Message &message) const override;
    Result prepare(Message &message) override;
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

    Settings *settings_;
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
