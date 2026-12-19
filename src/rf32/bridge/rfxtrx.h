#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"
#include "rf32/core/result.h"
#include "rf32/hub.h"

namespace rf32 {
namespace bridge {

// RFXtrx serial protocol: makes rf32 look like an RFXCOM RFXtrx433 transceiver, so the RFXCOM
// integration of Home Assistant (pyRFXtrx), Domoticz and other hosts drive it as they are.
// Transport: a serial port at 38400 8N1, or a TCP socket (Home Assistant: "network" RFXCOM, host + port).
//
// Every packet: length (bytes after it), type, subtype, sequence number, data.
//   host -> rf32  0x00 interface commands (reset, status, set mode, save, start receiver)
//                 0x10.. device commands, answered with 0x02 ACK / NAK after the transmission
//   rf32 -> host  0x01 interface answers, then every received message with an RFXtrx equivalent
//
// Message mapping (written from the public behaviour of the hosts, no RFXCOM code):
//   Arc           0x10 Lighting1 ARC   house A..P, unit 1..16, on / off
//   ChaconDio     0x11 Lighting2 AC    26-bit id, unit 1..16 = rf32 unit + 1, on / off, group on / off
//   Pt2262        0x13 Lighting4       24-bit code, pulse length
//   SomfyRts      0x1A RFY             id = address >> 4 (20 bits), unit = address & 0xF;
//                                      stop (My), up, down, program
//   Sensors       0x50 temperature, 0x52 temperature + humidity, 0x4F temperature + rain,
//                 0x55 rain, 0x56 wind. Id = (address & 0xFF) << 8 | unit. The subtype tells the
//                 rf32 protocols apart: its RFXCOM model name is only a label.
// Sauter and Seamaid have no RFXtrx equivalent: their messages are not reported.
//
// Receiving modes (set mode): ARC, AC, Lighting4 and Oregon can be switched off by the host, the
// other protocols are always reported. The modes stay in RAM ("save" is answered, not stored).
class Rfxtrx : public Listener {
public:
    using Write = void (*)(const uint8_t *data, size_t size, void *context);

    static constexpr size_t kMaxPacket = 64;          // Longest packet accepted from the host, length byte included
    static constexpr uint32_t kPacketTimeoutMs = 500;  // A packet not complete after this is dropped
    static constexpr uint8_t kTransceiverType = 0x53;  // 433.92 MHz transceiver
    static constexpr uint8_t kFirmwareType = 0x10;     // "Pro XL"
    static constexpr uint8_t kFirmwareVersion = 1;

    // Packet types
    static constexpr uint8_t kInterfaceControl = 0x00;
    static constexpr uint8_t kInterfaceMessage = 0x01;
    static constexpr uint8_t kTransmitterMessage = 0x02;
    static constexpr uint8_t kLighting1 = 0x10;
    static constexpr uint8_t kLighting2 = 0x11;
    static constexpr uint8_t kLighting4 = 0x13;
    static constexpr uint8_t kRfy = 0x1A;
    static constexpr uint8_t kTempRain = 0x4F;
    static constexpr uint8_t kTemperature = 0x50;
    static constexpr uint8_t kTempHumidity = 0x52;
    static constexpr uint8_t kRain = 0x55;
    static constexpr uint8_t kWind = 0x56;

    // Interface commands (byte 4 of an interface control packet)
    static constexpr uint8_t kReset = 0x00;
    static constexpr uint8_t kGetStatus = 0x02;
    static constexpr uint8_t kSetMode = 0x03;
    static constexpr uint8_t kSave = 0x06;
    static constexpr uint8_t kStartReceiver = 0x07;

    // Transmitter answers
    static constexpr uint8_t kAck = 0x00;
    static constexpr uint8_t kNak = 0x02;

    // write() gets every packet for the host, one call per packet. Register the bridge with
    // hub.addListener(bridge) so the received messages reach the host.
    Rfxtrx(Hub &hub, Write write, void *context = nullptr);

    // Bytes from the host, in any chunks. Call from the thread of hub.poll(): a device command is
    // transmitted at once (hub.send() blocks) and answered after.
    void receive(const uint8_t *data, size_t size);

    // Received messages are sent to the host once it has sent "start receiver".
    void onMessage(const Message &message) override;
    bool started() const { return started_; }

    // Packet codec, public for tests.
    // Packet for a received message. Returns its size (length byte included), 0 when the message
    // has no RFXtrx equivalent or does not fit.
    static size_t encode(const Message &message, uint8_t sequence, uint8_t *packet, size_t size);
    // Message for a device command. kNotSupported for a type, subtype or command without rf32
    // equivalent, kInvalidData for a malformed packet.
    static Result decode(const uint8_t *packet, size_t size, Message &message);

private:
    static constexpr uint8_t kModeBytes = 4;  // Bytes 7..10 of the status: one bit per receiving mode

    void handle(const uint8_t *packet, size_t size);
    void interfaceCommand(const uint8_t *packet);
    void sendStatus(uint8_t sequence, uint8_t command);
    void send(const uint8_t *packet, size_t size);
    bool enabled(ProtocolId id) const;
    void supportedModes(uint8_t (&modes)[kModeBytes]) const;

    Hub &hub_;
    Write write_;
    void *context_;
    uint8_t buffer_[kMaxPacket]{};
    size_t length_{0};
    uint32_t lastByteMs_{0};
    uint8_t modes_[kModeBytes]{};
    bool modesSet_{false};  // false: every supported mode is on
    bool started_{false};
    uint8_t sequence_{0};
};

}  // namespace bridge
}  // namespace rf32
