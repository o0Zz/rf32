#include "rf32/protocols/sauter.h"

#include <string.h>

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
//  21   08
//  22   0B
//  23   CK          XOR of bytes 1..22
//  24   77          end of frame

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
constexpr size_t kIdxChecksum = 23;
constexpr size_t kIdxEnd = 24;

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
    0x08, 0x0B,
    0x00, kEnd,
};

// CC1101 registers 0x00..0x28 captured on the SPI bus of the original remote.
// 868.25 MHz, 2-FSK, 28.5 kHz deviation, 9.6 kBaud, Manchester, sync word 0x5056,
// variable packet length, no hardware CRC, 24 bytes preamble.
const radio::Cc1101Config kRadioConfig = {
    {
        0x29,  // 0x00 IOCFG2
        0x2E,  // 0x01 IOCFG1   high-Z while CSn is high (shared MISO)
        0x06,  // 0x02 IOCFG0   GDO0 asserts on sync word, de-asserts at end of packet
        0x0F,  // 0x03 FIFOTHR
        0x50,  // 0x04 SYNC1
        0x56,  // 0x05 SYNC0
        0x28,  // 0x06 PKTLEN   max 40 bytes
        0x40,  // 0x07 PKTCTRL1 PQT=2, no status append, no address check
        0x01,  // 0x08 PKTCTRL0 variable length, CRC off, whitening off
        0x00,  // 0x09 ADDR
        0x00,  // 0x0A CHANNR
        0x06,  // 0x0B FSCTRL1
        0x00,  // 0x0C FSCTRL0
        0x21,  // 0x0D FREQ2
        0x64,  // 0x0E FREQ1
        0xF2,  // 0x0F FREQ0    868.25 MHz
        0x88,  // 0x10 MDMCFG4
        0x83,  // 0x11 MDMCFG3  9.6 kBaud
        0x09,  // 0x12 MDMCFG2  2-FSK, Manchester, 15/16 sync bits
        0x72,  // 0x13 MDMCFG1  24 bytes preamble
        0xF8,  // 0x14 MDMCFG0
        0x41,  // 0x15 DEVIATN  28.5 kHz
        0x07,  // 0x16 MCSM2
        0x00,  // 0x17 MCSM1    IDLE after RX and TX
        0x18,  // 0x18 MCSM0    auto calibrate IDLE -> RX/TX
        0x36,  // 0x19 FOCCFG
        0x6C,  // 0x1A BSCFG
        0x03,  // 0x1B AGCCTRL2
        0x40,  // 0x1C AGCCTRL1
        0x91,  // 0x1D AGCCTRL0
        0x00,  // 0x1E WOREVT1
        0x00,  // 0x1F WOREVT0
        0x00,  // 0x20 WORCTRL
        0x56,  // 0x21 FREND1
        0x10,  // 0x22 FREND0
        0xE9,  // 0x23 FSCAL3
        0x2A,  // 0x24 FSCAL2
        0x00,  // 0x25 FSCAL1
        0x1F,  // 0x26 FSCAL0
        0x00,  // 0x27 RCCTRL1
        0x00,  // 0x28 RCCTRL0
    },
    {0x26},  // PATABLE[0], same output power as the original remote
    1,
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

}  // namespace

float Sauter::quantize(float temperature) {
    if (temperature < kMinTemperature) {
        temperature = kMinTemperature;
    } else if (temperature > kMaxTemperature) {
        temperature = kMaxTemperature;
    }
    return static_cast<float>(static_cast<int>(temperature * 2.0f + 0.5f)) / 2.0f;
}

constexpr size_t Sauter::kFrameSize;
constexpr float Sauter::kMinTemperature;
constexpr float Sauter::kMaxTemperature;
constexpr uint32_t Sauter::kDefaultRemoteId;
constexpr uint16_t Sauter::kDefaultRoomTemperatureRaw;

const radio::Cc1101Config *Sauter::cc1101Config() const {
    return &kRadioConfig;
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
    return kSuccess;
}

Result Sauter::decode(const uint8_t *data, size_t size, Message &message) const {
    Frame frame;
    const Result ret = decodeFrame(data, size, frame);
    if (ret != kSuccess) {
        return ret;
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
        message.address > 0xFFFFFF) {
        return kInvalidParameters;
    }
    if (message.heaterMode != HeaterMode::Off && !message.has(field::kSetpoint)) {
        return kInvalidParameters;
    }
    if (!out || capacity < kFrameSize) {
        return kInvalidParameters;
    }

    Frame frame;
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
