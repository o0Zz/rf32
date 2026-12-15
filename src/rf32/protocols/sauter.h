#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Sauter electric heaters, 868.25 MHz 2-FSK packets, reverse engineered from the original remote.
// See README.md for the frame layout.
//
// Message mapping:
//   address     remote id, 24 bits (0x5AB507)
//   command     SetHeater, heaterMode + setpoint (not set when off)
//   temperature room temperature sent by the remote (unconfirmed, see README.md)
class Sauter : public PacketProtocol {
public:
    static constexpr size_t kFrameSize = 25;  // On-air payload (after the CC1101 length byte)
    static constexpr float kMinTemperature = 12.0f;
    static constexpr float kMaxTemperature = 30.0f;
    static constexpr uint32_t kDefaultRemoteId = 0x5AB507;
    static constexpr uint16_t kDefaultRoomTemperatureRaw = 0x0056;  // 21.5 C, value seen in most captures

    struct Frame {
        uint32_t remoteId{kDefaultRemoteId};
        HeaterMode mode{HeaterMode::Off};
        float temperature{0.0f};             // Target, 0 when off
        uint16_t roomTemperatureRaw{kDefaultRoomTemperatureRaw};  // Room temperature x4 (unconfirmed)
    };

    ProtocolId id() const override { return ProtocolId::Sauter; }
    const radio::Cc1101Config *cc1101Config() const override;
    Result decode(const uint8_t *data, size_t size, Message &message) const override;
    Result encode(const Message &message, uint8_t *out, size_t capacity, size_t &size) const override;
    uint8_t repeatCount(const Message &message) const override { return message.repeat ? message.repeat : 3; }
    uint32_t repeatGapMs() const override { return 50; }

    // Raw frame codec
    // Target temperature as the heater stores it: clamped to 12..30 C, 0.5 C steps.
    static float quantize(float temperature);
    static uint8_t checksum(const uint8_t *data, size_t size);
    static void encodeFrame(const Frame &frame, uint8_t out[kFrameSize]);
    static Result decodeFrame(const uint8_t *data, size_t size, Frame &frame);
};

}  // namespace protocols
}  // namespace rf32
