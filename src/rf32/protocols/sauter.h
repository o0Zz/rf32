#pragma once

#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace protocols {

// Sauter electric heaters, 868.38 MHz 2-FSK packets, reverse engineered from the original remote.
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

    // The temperature is the target, ignored when off. Add the room temperature with
    // setTemperature(), otherwise the frame holds 21.5 C (unconfirmed field, see README.md).
    static Message message(uint32_t remoteId, HeaterMode mode, float temperature = 19.0f);

    ProtocolId id() const override { return ProtocolId::Sauter; }
    Capabilities capabilities() const override {
        return {0, 0xFFFFFF, 0, 0, commandBit(Command::SetHeater)};
    }
    // Measured on a real remote with the ESP32 sweep command: frames decode from 868.34 to 868.44 MHz.
    // The registers read from the original remote say 868.25 MHz: there, the remote is at the edge of
    // the 200 kHz receive filter and no sync word is detected.
    uint32_t frequencyHz() const override { return 868380000; }
    PacketFormat format() const override;
    Result decode(const uint8_t *data, size_t size, Message &message) const override;
    Result encode(const Message &message, uint8_t *out, size_t capacity, size_t &size) const override;
    uint8_t defaultRepeat() const override { return 3; }

    // Raw frame codec
    // Target temperature as the heater stores it: clamped to 12..30 C, 0.5 C steps.
    static float quantize(float temperature);
    static uint8_t checksum(const uint8_t *data, size_t size);
    static void encodeFrame(const Frame &frame, uint8_t out[kFrameSize]);
    static Result decodeFrame(const uint8_t *data, size_t size, Frame &frame);
};

}  // namespace protocols
}  // namespace rf32
