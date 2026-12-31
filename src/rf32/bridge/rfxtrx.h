#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"
#include "rf32/core/result.h"
#include "rf32/hub.h"
#include "rf32/platform/serial_port.h"

namespace rf32 {

class Settings;
namespace protocols {
class SomfyRts;
}

namespace bridge {

// RFXtrx serial protocol: makes rf32 look like an RFXCOM RFXtrx433 transceiver, so the RFXCOM
// integration of Home Assistant (pyRFXtrx), Domoticz and other hosts drive it as they are.
// Transport: any SerialPort. A UART or USB port at 38400 8N1 (Home Assistant: "serial" RFXCOM), or a
// TCP connection (Home Assistant: "network" RFXCOM, host + port).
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
//   SomfyRts      0x1A RFY             id = address >> 4 (20 bits), unit = address & 0xF.
//                                      Buttons: stop (My), up, down, the combinations, program,
//                                      sun on / off, and the long presses (program > 2 s pairs,
//                                      > 7 s clears the motor). RFY configuration commands, with
//                                      setSomfy(): list remotes (one 0x01/0x03 packet each),
//                                      erase this remote, erase all remotes. A new id needs no
//                                      "program" first: its rolling code starts at 1.
//   Sensors       0x50 temperature, 0x52 temperature + humidity, 0x4F temperature + rain,
//                 0x55 rain, 0x56 wind, 0x54 temperature + humidity + pressure, 0x57 UV.
//                 Id = (address & 0xFF) << 8 | unit. The subtype tells the rf32 protocols apart:
//                 its RFXCOM model name is only a label.
//   Two probes    0x4E BBQ (Maverick ET-732 subtype), id = address & 0xFFFF, whole degrees.
//   OWL meters    0x5A energy (Oregon CM119 / CM160 subtype ELEC2, CM180 ELEC3), id = address & 0xFFFF.
//                 Only the frames with the total: the CM180 frames with the power alone are not
//                 reported (the host would read a total of 0).
//   EnergenieEner002  0x10 Lighting1 ENER010 for the house addresses kHouseBase + 0..15 (A..P, rf32's
//                 choice), socket 1..4, group on / off; other remote addresses as 0x13 Lighting4.
//   LightwaveRf   0x14 Lighting5 LightwaveRF, id = address (transmitter id + sub id), unit 1..16:
//                 on, off, group off, set level 0..31, moods 1..5.
//   Blyss         0x15 Lighting6 Blyss, id1 / id2 = address, group code A..P = global channel, unit
//                 0..5, on / off / group on / group off; command sequence = rolling code index,
//                 seqnbr2 = token (rf32's reading, not documented by RFXCOM).
//   X10Security   0x20 Security1 X10 door / motion / remote, id2 / id3 = 16-bit id, status (normal,
//                 alarm, delayed, motion, arm, disarm, panic, lights, tamper 0x80). Receive only.
// Sauter and Seamaid have no RFXtrx equivalent: their messages are not reported.
//
// Receiving modes (set mode): ARC, AC, Lighting4 and Oregon can be switched off by the host, the
// other protocols are always reported. With setSettings(), "save" stores them (key "rfx_modes")
// and they are loaded again at start. The frequency select commands (0x50..0x5F) and the
// frequency / power bytes of "set mode" are answered with the status: rf32 picks the frequency
// of each protocol itself.
//
// Long presses (RFY commands held 2 s or more) are acknowledged before the transmission: the
// hosts give up after 5 s without an answer.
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
    static constexpr uint8_t kLighting5 = 0x14;
    static constexpr uint8_t kLighting6 = 0x15;
    static constexpr uint8_t kChime = 0x16;
    static constexpr uint8_t kBlinds1 = 0x19;
    static constexpr uint8_t kRfy = 0x1A;
    static constexpr uint8_t kTempRain = 0x4F;
    static constexpr uint8_t kTemperature = 0x50;
    static constexpr uint8_t kHumidity = 0x51;
    static constexpr uint8_t kTempHumidity = 0x52;
    static constexpr uint8_t kRain = 0x55;
    static constexpr uint8_t kWind = 0x56;
    static constexpr uint8_t kSecurity1 = 0x20;
    static constexpr uint8_t kBbq = 0x4E;
    static constexpr uint8_t kTempHumidBaro = 0x54;
    static constexpr uint8_t kUv = 0x57;
    static constexpr uint8_t kEnergy = 0x5A;

    // Interface commands (byte 4 of an interface control packet)
    static constexpr uint8_t kReset = 0x00;
    static constexpr uint8_t kGetStatus = 0x02;
    static constexpr uint8_t kSetMode = 0x03;
    static constexpr uint8_t kSave = 0x06;
    static constexpr uint8_t kStartReceiver = 0x07;
    static constexpr uint8_t kSelectFrequencyFirst = 0x50;  // 0x50..0x5F: transceiver type to use
    static constexpr uint8_t kSelectFrequencyLast = 0x5F;

    // Interface message subtypes
    static constexpr uint8_t kInterfaceResponse = 0x00;
    static constexpr uint8_t kRfyRemoteList = 0x03;
    static constexpr uint8_t kWrongCommand = 0xFF;

    // Transmitter answers
    static constexpr uint8_t kAck = 0x00;
    static constexpr uint8_t kNak = 0x02;

    // Host on a serial port: init() starts it, poll() reads it.
    Rfxtrx(Hub &hub, SerialPort &port);
    // Host reached another way: write() gets every packet for the host, one call per packet, and
    // the host bytes are given to receive().
    Rfxtrx(Hub &hub, Write write, void *context = nullptr);

    // Starts the port (if any) and registers the bridge on the hub, so the received messages reach
    // the host. kFull when the hub has no listener slot left.
    Result init();
    // Unregisters the bridge and stops the port.
    void uninit();
    // Passes what the host sent on the port to receive(). Call from the thread of hub.poll().
    void poll();

    // Optional. Settings already loaded: the receiving modes saved by the host are applied at once.
    void setSettings(Settings &settings);
    // Optional: the RFY list / erase commands work on the rolling codes of this protocol.
    void setSomfy(protocols::SomfyRts &somfy) { somfy_ = &somfy; }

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
    bool rfyConfiguration(const uint8_t *packet, size_t size);
    static void sendRemote(uint32_t address, uint16_t nextCode, void *context);
    void interfaceCommand(const uint8_t *packet);
    void saveModes();
    void sendStatus(uint8_t sequence, uint8_t command);
    void send(const uint8_t *packet, size_t size);
    static void writePort(const uint8_t *data, size_t size, void *context);
    void sendTransmitterAnswer(uint8_t sequence, bool ok);
    bool enabled(ProtocolId id) const;
    void supportedModes(uint8_t (&modes)[kModeBytes]) const;

    Hub &hub_;
    SerialPort *port_{nullptr};
    Write write_;
    void *context_;
    Settings *settings_{nullptr};
    protocols::SomfyRts *somfy_{nullptr};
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
