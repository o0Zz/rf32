#include "rf32/protocols/sauter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rf32/platform/system.h"

// Reverse-engineered from captures of the original Sauter RF remote (868 MHz CC1101).
//
// On-air payload (25 bytes, after the CC1101 length byte 0x19):
//
//  idx  value       meaning
//   0   00          unknown (address byte? always 0)
//   1   20          start of frame
//   2-4 5A B5 07    remote id
//   5   52          block tag
//   6   MM          mode: 00 off, 20 comfort, 18 eco, 28 boost
//   7   TT          target temperature: (T - 12) * 2, 0 when off
//   8   00
//   9   54          block tag
//  10-12 00 00 00
//  13   62          block tag
//  14-15 RR RR      big endian, looks like room temperature x4 (0x0056 = 21.5 C) - unconfirmed
//  16   02
//  17   70          block tag
//  18-20 00 00 00
//  21-22 HH HH     heater address (0x080B in the first captures, 0x0E16 for another heater)
//  23   CK          XOR of bytes 1..22
//  24   77          end of frame
//
// Heater acknowledgement (21 bytes), sent about 100 ms after each remote frame. The remote repeats
// its frame until the acknowledgement shows the new mode:
//
//  idx  value       meaning
//   0   00
//   1   20          start of frame
//   2-3 HH HH       heater address
//   4   08          unknown
//   5   57          block tag
//   6   MM          mode now applied (same codes as the remote)
//   7-8 00 00
//   9   45          block tag
//  10-12 00 00 01
//  13   76          block tag
//  14-16 01 00 09   unknown, 09 then 0A in successive captures
//  17-18 RR RR      first 16 bits of the remote id
//  19   CK          XOR of bytes 1..18
//  20   77          end of frame

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kStart = 0x20;
constexpr uint8_t kEnd = 0x77;

constexpr size_t kIdxStart = 1;
constexpr size_t kIdxRemoteId = 2;
constexpr size_t kIdxMode = 6;
constexpr size_t kIdxTemperature = 7;
constexpr size_t kIdxRoomTemperature = 14;
constexpr size_t kIdxHeater = 21;
constexpr size_t kIdxChecksum = 23;
constexpr size_t kIdxEnd = 24;

constexpr uint8_t kAckTag = 0x57;
constexpr size_t kAckIdxHeater = 2;
constexpr size_t kAckIdxTag = 5;
constexpr size_t kAckIdxMode = 6;
constexpr size_t kAckIdxRemote = 17;
constexpr size_t kAckIdxChecksum = 19;
constexpr size_t kAckIdxEnd = 20;

constexpr char kKeyPrefix[] = "sauter_";
constexpr size_t kKeyPrefixLength = sizeof(kKeyPrefix) - 1;

constexpr uint8_t kModeOff = 0x00;
constexpr uint8_t kModeComfort = 0x20;
constexpr uint8_t kModeEco = 0x18;
constexpr uint8_t kModeBoost = 0x28;

constexpr float kTemperatureOffset = 12.0f;

// Frame template from the captures. Bytes set by encodeFrame() are left at 0.
constexpr uint8_t kTemplate[Sauter::kFrameSize] = {
    0x00, kStart, 0x00, 0x00, 0x00,
    0x52, 0x00, 0x00, 0x00,
    0x54, 0x00, 0x00, 0x00,
    0x62, 0x00, 0x00, 0x02,
    0x70, 0x00, 0x00, 0x00,
    0x00, 0x00,
    0x00, kEnd,
};

uint8_t modeToByte(HeaterMode mode) {
    switch (mode) {
        case HeaterMode::Comfort: return kModeComfort;
        case HeaterMode::Eco:     return kModeEco;
        case HeaterMode::Boost:   return kModeBoost;
        case HeaterMode::Off:
        default:                  return kModeOff;
    }
}

bool byteToMode(uint8_t value, HeaterMode &mode) {
    switch (value) {
        case kModeOff:     mode = HeaterMode::Off;     return true;
        case kModeComfort: mode = HeaterMode::Comfort; return true;
        case kModeEco:     mode = HeaterMode::Eco;     return true;
        case kModeBoost:   mode = HeaterMode::Boost;   return true;
        default:           return false;
    }
}

uint8_t temperatureToByte(float temperature) {
    return static_cast<uint8_t>((Sauter::quantize(temperature) - kTemperatureOffset) * 2.0f + 0.5f);
}

// "sauter_4AB507" -> 0x4AB507
bool remoteFromKey(const char *key, uint32_t &remoteId) {
    if (strncmp(key, kKeyPrefix, kKeyPrefixLength) != 0 || strlen(key) != kKeyPrefixLength + 6) {
        return false;
    }
    char *end = nullptr;
    remoteId = static_cast<uint32_t>(strtoul(key + kKeyPrefixLength, &end, 16));
    return end && *end == '\0';
}

struct RemoteWalk {
    Sauter::RemoteVisitor visitor;
    void *context;
    size_t count;
};

}  // namespace

// Read from the CC1101 registers of the original remote (SPI capture, see test/test_cc1101.cpp).
PacketFormat Sauter::format() const {
    PacketFormat format;
    format.modulation = Modulation::Fsk2;
    format.baudRate = 9600;
    format.deviationHz = 28500;
    format.rxBandwidthHz = 200000;
    format.preambleBytes = 24;
    format.syncWord = 0x5056;
    format.manchester = true;
    format.whitening = false;
    format.crc = false;  // XOR checksum in the payload instead
    format.maxLength = 40;
    return format;
}

float Sauter::quantize(float temperature) {
    if (temperature < kMinTemperature) {
        temperature = kMinTemperature;
    } else if (temperature > kMaxTemperature) {
        temperature = kMaxTemperature;
    }
    return static_cast<float>(static_cast<int>(temperature * 2.0f + 0.5f)) / 2.0f;
}

constexpr size_t Sauter::kFrameSize;
constexpr size_t Sauter::kAckFrameSize;
constexpr uint8_t Sauter::kUnitRemote;
constexpr uint8_t Sauter::kUnitAck;
constexpr uint16_t Sauter::kDefaultHeater;
constexpr uint32_t Sauter::kDefaultLearnMs;
constexpr uint32_t Sauter::kAckTimeoutMs;
constexpr float Sauter::kMinTemperature;
constexpr float Sauter::kMaxTemperature;
constexpr uint32_t Sauter::kDefaultRemoteId;
constexpr uint16_t Sauter::kDefaultRoomTemperatureRaw;

Message Sauter::message(uint32_t remoteId, HeaterMode mode, float temperature) {
    Message message;
    message.protocol = ProtocolId::Sauter;
    message.address = remoteId;
    message.command = Command::SetHeater;
    message.heaterMode = mode;
    if (mode != HeaterMode::Off) {
        message.setSetpoint(quantize(temperature));
    }
    return message;
}

uint8_t Sauter::checksum(const uint8_t *data, size_t size) {
    uint8_t crc = 0;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
    }
    return crc;
}

void Sauter::encodeFrame(const Frame &frame, uint8_t out[kFrameSize]) {
    memcpy(out, kTemplate, kFrameSize);
    out[kIdxRemoteId] = static_cast<uint8_t>((frame.remoteId >> 16) & 0xFF);
    out[kIdxRemoteId + 1] = static_cast<uint8_t>((frame.remoteId >> 8) & 0xFF);
    out[kIdxRemoteId + 2] = static_cast<uint8_t>(frame.remoteId & 0xFF);

    out[kIdxMode] = modeToByte(frame.mode);
    out[kIdxTemperature] = frame.mode == HeaterMode::Off ? 0x00 : temperatureToByte(frame.temperature);
    out[kIdxRoomTemperature] = static_cast<uint8_t>(frame.roomTemperatureRaw >> 8);
    out[kIdxRoomTemperature + 1] = static_cast<uint8_t>(frame.roomTemperatureRaw & 0xFF);
    out[kIdxHeater] = static_cast<uint8_t>(frame.heater >> 8);
    out[kIdxHeater + 1] = static_cast<uint8_t>(frame.heater & 0xFF);

    out[kIdxChecksum] = checksum(&out[kIdxStart], kIdxChecksum - kIdxStart);
}

Result Sauter::decodeFrame(const uint8_t *data, size_t size, Frame &frame) {
    if (!data || size != kFrameSize || data[kIdxStart] != kStart || data[kIdxEnd] != kEnd) {
        return kInvalidData;
    }
    if (checksum(&data[kIdxStart], kIdxChecksum - kIdxStart) != data[kIdxChecksum]) {
        return kInvalidCrc;
    }
    if (!byteToMode(data[kIdxMode], frame.mode)) {
        return kInvalidData;
    }

    frame.remoteId = (static_cast<uint32_t>(data[kIdxRemoteId]) << 16) |
                     (static_cast<uint32_t>(data[kIdxRemoteId + 1]) << 8) | data[kIdxRemoteId + 2];
    frame.temperature = frame.mode == HeaterMode::Off
                            ? 0.0f
                            : kTemperatureOffset + static_cast<float>(data[kIdxTemperature]) / 2.0f;
    frame.roomTemperatureRaw =
        static_cast<uint16_t>((data[kIdxRoomTemperature] << 8) | data[kIdxRoomTemperature + 1]);
    frame.heater = static_cast<uint16_t>((data[kIdxHeater] << 8) | data[kIdxHeater + 1]);
    return kSuccess;
}

Result Sauter::decodeAckFrame(const uint8_t *data, size_t size, AckFrame &frame) {
    if (!data || size != kAckFrameSize || data[kIdxStart] != kStart || data[kAckIdxTag] != kAckTag ||
        data[kAckIdxEnd] != kEnd) {
        return kInvalidData;
    }
    if (checksum(&data[kIdxStart], kAckIdxChecksum - kIdxStart) != data[kAckIdxChecksum]) {
        return kInvalidCrc;
    }
    if (!byteToMode(data[kAckIdxMode], frame.mode)) {
        return kInvalidData;
    }
    frame.heater = static_cast<uint16_t>((data[kAckIdxHeater] << 8) | data[kAckIdxHeater + 1]);
    frame.remotePrefix = static_cast<uint16_t>((data[kAckIdxRemote] << 8) | data[kAckIdxRemote + 1]);
    return kSuccess;
}

void Sauter::encodeAckFrame(const AckFrame &frame, uint8_t out[kAckFrameSize]) {
    static constexpr uint8_t kAckTemplate[kAckFrameSize] = {
        0x00, kStart, 0x00, 0x00, 0x08, kAckTag, 0x00, 0x00, 0x00, 0x45, 0x00,
        0x00, 0x01, 0x76, 0x01, 0x00, 0x09, 0x00, 0x00, 0x00, kEnd,
    };
    memcpy(out, kAckTemplate, kAckFrameSize);
    out[kAckIdxHeater] = static_cast<uint8_t>(frame.heater >> 8);
    out[kAckIdxHeater + 1] = static_cast<uint8_t>(frame.heater & 0xFF);
    out[kAckIdxMode] = modeToByte(frame.mode);
    out[kAckIdxRemote] = static_cast<uint8_t>(frame.remotePrefix >> 8);
    out[kAckIdxRemote + 1] = static_cast<uint8_t>(frame.remotePrefix & 0xFF);
    out[kAckIdxChecksum] = checksum(&out[kIdxStart], kAckIdxChecksum - kIdxStart);
}

bool Sauter::acknowledges(const Message &sent, const uint8_t *data, size_t size) const {
    AckFrame ack;
    uint16_t heater = 0;
    return decodeAckFrame(data, size, ack) == kSuccess && heaterOf(sent.address, heater) && ack.heater == heater &&
           ack.remotePrefix == static_cast<uint16_t>(sent.address >> 8) && ack.mode == sent.heaterMode;
}

// --- Duplicated remotes ---

void Sauter::settingsKey(uint32_t remoteId, char (&key)[16]) {
    snprintf(key, sizeof(key), "%s%06lX", kKeyPrefix, static_cast<unsigned long>(remoteId & 0xFFFFFF));
}

void Sauter::learn(uint32_t durationMs) {
    learnStartMs_ = time_now_ms();
    learnDurationMs_ = durationMs;
    lastLearned_ = 0;
}

bool Sauter::learning() const {
    return learnDurationMs_ != 0 && time_elapsed_ms(learnStartMs_) < learnDurationMs_;
}

Result Sauter::addRemote(uint32_t remoteId, uint16_t heater) {
    if (!settings_ || remoteId > 0xFFFFFF) {
        return !settings_ ? kInvalidState : kInvalidParameters;
    }
    char key[16];
    settingsKey(remoteId, key);
    return settings_->setInt32(key, heater);
}

Result Sauter::forget(uint32_t remoteId) {
    if (!settings_) {
        return kInvalidState;
    }
    char key[16];
    settingsKey(remoteId, key);
    const Result ret = settings_->remove(key);
    return ret == kNoData ? kSuccess : ret;
}

bool Sauter::heaterOf(uint32_t remoteId, uint16_t &heater) const {
    if (!settings_) {
        return false;
    }
    char key[16];
    settingsKey(remoteId, key);
    if (!settings_->has(key)) {
        return false;
    }
    heater = static_cast<uint16_t>(settings_->getInt32(key, 0));
    return true;
}

size_t Sauter::forEachRemote(RemoteVisitor visitor, void *context) const {
    RemoteWalk walk{visitor, context, 0};
    if (settings_) {
        settings_->forEach(
            [](const char *key, const char *value, void *data) {
                RemoteWalk &walk = *static_cast<RemoteWalk *>(data);
                uint32_t remoteId;
                if (remoteFromKey(key, remoteId)) {
                    ++walk.count;
                    if (walk.visitor) {
                        walk.visitor(remoteId, static_cast<uint16_t>(strtol(value, nullptr, 10)), walk.context);
                    }
                }
            },
            &walk);
    }
    return walk.count;
}

void Sauter::learnFrom(const Frame &frame) const {
    if (!learning()) {
        learnDurationMs_ = 0;
        return;
    }
    char key[16];
    settingsKey(frame.remoteId, key);
    const Result ret = settings_ ? settings_->setInt32(key, frame.heater) : kInvalidState;
    if (ret == kSuccess) {
        lastLearned_ = frame.remoteId;
        learnDurationMs_ = 0;
        RF32_LOG_INFO("Sauter: remote %06lX learned, heater %04X", static_cast<unsigned long>(frame.remoteId),
                      frame.heater);
    } else {
        RF32_LOG_ERROR("Sauter: remote %06lX not saved (%d)", static_cast<unsigned long>(frame.remoteId), ret);
    }
}

Result Sauter::decode(const uint8_t *data, size_t size, Message &message) const {
    if (size == kAckFrameSize) {
        AckFrame ack;
        const Result ret = decodeAckFrame(data, size, ack);
        if (ret != kSuccess) {
            return ret;
        }
        // The acknowledgement holds 16 bits of the remote id: find the learned remote of this heater
        struct Match {
            const AckFrame &ack;
            uint32_t remoteId;
            bool found;
        } match{ack, 0, false};
        forEachRemote(
            [](uint32_t remoteId, uint16_t heater, void *context) {
                Match &m = *static_cast<Match *>(context);
                if (!m.found && heater == m.ack.heater && (remoteId >> 8) == m.ack.remotePrefix) {
                    m.remoteId = remoteId;
                    m.found = true;
                }
            },
            &match);
        if (!match.found) {
            return kNotSupported;  // Heater of a remote not learned
        }
        message = Message();
        message.protocol = ProtocolId::Sauter;
        message.address = match.remoteId;
        message.unit = kUnitAck;
        message.command = Command::SetHeater;
        message.rawCommand = data[kAckIdxMode];
        message.heaterMode = ack.mode;
        return kSuccess;
    }

    Frame frame;
    const Result ret = decodeFrame(data, size, frame);
    if (ret != kSuccess) {
        return ret;
    }
    if (learnDurationMs_ != 0) {
        learnFrom(frame);
    }
    message = Message();
    message.protocol = ProtocolId::Sauter;
    message.address = frame.remoteId;
    message.command = Command::SetHeater;
    message.rawCommand = modeToByte(frame.mode);
    message.heaterMode = frame.mode;
    if (frame.mode != HeaterMode::Off) {
        message.setSetpoint(frame.temperature);
    }
    message.setTemperature(static_cast<float>(frame.roomTemperatureRaw) / 4.0f);
    return kSuccess;
}

Result Sauter::encode(const Message &message, uint8_t *out, size_t capacity, size_t &size) const {
    if (message.command != Command::SetHeater || message.heaterMode >= HeaterMode::Count ||
        message.address > 0xFFFFFF || message.unit != kUnitRemote) {
        return kInvalidParameters;
    }
    if (message.heaterMode != HeaterMode::Off && !message.has(field::kSetpoint)) {
        return kInvalidParameters;
    }
    if (!out || capacity < kFrameSize) {
        return kInvalidParameters;
    }

    Frame frame;
    if (!heaterOf(message.address, frame.heater)) {
        RF32_LOG_ERROR("Sauter: remote %06lX not learned", static_cast<unsigned long>(message.address));
        return kInvalidState;
    }
    frame.remoteId = message.address;
    frame.mode = message.heaterMode;
    frame.temperature = message.setpoint;
    if (message.has(field::kTemperature) && message.temperature > 0.0f) {
        frame.roomTemperatureRaw = static_cast<uint16_t>(message.temperature * 4.0f + 0.5f);
    }
    encodeFrame(frame, out);
    size = kFrameSize;
    return kSuccess;
}

}  // namespace protocols
}  // namespace rf32
