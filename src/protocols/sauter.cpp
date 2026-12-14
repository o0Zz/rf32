#include "heater_lib/protocols/sauter.h"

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

namespace heater_lib {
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
constexpr uint16_t kDefaultRoomTemperatureRaw = 0x0056;  // 21.5 C, value seen in most captures

constexpr uint32_t kRepeatGapMs = 50;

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
constexpr radio::Cc1101Config kRadioConfig = {
    {
        0x29,  // 0x00 IOCFG2
        0x2E,  // 0x01 IOCFG1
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
    0x26,  // PATABLE[0], same output power as the original remote
};

bool sameId(const Sauter::RemoteId &a, const Sauter::RemoteId &b) {
    return memcmp(a.bytes, b.bytes, sizeof(a.bytes)) == 0;
}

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
    if (temperature < Sauter::kMinTemperature) {
        temperature = Sauter::kMinTemperature;
    } else if (temperature > Sauter::kMaxTemperature) {
        temperature = Sauter::kMaxTemperature;
    }
    return static_cast<uint8_t>((temperature - kTemperatureOffset) * 2.0f + 0.5f);  // 0.5 C steps
}

}  // namespace

constexpr Sauter::RemoteId Sauter::kDefaultRemoteId;

Sauter::Sauter(radio::Cc1101 &radio, RemoteId remoteId)
    : radio_(radio), remoteId_(remoteId), roomTemperatureRaw_(kDefaultRoomTemperatureRaw) {}

const radio::Cc1101Config &Sauter::radioConfig() {
    return kRadioConfig;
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
    memcpy(&out[kIdxRemoteId], frame.remoteId.bytes, sizeof(frame.remoteId.bytes));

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

    memcpy(frame.remoteId.bytes, &data[kIdxRemoteId], sizeof(frame.remoteId.bytes));
    frame.temperature = frame.mode == HeaterMode::Off
                            ? 0.0f
                            : kTemperatureOffset + static_cast<float>(data[kIdxTemperature]) / 2.0f;
    frame.roomTemperatureRaw = static_cast<uint16_t>((data[kIdxRoomTemperature] << 8) | data[kIdxRoomTemperature + 1]);
    return kSuccess;
}

Result Sauter::init() {
    Result ret = radio_.init(kRadioConfig);
    if (ret != kSuccess) {
        return ret;
    }
    // Listen for the original remote so its changes are reflected in getState().
    return radio_.startReceive();
}

Result Sauter::setState(const HeaterSettings &settings) {
    if (settings.mode >= HeaterMode::Count) {
        return kInvalidParameters;
    }

    Frame frame;
    frame.remoteId = remoteId_;
    frame.mode = settings.mode;
    frame.temperature = settings.temperature;
    frame.roomTemperatureRaw = roomTemperatureRaw_;

    uint8_t buffer[kFrameSize];
    encodeFrame(frame, buffer);

    HEATER_LOG_DEBUG("Sauter TX mode=%u temp=%.1f", static_cast<unsigned>(settings.mode), settings.temperature);
    HEATER_LOG_BUFFER(buffer, kFrameSize);

    Result ret = kSuccess;
    for (uint8_t i = 0; i < repeatCount_; ++i) {
        if (i > 0) {
            time_delay_ms(kRepeatGapMs);
        }
        ret = radio_.send(buffer, kFrameSize);
        if (ret != kSuccess) {
            HEATER_LOG_ERROR("Sauter TX failed (%d)", ret);
            return ret;
        }
    }

    state_.mode = settings.mode;
    if (settings.mode != HeaterMode::Off) {
        state_.temperature = kTemperatureOffset + static_cast<float>(buffer[kIdxTemperature]) / 2.0f;
    }
    return kSuccess;
}

Result Sauter::getState(HeaterSettings &settings) {
    settings = state_;
    return kSuccess;
}

Result Sauter::getRoomTemperature(float &temperature) {
    if (!roomTemperatureKnown_) {
        return kNoData;
    }
    temperature = static_cast<float>(roomTemperatureRaw_) / 4.0f;
    return kSuccess;
}

void Sauter::setRoomTemperature(float temperature) {
    if (temperature < 0.0f) {
        temperature = 0.0f;
    }
    roomTemperatureRaw_ = static_cast<uint16_t>(temperature * 4.0f + 0.5f);
    roomTemperatureKnown_ = true;
}

Result Sauter::receive(Frame &frame) {
    if (!radio_.isReceiving()) {
        Result ret = radio_.startReceive();
        if (ret != kSuccess) {
            return ret;
        }
    }

    radio::Cc1101Packet packet;
    Result ret = radio_.receive(packet);
    if (ret != kSuccess) {
        return ret;
    }

    HEATER_LOG_DEBUG("Sauter RX %u bytes, rssi=%d dBm, lqi=%u", packet.length, packet.rssiDbm, packet.lqi);
    HEATER_LOG_BUFFER(packet.data, packet.length);

    ret = decodeFrame(packet.data, packet.length, frame);
    if (ret != kSuccess) {
        HEATER_LOG_DEBUG("Sauter RX frame ignored (%d)", ret);
    }
    return ret;
}

Result Sauter::poll() {
    Frame frame;
    Result ret = receive(frame);
    if (ret != kSuccess) {
        return ret;
    }

    lastReceived_ = frame;

    if (!promiscuous_ && !sameId(frame.remoteId, remoteId_)) {
        HEATER_LOG_DEBUG("Sauter RX from other remote %02X %02X %02X",
                         frame.remoteId.bytes[0], frame.remoteId.bytes[1], frame.remoteId.bytes[2]);
        return kNoData;
    }

    state_.mode = frame.mode;
    if (frame.mode != HeaterMode::Off) {
        state_.temperature = frame.temperature;
    }
    roomTemperatureRaw_ = frame.roomTemperatureRaw;
    roomTemperatureKnown_ = true;

    HEATER_LOG_INFO("Sauter remote: mode=%u temp=%.1f room=%.2f", static_cast<unsigned>(frame.mode),
                    frame.temperature, frame.roomTemperatureRaw / 4.0f);

    if (callback_) {
        callback_(frame, callbackContext_);
    }
    return kSuccess;
}

}  // namespace protocols
}  // namespace heater_lib
