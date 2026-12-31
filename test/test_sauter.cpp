// Sauter frame codec against the frames captured from the original remote
// (oziotsensors/heater_sauter/reverse.txt).

#include <string.h>

#include "rf32/core/settings.h"
#include "rf32/platform/system.h"
#include "rf32/protocols/sauter.h"
#include "ram_flash.h"
#include "test_common.h"

using rf32::HeaterMode;
using rf32::kSuccess;
using rf32::protocols::Sauter;

namespace test {

namespace {

struct Capture {
    const char *label;
    uint8_t data[Sauter::kFrameSize];
    HeaterMode mode;
    float temperature;
};

// On-air payload (CC1101 length byte 0x19 removed)
const Capture kCaptures[] = {
    {"off", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x00, 0x00, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x5D, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0x80, 0x77}, HeaterMode::Off, 0.0f},
    {"on 23", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x20, 0x16, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x5D, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0xB6, 0x77}, HeaterMode::Comfort, 23.0f},
    {"on 23.5", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x20, 0x17, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x5D, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0xB7, 0x77}, HeaterMode::Comfort, 23.5f},
    {"boost 24", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x28, 0x18, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x52, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0xBF, 0x77}, HeaterMode::Boost, 24.0f},
    {"on 24", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x20, 0x18, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x56, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0xB3, 0x77}, HeaterMode::Comfort, 24.0f},
    {"off 10h56", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x00, 0x00, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x56, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0x8B, 0x77}, HeaterMode::Off, 0.0f},
    {"on 23 sunday", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x20, 0x16, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x56, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0xBD, 0x77}, HeaterMode::Comfort, 23.0f},
    {"boost 24 (2)", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x28, 0x18, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x62, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0x8F, 0x77}, HeaterMode::Boost, 24.0f},
    {"eco 17.5", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x18, 0x0B, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x60, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0xAE, 0x77}, HeaterMode::Eco, 17.5f},
    {"eco 19", {0x00, 0x20, 0x5A, 0xB5, 0x07, 0x52, 0x18, 0x0E, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x60, 0x02, 0x70, 0x00, 0x00, 0x00, 0x08, 0x0B, 0xAB, 0x77}, HeaterMode::Eco, 19.0f},
};

// Remote 0x4AB507 and its heater 0x0E16, captured on the ESP32 carrier next to the heater:
// remote frame, then the heater acknowledgement (mode now applied).
const uint8_t kRemoteComfort[Sauter::kFrameSize] = {0x00, 0x20, 0x4A, 0xB5, 0x07, 0x52, 0x20, 0x17, 0x00, 0x54, 0x00, 0x00, 0x00, 0x62, 0x00, 0x58, 0x02, 0x70, 0x00, 0x00, 0x00, 0x0E, 0x16, 0xB9, 0x77};
const uint8_t kAckOff[Sauter::kAckFrameSize] = {0x00, 0x20, 0x0E, 0x16, 0x08, 0x57, 0x00, 0x00, 0x00, 0x45, 0x00, 0x00, 0x01, 0x76, 0x01, 0x00, 0x09, 0x4A, 0xB5, 0xA2, 0x77};
const uint8_t kAckComfort[Sauter::kAckFrameSize] = {0x00, 0x20, 0x0E, 0x16, 0x08, 0x57, 0x20, 0x00, 0x00, 0x45, 0x00, 0x00, 0x01, 0x76, 0x01, 0x00, 0x09, 0x4A, 0xB5, 0x82, 0x77};
const uint8_t kAckBoost[Sauter::kAckFrameSize] = {0x00, 0x20, 0x0E, 0x16, 0x08, 0x57, 0x28, 0x00, 0x00, 0x45, 0x00, 0x00, 0x01, 0x76, 0x01, 0x00, 0x0A, 0x4A, 0xB5, 0x89, 0x77};

void testDuplicatedRemote() {
    RamFlash flash;
    rf32::FlashSettings settings(flash);
    check(settings.load() == kSuccess, "sauter learn", "settings");
    Sauter sauter(&settings);
    rf32::Message message;

    // Not learned: nothing sent, the acknowledgement is not reported
    rf32::Message command = Sauter::message(0x4AB507, HeaterMode::Comfort, 23.5f);
    uint8_t out[Sauter::kFrameSize];
    size_t size = 0;
    check(sauter.encode(command, out, sizeof(out), size) == rf32::kInvalidState, "sauter learn",
          "unknown remote not sent");
    check(sauter.decode(kAckComfort, sizeof(kAckComfort), message) == rf32::kNotSupported, "sauter learn",
          "ack of an unknown remote ignored");

    // A remote frame outside learning is decoded but not learned
    check(sauter.decode(kRemoteComfort, sizeof(kRemoteComfort), message) == kSuccess && message.address == 0x4AB507 &&
              message.unit == Sauter::kUnitRemote && message.setpoint == 23.5f,
          "sauter learn", "remote frame decoded");
    uint16_t heater = 0;
    check(!sauter.heaterOf(0x4AB507, heater) && sauter.forEachRemote(nullptr, nullptr) == 0, "sauter learn",
          "not learned outside learning");

    // Learning: the next remote frame records its heater, then learning stops
    sauter.learn(1000);
    check(sauter.learning(), "sauter learn", "learning");
    check(sauter.decode(kRemoteComfort, sizeof(kRemoteComfort), message) == kSuccess, "sauter learn", "frame");
    check(!sauter.learning() && sauter.lastLearned() == 0x4AB507 && sauter.heaterOf(0x4AB507, heater) &&
              heater == 0x0E16,
          "sauter learn", "remote and heater saved");

    // Sent as a duplicate: same bytes as the real remote
    command.setTemperature(22.0f);
    check(sauter.encode(command, out, sizeof(out), size) == kSuccess && size == Sauter::kFrameSize &&
              memcmp(out, kRemoteComfort, sizeof(out)) == 0,
          "sauter learn", "duplicate frame matches the remote");

    // Acknowledgements reported for the learned remote, with the mode applied
    const struct {
        const uint8_t *data;
        HeaterMode mode;
    } acks[] = {{kAckOff, HeaterMode::Off}, {kAckComfort, HeaterMode::Comfort}, {kAckBoost, HeaterMode::Boost}};
    for (const auto &a : acks) {
        check(sauter.decode(a.data, Sauter::kAckFrameSize, message) == kSuccess && message.address == 0x4AB507 &&
                  message.unit == Sauter::kUnitAck && message.heaterMode == a.mode &&
                  !message.has(rf32::field::kSetpoint),
              "sauter ack", rf32::heaterModeName(a.mode));
    }
    uint8_t bad[Sauter::kAckFrameSize];
    memcpy(bad, kAckBoost, sizeof(bad));
    bad[16] ^= 0x01;
    check(sauter.decode(bad, sizeof(bad), message) == rf32::kInvalidCrc, "sauter ack", "bad checksum rejected");
    rf32::Message ack;
    sauter.decode(kAckBoost, sizeof(kAckBoost), ack);
    check(sauter.encode(ack, out, sizeof(out), size) == rf32::kInvalidParameters, "sauter ack", "not sent");

    // Learning times out
    sauter.learn(1000);
    rf32::time_delay_ms(1001);
    check(!sauter.learning(), "sauter learn", "timeout");

    // By hand, and forgotten
    check(sauter.addRemote(0x123456, 0xABCD) == kSuccess && sauter.heaterOf(0x123456, heater) && heater == 0xABCD,
          "sauter remotes", "added by hand");
    check(sauter.forEachRemote(nullptr, nullptr) == 2, "sauter remotes", "two remotes");
    check(sauter.forget(0x123456) == kSuccess && !sauter.heaterOf(0x123456, heater) &&
              sauter.forEachRemote(nullptr, nullptr) == 1,
          "sauter remotes", "forgotten");
}

}  // namespace

void runSauterTests() {
    RamFlash flash;
    rf32::FlashSettings settings(flash);
    settings.load();
    Sauter sauter(&settings);
    check(sauter.addRemote(Sauter::kDefaultRemoteId, Sauter::kDefaultHeater) == kSuccess, "sauter", "remote of the captures");
    for (const Capture &c : kCaptures) {
        Sauter::Frame frame;
        check(Sauter::decodeFrame(c.data, sizeof(c.data), frame) == kSuccess, c.label, "decode");
        check(frame.mode == c.mode, c.label, "mode");
        check(frame.temperature == c.temperature, c.label, "temperature");
        check(frame.remoteId == Sauter::kDefaultRemoteId && frame.heater == Sauter::kDefaultHeater, c.label,
              "remote id and heater");

        uint8_t encoded[Sauter::kFrameSize];
        Sauter::encodeFrame(frame, encoded);
        check(memcmp(encoded, c.data, sizeof(encoded)) == 0, c.label, "re-encode matches capture");

        // Same round trip through the generic Message
        rf32::Message message;
        check(sauter.decode(c.data, sizeof(c.data), message) == kSuccess, c.label, "message decode");
        check(message.protocol == rf32::ProtocolId::Sauter && message.address == 0x5AB507, c.label, "message id");
        check(message.heaterMode == c.mode, c.label, "message mode");
        check(message.has(rf32::field::kTemperature), c.label, "message room temperature");
        uint8_t out[Sauter::kFrameSize];
        size_t size = 0;
        check(sauter.encode(message, out, sizeof(out), size) == kSuccess && size == Sauter::kFrameSize, c.label,
              "message encode");
        check(memcmp(out, c.data, sizeof(out)) == 0, c.label, "message re-encode matches capture");
    }

    // Corrupted checksum must be rejected
    Capture bad = kCaptures[1];
    bad.data[23] ^= 0x01;
    Sauter::Frame frame;
    check(Sauter::decodeFrame(bad.data, sizeof(bad.data), frame) == rf32::kInvalidCrc, "sauter bad crc", "rejected");

    // Temperature clamping
    frame.mode = HeaterMode::Comfort;
    frame.temperature = 40.0f;
    uint8_t out[Sauter::kFrameSize];
    Sauter::encodeFrame(frame, out);
    check(out[7] == static_cast<uint8_t>((Sauter::kMaxTemperature - 12.0f) * 2), "sauter clamp", "max temperature");

    // A mode without setpoint cannot be sent
    rf32::Message message;
    message.protocol = rf32::ProtocolId::Sauter;
    message.address = 0x5AB507;
    message.command = rf32::Command::SetHeater;
    message.heaterMode = HeaterMode::Comfort;
    size_t size = 0;
    check(sauter.encode(message, out, sizeof(out), size) == rf32::kInvalidParameters, "sauter no setpoint",
          "rejected");

    testDuplicatedRemote();
}

}  // namespace test
