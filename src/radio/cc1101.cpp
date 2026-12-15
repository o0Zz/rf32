#include "rf32/radio/cc1101.h"

#include <string.h>

#include "rf32/core/platform.h"

namespace rf32 {
namespace radio {

namespace {

// SPI header bits
constexpr uint8_t kWriteBurst = 0x40;
constexpr uint8_t kReadSingle = 0x80;
constexpr uint8_t kReadBurst = 0xC0;

// Registers
constexpr uint8_t kRegFreq2 = 0x0D;
constexpr uint8_t kRegPaTable = 0x3E;
constexpr uint8_t kRegFifo = 0x3F;

// Command strobes
constexpr uint8_t kSRES = 0x30;
constexpr uint8_t kSCAL = 0x33;
constexpr uint8_t kSRX = 0x34;
constexpr uint8_t kSTX = 0x35;
constexpr uint8_t kSIDLE = 0x36;
constexpr uint8_t kSPWD = 0x39;
constexpr uint8_t kSFRX = 0x3A;
constexpr uint8_t kSFTX = 0x3B;

// Status registers (read with the burst bit set)
constexpr uint8_t kStatusPartNum = 0x30;
constexpr uint8_t kStatusVersion = 0x31;
constexpr uint8_t kStatusLqi = 0x33;
constexpr uint8_t kStatusRssi = 0x34;
constexpr uint8_t kStatusMarcState = 0x35;
constexpr uint8_t kStatusRxBytes = 0x3B;

// MARCSTATE values
constexpr uint8_t kStateIdle = 0x01;
constexpr uint8_t kStateRx = 0x0D;
constexpr uint8_t kStateTx = 0x13;
constexpr uint8_t kStateRxOverflow = 0x11;

constexpr uint8_t kRxBytesOverflow = 0x80;
constexpr uint8_t kRxBytesMask = 0x7F;

constexpr uint32_t kStateTimeoutMs = 50;
// Long preamble (24 bytes) + Manchester at 9.6 kBaud: a 26-byte packet takes ~90 ms on air.
constexpr uint32_t kTxTimeoutMs = 500;

constexpr int16_t kRssiOffsetDb = 74;  // Datasheet table 31, 433 and 868 MHz

int16_t rssiToDbm(uint8_t raw) {
    const int16_t value = raw >= 128 ? static_cast<int16_t>(raw) - 256 : raw;
    return value / 2 - kRssiOffsetDb;
}

}  // namespace

Cc1101::Cc1101(transport::SpiTransport &spi) : spi_(spi) {}

Result Cc1101::init(const Cc1101Config &config) {
    receiving_ = false;

    if (config.paTableSize == 0 || config.paTableSize > sizeof(config.paTable)) {
        return kInvalidParameters;
    }

    Result ret = spi_.open();
    if (ret != kSuccess) {
        return ret;
    }

    // Manual power-on reset sequence (datasheet 19.1.2): pulse CSn, then SRES.
    spi_.deselect();
    time_delay_us(5);
    if (spi_.select() == kSuccess) {
        spi_.deselect();
    }
    time_delay_us(40);

    ret = strobe(kSRES);
    if (ret != kSuccess) {
        RF32_LOG_ERROR("CC1101 reset failed (%d), check wiring", ret);
        return kDeviceNotFound;
    }
    time_delay_ms(1);

    uint8_t partNum = 0;
    uint8_t version = 0;
    readStatus(kStatusPartNum, partNum);
    readStatus(kStatusVersion, version);
    if (version == 0x00 || version == 0xFF) {
        RF32_LOG_ERROR("CC1101 not found (partnum=0x%02X version=0x%02X)", partNum, version);
        return kDeviceNotFound;
    }
    RF32_LOG_INFO("CC1101 found (partnum=0x%02X version=0x%02X)", partNum, version);

    ret = writeBurst(0x00, config.registers, kCc1101ConfigRegisterCount);
    if (ret != kSuccess) {
        return ret;
    }

    ret = writeBurst(kRegPaTable, config.paTable, config.paTableSize);
    if (ret != kSuccess) {
        return ret;
    }
    memcpy(paTable_, config.paTable, config.paTableSize);
    paTableSize_ = config.paTableSize;

    // Check the configuration really landed in the chip
    for (uint8_t i = 0; i < kCc1101ConfigRegisterCount; ++i) {
        uint8_t value = 0;
        readRegister(i, value);
        if (value != config.registers[i]) {
            RF32_LOG_ERROR("CC1101 register 0x%02X readback 0x%02X != 0x%02X", i, value, config.registers[i]);
            return kDeviceInitFailed;
        }
    }

    strobe(kSIDLE);
    strobe(kSCAL);
    waitForState(kStateIdle, kStateTimeoutMs);
    strobe(kSFRX);
    strobe(kSFTX);

    return kSuccess;
}

Result Cc1101::setFrequency(uint32_t frequencyHz) {
    if (frequencyHz < 300000000u || frequencyHz > 928000000u) {
        return kInvalidParameters;
    }
    const uint32_t word = static_cast<uint32_t>((static_cast<uint64_t>(frequencyHz) << 16) / kCc1101CrystalHz);
    const uint8_t regs[3] = {
        static_cast<uint8_t>((word >> 16) & 0xFF),
        static_cast<uint8_t>((word >> 8) & 0xFF),
        static_cast<uint8_t>(word & 0xFF),
    };

    const bool wasReceiving = receiving_;
    enterIdle();
    Result ret = writeBurst(kRegFreq2, regs, sizeof(regs));
    if (ret == kSuccess && wasReceiving) {
        ret = startReceive();
    }
    return ret;
}

Result Cc1101::send(const uint8_t *payload, size_t size) {
    if (!payload || size == 0 || size > kMaxPacketSize) {
        return kInvalidParameters;
    }

    const bool wasReceiving = receiving_;
    // A received packet not read yet stays in the RX FIFO (separate from the TX FIFO):
    // receive() returns it after the transmission.
    bool packetPending = false;
    if (wasReceiving && marcState() == kStateIdle) {
        uint8_t rxBytes = 0;
        packetPending = readStatusStable(kStatusRxBytes, rxBytes) == kSuccess && (rxBytes & kRxBytesMask) != 0 &&
                        !(rxBytes & kRxBytesOverflow);
    }
    enterIdle();
    strobe(kSFTX);

    uint8_t buffer[kCc1101FifoSize];
    buffer[0] = static_cast<uint8_t>(size);
    memcpy(&buffer[1], payload, size);

    Result ret = writeBurst(kRegFifo, buffer, size + 1);
    if (ret == kSuccess) {
        ret = strobe(kSTX);
    }

    // MCSM1.TXOFF_MODE=0: the radio returns to IDLE once the packet is out.
    if (ret == kSuccess && !waitForState(kStateIdle, kTxTimeoutMs)) {
        RF32_LOG_ERROR("CC1101 TX timeout (state 0x%02X)", marcState());
        ret = kTimeout;
    }

    if (ret != kSuccess) {
        enterIdle();
        strobe(kSFTX);
    }

    if (wasReceiving && !packetPending) {
        startReceive();
    }
    return ret;
}

Result Cc1101::startReceive() {
    enterIdle();
    strobe(kSFRX);

    Result ret = strobe(kSRX);
    if (ret != kSuccess) {
        return ret;
    }
    if (!waitForState(kStateRx, kStateTimeoutMs)) {
        RF32_LOG_ERROR("CC1101 cannot enter RX (state 0x%02X)", marcState());
        return kTimeout;
    }

    receiving_ = true;
    return kSuccess;
}

Result Cc1101::stopReceive() {
    receiving_ = false;
    enterIdle();
    return strobe(kSFRX);
}

Result Cc1101::startTransmit() {
    receiving_ = false;
    enterIdle();
    Result ret = strobe(kSTX);
    if (ret != kSuccess) {
        return ret;
    }
    if (!waitForState(kStateTx, kStateTimeoutMs)) {
        RF32_LOG_ERROR("CC1101 cannot enter TX (state 0x%02X)", marcState());
        enterIdle();
        return kTimeout;
    }
    return kSuccess;
}

Result Cc1101::idle() {
    receiving_ = false;
    enterIdle();
    return kSuccess;
}

Result Cc1101::receive(Packet &packet) {
    packet.length = 0;

    if (!receiving_) {
        return kInvalidState;
    }

    // State first: MCSM1.RXOFF_MODE=0, the radio goes to IDLE once a full packet is in the FIFO.
    // Reading RXBYTES before would race with the end of the packet (FIFO count too small).
    const uint8_t state = marcState();
    if (state == kStateRxOverflow) {
        RF32_LOG_WARNING("CC1101 RX FIFO overflow, packet dropped");
        startReceive();
        return kReadError;
    }
    if (state != kStateIdle) {
        return kNoData;
    }

    uint8_t rxBytes = 0;
    Result ret = readStatusStable(kStatusRxBytes, rxBytes);
    if (ret != kSuccess) {
        return ret;
    }
    if (rxBytes & kRxBytesOverflow) {
        RF32_LOG_WARNING("CC1101 RX FIFO overflow, packet dropped");
        startReceive();
        return kReadError;
    }

    const uint8_t available = rxBytes & kRxBytesMask;
    if (available == 0) {
        startReceive();  // Packet discarded by the radio (length filter), listen again
        return kNoData;
    }

    uint8_t length = 0;
    readBurst(kRegFifo, &length, 1);
    if (length == 0 || length > kMaxPacketSize || length > available - 1) {
        RF32_LOG_WARNING("CC1101 invalid packet length %u (fifo %u)", length, available);
        startReceive();
        return kInvalidData;
    }

    readBurst(kRegFifo, packet.data, length);
    packet.length = length;

    uint8_t raw = 0;
    readStatus(kStatusRssi, raw);
    packet.rssiDbm = rssiToDbm(raw);
    readStatus(kStatusLqi, raw);
    packet.lqi = raw & 0x7F;

    startReceive();
    return kSuccess;
}

Result Cc1101::powerDown() {
    receiving_ = false;
    enterIdle();
    return strobe(kSPWD);  // Wakes up on the next CSn falling edge
}

Result Cc1101::wakeUp() {
    enterIdle();  // The strobe pulls CSn low: the chip leaves SLEEP
    if (paTableSize_ == 0) {
        return kInvalidState;  // init() not called
    }
    return writeBurst(kRegPaTable, paTable_, paTableSize_);
}

// --- Low level ---

Result Cc1101::strobe(uint8_t command) {
    Result ret = spi_.select();
    if (ret != kSuccess) {
        return ret;
    }
    ret = spi_.transfer(&command, 1);
    spi_.deselect();
    return ret;
}

Result Cc1101::writeRegister(uint8_t address, uint8_t value) {
    uint8_t buffer[2] = {address, value};
    Result ret = spi_.select();
    if (ret != kSuccess) {
        return ret;
    }
    ret = spi_.transfer(buffer, sizeof(buffer));
    spi_.deselect();
    return ret;
}

Result Cc1101::writeBurst(uint8_t address, const uint8_t *data, size_t size) {
    uint8_t buffer[kCc1101FifoSize + 1];
    if (size > kCc1101FifoSize) {
        return kInvalidParameters;
    }
    buffer[0] = address | kWriteBurst;
    memcpy(&buffer[1], data, size);

    Result ret = spi_.select();
    if (ret != kSuccess) {
        return ret;
    }
    ret = spi_.transfer(buffer, size + 1);
    spi_.deselect();
    return ret;
}

Result Cc1101::readRegister(uint8_t address, uint8_t &value) {
    uint8_t buffer[2] = {static_cast<uint8_t>(address | kReadSingle), 0x00};
    Result ret = spi_.select();
    if (ret != kSuccess) {
        return ret;
    }
    ret = spi_.transfer(buffer, sizeof(buffer));
    spi_.deselect();
    value = buffer[1];
    return ret;
}

Result Cc1101::readStatus(uint8_t address, uint8_t &value) {
    // Status registers share addresses with strobes: the burst bit selects the register.
    uint8_t buffer[2] = {static_cast<uint8_t>(address | kReadBurst), 0x00};
    Result ret = spi_.select();
    if (ret != kSuccess) {
        return ret;
    }
    ret = spi_.transfer(buffer, sizeof(buffer));
    spi_.deselect();
    value = buffer[1];
    return ret;
}

Result Cc1101::readBurst(uint8_t address, uint8_t *data, size_t size) {
    uint8_t buffer[kCc1101FifoSize + 1];
    if (size > kCc1101FifoSize) {
        return kInvalidParameters;
    }
    memset(buffer, 0, size + 1);
    buffer[0] = address | kReadBurst;

    Result ret = spi_.select();
    if (ret != kSuccess) {
        return ret;
    }
    ret = spi_.transfer(buffer, size + 1);
    spi_.deselect();
    memcpy(data, &buffer[1], size);
    return ret;
}

Result Cc1101::readStatusStable(uint8_t address, uint8_t &value) {
    // Errata SWRZ020: RXBYTES/TXBYTES/MARCSTATE can be wrong when read while they change.
    uint8_t previous = 0;
    Result ret = readStatus(address, previous);
    for (int i = 0; i < 8 && ret == kSuccess; ++i) {
        ret = readStatus(address, value);
        if (value == previous) {
            return ret;
        }
        previous = value;
    }
    return ret == kSuccess ? kReadError : ret;
}

uint8_t Cc1101::marcState() {
    uint8_t value = 0;
    readStatusStable(kStatusMarcState, value);
    return value & 0x1F;
}

bool Cc1101::waitForState(uint8_t state, uint32_t timeoutMs) {
    const uint32_t start = time_now_ms();
    do {
        if (marcState() == state) {
            return true;
        }
        time_delay_ms(1);
    } while (time_elapsed_ms(start) < timeoutMs);
    return false;
}

void Cc1101::enterIdle() {
    strobe(kSIDLE);
    waitForState(kStateIdle, kStateTimeoutMs);
}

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

}  // namespace radio
}  // namespace rf32
