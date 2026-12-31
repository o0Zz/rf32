#pragma once

#include "rf32/core/settings.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Sauter electric heaters, 868.38 MHz 2-FSK packets, reverse engineered from the original remote.
// See README.md for the frame layout.
//
// A remote and its heater are paired: the remote frame names the heater (16-bit address), the heater
// answers each frame with an acknowledgement that names the remote. rf32 sends as a duplicate of a
// real remote: learn() records the heater address of the next remote frame heard, saved under
// "sauter_<remote>" (e.g. "sauter_4AB507"), and encode() uses it.
//
// Message mapping:
//   address     remote id, 24 bits (0x4AB507)
//   unit        0: command of the remote, 1: acknowledgement of the heater (mode now applied)
//   command     SetHeater, heaterMode + setpoint (remote frames, not set when off)
//   temperature room temperature sent by the remote (unconfirmed, see doc/protocols.md)
class Sauter : public PacketProtocol {
public:
    static constexpr size_t kFrameSize = 25;     // Remote frame, on-air payload (after the CC1101 length byte)
    static constexpr size_t kAckFrameSize = 21;  // Heater acknowledgement
    static constexpr uint8_t kUnitRemote = 0;
    static constexpr uint8_t kUnitAck = 1;
    static constexpr float kMinTemperature = 12.0f;
    static constexpr float kMaxTemperature = 30.0f;
    static constexpr uint32_t kDefaultRemoteId = 0x5AB507;    // Remote of the first captures
    static constexpr uint16_t kDefaultHeater = 0x080B;        // Its heater
    static constexpr uint16_t kDefaultRoomTemperatureRaw = 0x0056;  // 21.5 C, value seen in most captures
    static constexpr uint32_t kDefaultLearnMs = 60000;

    struct Frame {
        uint32_t remoteId{kDefaultRemoteId};
        uint16_t heater{kDefaultHeater};
        HeaterMode mode{HeaterMode::Off};
        float temperature{0.0f};             // Target, 0 when off
        uint16_t roomTemperatureRaw{kDefaultRoomTemperatureRaw};  // Room temperature x4 (unconfirmed)
    };

    // Heater acknowledgement: the heater names itself and the first 16 bits of the remote id.
    struct AckFrame {
        uint16_t heater{0};
        uint16_t remotePrefix{0};  // remoteId >> 8
        HeaterMode mode{HeaterMode::Off};
    };

    explicit Sauter(Settings *settings = nullptr) : settings_(settings) {}
    void setSettings(Settings &settings) { settings_ = &settings; }

    // The temperature is the target, ignored when off. Add the room temperature with
    // setTemperature(), otherwise the frame holds 21.5 C (unconfirmed field, see doc/protocols.md).
    static Message message(uint32_t remoteId, HeaterMode mode, float temperature = 19.0f);

    // --- Duplicated remotes (in the settings) ---
    // The next remote frame heard within durationMs records its remote and heater. Press a button
    // on the remote meanwhile. Stops after the first remote.
    void learn(uint32_t durationMs = kDefaultLearnMs);
    void stopLearning() { learnDurationMs_ = 0; }
    bool learning() const;
    // Remote learned by the last learn(), 0 when none yet.
    uint32_t lastLearned() const { return lastLearned_; }
    // Adds or changes a remote by hand.
    Result addRemote(uint32_t remoteId, uint16_t heater);
    Result forget(uint32_t remoteId);
    // False when the remote is not learned.
    bool heaterOf(uint32_t remoteId, uint16_t &heater) const;
    using RemoteVisitor = void (*)(uint32_t remoteId, uint16_t heater, void *context);
    size_t forEachRemote(RemoteVisitor visitor, void *context) const;
    static void settingsKey(uint32_t remoteId, char (&key)[16]);

    ProtocolId id() const override { return ProtocolId::Sauter; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFFF, 0, 0, commandBit(Command::SetHeater)};
    }
    // Measured on a real remote with the ESP32 sweep command: frames decode from 868.34 to 868.44 MHz.
    // The registers read from the original remote say 868.25 MHz: there, the remote is at the edge of
    // the 200 kHz receive filter and no sync word is detected.
    uint32_t frequencyHz() const override { return 868380000; }
    PacketFormat format() const override;
    // Remote frames, and heater acknowledgements of learned remotes.
    Result decode(const uint8_t *data, size_t size, Message &message) const override;
    // Remote frames only. kInvalidState when the remote is not learned.
    Result encode(const Message &message, uint8_t *out, size_t capacity, size_t &size) const override;
    // Like the remote: one frame, then the next one only when the heater has not acknowledged the
    // new mode. The remote repeats every 0.7 to 1 s; at 250 ms the heater answer was missed.
    uint8_t defaultRepeat() const override { return 3; }
    void setpointRange(float &min, float &max, float &step) const override {
        min = kMinTemperature;
        max = kMaxTemperature;
        step = 0.5f;
    }
    uint32_t ackTimeoutMs() const override { return kAckTimeoutMs; }
    bool acknowledges(const Message &sent, const uint8_t *data, size_t size) const override;
    static constexpr uint32_t kAckTimeoutMs = 700;

    // Raw frame codec
    // Target temperature as the heater stores it: clamped to 12..30 C, 0.5 C steps.
    static float quantize(float temperature);
    static uint8_t checksum(const uint8_t *data, size_t size);
    static void encodeFrame(const Frame &frame, uint8_t out[kFrameSize]);
    static Result decodeFrame(const uint8_t *data, size_t size, Frame &frame);
    static Result decodeAckFrame(const uint8_t *data, size_t size, AckFrame &frame);
    static void encodeAckFrame(const AckFrame &frame, uint8_t out[kAckFrameSize]);  // Tests, heater simulation

private:
    void learnFrom(const Frame &frame) const;

    Settings *settings_;
    // Learning happens in decode(), which the hub calls through a const reference
    mutable uint32_t learnDurationMs_{0};  // 0: not learning
    mutable uint32_t learnStartMs_{0};
    mutable uint32_t lastLearned_{0};
};

}  // namespace protocols
}  // namespace rf32
