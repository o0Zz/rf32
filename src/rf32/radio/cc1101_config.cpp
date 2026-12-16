#include "rf32/radio/cc1101_config.h"

#include <string.h>

#include "rf32/radio/radio.h"

namespace rf32 {
namespace radio {

// 433 MHz OOK, asynchronous serial mode (see cc1101_config.h).
const Cc1101Config kCc1101Ook433 = {
    {
        0x0D,  // 0x00 IOCFG2   GDO2 = RX serial data output
        0x2E,  // 0x01 IOCFG1   high-Z while CSn is high (shared MISO)
        0x2E,  // 0x02 IOCFG0   high-Z: the MCU drives TX data into GDO0
        0x47,  // 0x03 FIFOTHR
        0xD3,  // 0x04 SYNC1    unused in async mode
        0x91,  // 0x05 SYNC0
        0xFF,  // 0x06 PKTLEN
        0x04,  // 0x07 PKTCTRL1
        0x32,  // 0x08 PKTCTRL0 asynchronous serial mode, infinite length
        0x00,  // 0x09 ADDR
        0x00,  // 0x0A CHANNR
        0x06,  // 0x0B FSCTRL1  IF 152 kHz
        0x00,  // 0x0C FSCTRL0
        0x10,  // 0x0D FREQ2
        0xAD,  // 0x0E FREQ1
        0xFB,  // 0x0F FREQ0    433.67 MHz
        0x07,  // 0x10 MDMCFG4  RX bandwidth 812 kHz
        0x93,  // 0x11 MDMCFG3
        0x30,  // 0x12 MDMCFG2  ASK/OOK, no sync word
        0x22,  // 0x13 MDMCFG1
        0xF8,  // 0x14 MDMCFG0
        0x15,  // 0x15 DEVIATN  unused (OOK)
        0x07,  // 0x16 MCSM2
        0x30,  // 0x17 MCSM1    IDLE after RX and TX
        0x18,  // 0x18 MCSM0    auto calibrate IDLE -> RX/TX
        0x16,  // 0x19 FOCCFG
        0x6C,  // 0x1A BSCFG
        0x03,  // 0x1B AGCCTRL2 OOK settings from TI DN022
        0x00,  // 0x1C AGCCTRL1
        0x91,  // 0x1D AGCCTRL0
        0x87,  // 0x1E WOREVT1
        0x6B,  // 0x1F WOREVT0
        0xFB,  // 0x20 WORCTRL
        0xB6,  // 0x21 FREND1   RX bandwidth > 101 kHz
        0x11,  // 0x22 FREND0   OOK: PATABLE[0] for "0", PATABLE[1] for "1"
        0xE9,  // 0x23 FSCAL3
        0x2A,  // 0x24 FSCAL2
        0x00,  // 0x25 FSCAL1
        0x1F,  // 0x26 FSCAL0
        0x41,  // 0x27 RCCTRL1
        0x00,  // 0x28 RCCTRL0
    },
    {0x00, 0xC0},  // Carrier off for "0", +10 dBm at 433 MHz for "1"
    2,
};

namespace {

// Packet mode registers common to every protocol. 0 "format": filled by cc1101PacketConfig().
const uint8_t kPacketBase[kCc1101ConfigRegisterCount] = {
    0x29,  // 0x00 IOCFG2
    0x2E,  // 0x01 IOCFG1   high-Z while CSn is high (shared MISO)
    0x06,  // 0x02 IOCFG0   GDO0 asserts on sync word, de-asserts at end of packet
    0x0F,  // 0x03 FIFOTHR
    0x00,  // 0x04 SYNC1     format
    0x00,  // 0x05 SYNC0     format
    0x00,  // 0x06 PKTLEN    format
    0x40,  // 0x07 PKTCTRL1 PQT=2, no status append, no address check
    0x01,  // 0x08 PKTCTRL0 variable length; CRC, whitening: format
    0x00,  // 0x09 ADDR
    0x00,  // 0x0A CHANNR
    0x06,  // 0x0B FSCTRL1
    0x00,  // 0x0C FSCTRL0
    0x00,  // 0x0D FREQ2     format
    0x00,  // 0x0E FREQ1     format
    0x00,  // 0x0F FREQ0     format
    0x00,  // 0x10 MDMCFG4   format
    0x00,  // 0x11 MDMCFG3   format
    0x01,  // 0x12 MDMCFG2  15/16 sync bits; modulation, Manchester: format
    0x02,  // 0x13 MDMCFG1  preamble: format
    0xF8,  // 0x14 MDMCFG0
    0x00,  // 0x15 DEVIATN   format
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
};

constexpr uint8_t kSync1 = 0x04;
constexpr uint8_t kPktLen = 0x06;
constexpr uint8_t kPktCtrl1 = 0x07;
constexpr uint8_t kPktCtrl0 = 0x08;
constexpr uint8_t kFreq2 = 0x0D;
constexpr uint8_t kMdmCfg4 = 0x10;
constexpr uint8_t kMdmCfg3 = 0x11;
constexpr uint8_t kMdmCfg2 = 0x12;
constexpr uint8_t kMdmCfg1 = 0x13;
constexpr uint8_t kDeviatn = 0x15;

// Datasheet 12: baud = (256 + M) * 2^E * crystal / 2^28. Nearest value.
bool dataRate(uint32_t baud, uint8_t &exponent, uint8_t &mantissa) {
    for (uint8_t e = 0; e < 16; ++e) {
        const uint64_t unit = static_cast<uint64_t>(kCc1101CrystalHz) << e;
        const uint32_t m = static_cast<uint32_t>(((static_cast<uint64_t>(baud) << 28) + unit / 2) / unit);
        if (m < 256) {
            return false;  // Below 25 baud
        }
        if (m < 512) {
            exponent = e;
            mantissa = static_cast<uint8_t>(m - 256);
            return true;
        }
    }
    return false;
}

// Datasheet 16.1: deviation = (8 + M) * 2^E * crystal / 2^17. Nearest value.
bool deviation(uint32_t hz, uint8_t &reg) {
    for (uint8_t e = 0; e < 8; ++e) {
        const uint64_t unit = static_cast<uint64_t>(kCc1101CrystalHz) << e;
        const uint32_t m = static_cast<uint32_t>(((static_cast<uint64_t>(hz) << 17) + unit / 2) / unit);
        if (m < 8) {
            return false;  // Below 1.6 kHz
        }
        if (m < 16) {
            reg = static_cast<uint8_t>((e << 4) | (m - 8));
            return true;
        }
    }
    return false;
}

// Datasheet 13: bandwidth = crystal / (8 * (4 + M) * 2^E). Narrowest one that is wide enough.
bool bandwidth(uint32_t hz, uint8_t &reg) {
    for (int value = 15; value >= 0; --value) {  // E (2 bits), M (2 bits): 58 kHz .. 812 kHz
        const uint32_t divider = (8u * (4u + (value & 3))) << (value >> 2);
        if (kCc1101CrystalHz / divider >= hz) {
            reg = static_cast<uint8_t>(value << 4);
            return true;
        }
    }
    return false;
}

bool preamble(uint8_t bytes, uint8_t &reg) {
    constexpr uint8_t kLengths[8] = {2, 3, 4, 6, 8, 12, 16, 24};
    for (uint8_t i = 0; i < 8; ++i) {
        if (kLengths[i] == bytes) {
            reg = static_cast<uint8_t>(i << 4);
            return true;
        }
    }
    return false;
}

}  // namespace

Result cc1101PacketConfig(const protocols::PacketFormat &format, uint32_t frequencyHz, uint8_t paValue,
                          Cc1101Config &config) {
    uint8_t rateExponent = 0;
    uint8_t rateMantissa = 0;
    uint8_t deviationReg = 0;
    uint8_t bandwidthReg = 0;
    uint8_t preambleReg = 0;
    if (!cc1101FrequencyValid(frequencyHz) || !dataRate(format.baudRate, rateExponent, rateMantissa) ||
        !deviation(format.deviationHz, deviationReg) || !bandwidth(format.rxBandwidthHz, bandwidthReg) ||
        !preamble(format.preambleBytes, preambleReg) || format.maxLength == 0 || format.maxLength > kMaxPacketSize) {
        return kInvalidParameters;
    }

    uint8_t *r = config.registers;
    memcpy(r, kPacketBase, sizeof(kPacketBase));
    r[kSync1] = static_cast<uint8_t>(format.syncWord >> 8);
    r[kSync1 + 1] = static_cast<uint8_t>(format.syncWord & 0xFF);
    r[kPktLen] = format.maxLength;
    if (format.crc) {
        r[kPktCtrl0] |= 0x04;
        r[kPktCtrl1] |= 0x08;  // Flush the RX FIFO on a bad CRC
    }
    if (format.whitening) {
        r[kPktCtrl0] |= 0x40;
    }
    const uint32_t frequency = cc1101FrequencyWord(frequencyHz);
    r[kFreq2] = static_cast<uint8_t>(frequency >> 16);
    r[kFreq2 + 1] = static_cast<uint8_t>((frequency >> 8) & 0xFF);
    r[kFreq2 + 2] = static_cast<uint8_t>(frequency & 0xFF);
    r[kMdmCfg4] = static_cast<uint8_t>(bandwidthReg | rateExponent);
    r[kMdmCfg3] = rateMantissa;
    r[kMdmCfg2] |= static_cast<uint8_t>((format.modulation == protocols::Modulation::Gfsk ? 0x10 : 0x00) |
                                        (format.manchester ? 0x08 : 0x00));
    r[kMdmCfg1] |= preambleReg;
    r[kDeviatn] = deviationReg;

    memset(config.paTable, 0, sizeof(config.paTable));
    config.paTable[0] = paValue;
    config.paTableSize = 1;
    return kSuccess;
}

}  // namespace radio
}  // namespace rf32
