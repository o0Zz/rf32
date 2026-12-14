#pragma once

#include "heater_lib/heater_interface.h"
#include "heater_lib/radio/cc1101.h"

namespace heater_lib {
namespace protocols {

// Sauter electric heater (868 MHz, 2-FSK) driven through its RF remote protocol.
// The library sends the same frames as the original remote, so the heater needs no pairing
// as long as the remote id matches. See README.md for the reverse-engineered frame layout.
class Sauter : public HeaterInterface {
public:
    static constexpr size_t kFrameSize = 25;  // On-air payload (after the CC1101 length byte)
    static constexpr float kMinTemperature = 12.0f;
    static constexpr float kMaxTemperature = 30.0f;

    struct RemoteId {
        uint8_t bytes[3];
    };

    static constexpr RemoteId kDefaultRemoteId{{0x5A, 0xB5, 0x07}};

    struct Frame {
        RemoteId remoteId{};
        HeaterMode mode{HeaterMode::Off};
        float temperature{0.0f};
        uint16_t roomTemperatureRaw{0};  // Unconfirmed: looks like room temperature x4
    };

    // Called by poll() for each valid frame sent by the original remote (filtered by remote id
    // unless promiscuous). Runs in the caller's context of poll().
    using RemoteFrameCallback = void (*)(const Frame &frame, void *context);

    explicit Sauter(radio::Cc1101 &radio, RemoteId remoteId = kDefaultRemoteId);

    Result init() override;
    Result setState(const HeaterSettings &settings) override;
    Result getState(HeaterSettings &settings) override;
    Result getRoomTemperature(float &temperature) override;

    // Reads and decodes one frame from any remote, without changing the state.
    // Returns kNoData when nothing was received.
    Result receive(Frame &frame);

    // receive() + update the state when the frame comes from our remote id, then call the callback.
    // The CC1101 holds only one packet: call it at least every 50 ms to not miss frames.
    Result poll() override;

    void setRemoteFrameCallback(RemoteFrameCallback callback, void *context = nullptr) {
        callback_ = callback;
        callbackContext_ = context;
    }

    // Temperature measured by the remote, sent in every frame (unconfirmed, see README.md).
    void setRoomTemperature(float temperature);

    // How many times each frame is sent. Frames carry an absolute state, so repeats are safe.
    void setRepeatCount(uint8_t count) { repeatCount_ = count ? count : 1; }

    // Accept frames from any remote id in poll() (useful to discover the id of your remote).
    void setPromiscuous(bool enabled) { promiscuous_ = enabled; }

    // Last frame decoded by poll(), including frames from other remotes in promiscuous mode.
    const Frame &lastReceivedFrame() const { return lastReceived_; }

    static const radio::Cc1101Config &radioConfig();
    static uint8_t checksum(const uint8_t *data, size_t size);
    static void encodeFrame(const Frame &frame, uint8_t out[kFrameSize]);
    static Result decodeFrame(const uint8_t *data, size_t size, Frame &frame);

private:
    radio::Cc1101 &radio_;
    RemoteId remoteId_;
    HeaterSettings state_{};
    uint16_t roomTemperatureRaw_;
    bool roomTemperatureKnown_{false};
    uint8_t repeatCount_{3};
    bool promiscuous_{false};
    Frame lastReceived_{};
    RemoteFrameCallback callback_{nullptr};
    void *callbackContext_{nullptr};
};

}  // namespace protocols
}  // namespace heater_lib
