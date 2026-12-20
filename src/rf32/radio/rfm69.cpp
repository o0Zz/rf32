#include "rf32/radio/rfm69.h"

#include <string.h>

#include "rf32/platform/system.h"

namespace rf32 {
namespace radio {

namespace {

// SX1231 registers (datasheet section 6)
constexpr uint8_t kRegFifo = 0x00;
constexpr uint8_t kRegOpMode = 0x01;
constexpr uint8_t kRegDataModul = 0x02;
constexpr uint8_t kRegBitrateMsb = 0x03;
constexpr uint8_t kRegFdevMsb = 0x05;
constexpr uint8_t kRegFrfMsb = 0x07;
constexpr uint8_t kRegVersion = 0x10;
constexpr uint8_t kRegPaLevel = 0x11;
constexpr uint8_t kRegOcp = 0x13;
constexpr uint8_t kRegLna = 0x18;
constexpr uint8_t kRegRxBw = 0x19;
constexpr uint8_t kRegAfcBw = 0x1A;
constexpr uint8_t kRegOokPeak = 0x1B;
constexpr uint8_t kRegOokFix = 0x1D;
constexpr uint8_t kRegRssiValue = 0x24;
constexpr uint8_t kRegDioMapping1 = 0x25;
constexpr uint8_t kRegDioMapping2 = 0x26;
constexpr uint8_t kRegIrqFlags1 = 0x27;
constexpr uint8_t kRegIrqFlags2 = 0x28;
constexpr uint8_t kRegPreambleMsb = 0x2C;
constexpr uint8_t kRegSyncConfig = 0x2E;
constexpr uint8_t kRegSyncValue1 = 0x2F;
constexpr uint8_t kRegPacketConfig1 = 0x37;
constexpr uint8_t kRegPayloadLength = 0x38;
constexpr uint8_t kRegFifoThresh = 0x3C;
constexpr uint8_t kRegPacketConfig2 = 0x3D;
constexpr uint8_t kRegTestPa1 = 0x5A;
constexpr uint8_t kRegTestPa2 = 0x5C;
constexpr uint8_t kRegTestDagc = 0x6F;

constexpr uint8_t kVersion = 0x24;
constexpr uint8_t kWrite = 0x80;

constexpr uint8_t kModeReady = 0x80;    // RegIrqFlags1
constexpr uint8_t kFifoOverrun = 0x10;  // RegIrqFlags2: writing 1 clears the FIFO
constexpr uint8_t kPacketSent = 0x08;
constexpr uint8_t kPayloadReady = 0x04;

constexpr uint32_t kModeTimeoutMs = 10;
constexpr uint32_t kOokChipRate = 9600;  // Sets the OOK peak threshold decay, not the data rate (continuous mode)

uint16_t divideRounded(uint32_t numerator, uint32_t denominator) {
    return static_cast<uint16_t>((numerator + denominator / 2) / denominator);
}

}  // namespace

bool rfm69RxBandwidth(uint32_t singleSideHz, bool ook, uint8_t &reg) {
    static constexpr uint8_t kMantissa[3] = {16, 20, 24};
    uint32_t best = 0;
    for (uint8_t m = 0; m < 3; ++m) {
        for (uint8_t e = 0; e < 8; ++e) {
            const uint32_t bandwidth = kRfm69CrystalHz / (kMantissa[m] * (1ul << (e + (ook ? 3 : 2))));
            if (bandwidth >= singleSideHz && (best == 0 || bandwidth < best)) {
                best = bandwidth;
                reg = static_cast<uint8_t>(0x40 | (m << 3) | e);  // DccFreq 010: 4 % of the bandwidth
            }
        }
    }
    return best != 0;
}

Result rfm69PowerLevel(int8_t dBm, bool highPower, uint8_t &paLevel, bool &boost) {
    boost = false;
    if (!highPower) {
        if (dBm < -18 || dBm > 13) {
            return kInvalidParameters;
        }
        paLevel = static_cast<uint8_t>(0x80 | (dBm + 18));  // PA0: -18 dBm + OutputPower
        return kSuccess;
    }
    if (dBm < -2 || dBm > 20) {
        return kInvalidParameters;
    }
    if (dBm <= 13) {
        paLevel = static_cast<uint8_t>(0x40 | (dBm + 18));  // PA1: -18 dBm + OutputPower
    } else if (dBm <= 17) {
        paLevel = static_cast<uint8_t>(0x60 | (dBm + 14));  // PA1 + PA2: -14 dBm + OutputPower
    } else {
        paLevel = static_cast<uint8_t>(0x60 | (dBm + 11));  // PA1 + PA2 with the boost: -11 dBm + OutputPower
        boost = true;
    }
    return kSuccess;
}

Rfm69::Rfm69(SpiTransport &spi, OutputPin *reset, bool highPower, int8_t powerDbm)
    : spi_(spi), reset_(reset), highPower_(highPower), powerDbm_(powerDbm) {}

Result Rfm69::init() {
    if (open_) {
        uninit();
    }
    Result ret = rfm69PowerLevel(powerDbm_, highPower_, paLevel_, boostWanted_);
    if (ret != kSuccess) {
        return ret;
    }
    ret = spi_.init();
    if (ret != kSuccess) {
        return ret;
    }
    open_ = true;
    boost_ = false;

    if (reset_) {  // Datasheet 7.2.2: RESET high for 100 us, then 5 ms before the chip is ready
        reset_->init(true);
        time_delay_us(100);
        reset_->write(false);
        time_delay_ms(5);
    }

    uint8_t version = 0;
    readRegister(kRegVersion, version);
    if (version != kVersion) {
        RF32_LOG_ERROR("RFM69 not found (version 0x%02X), check wiring", version);
        return kDeviceNotFound;
    }
    RF32_LOG_INFO("RFM69 found (version 0x%02X)", version);

    ret = setMode(Mode::Standby);
    const uint8_t settings[][2] = {
        {kRegPaLevel, paLevel_},
        {kRegOcp, 0x1A},           // Over current protection 95 mA (off only with the boost)
        {kRegLna, 0x08},           // 50 ohm input, gain set by the AGC
        {kRegDioMapping2, 0x07},   // CLKOUT off
        {kRegTestDagc, 0x30},      // Improved fading margin (datasheet recommendation)
        {kRegTestPa1, 0x55},       // Boost off
        {kRegTestPa2, 0x70},
    };
    for (const auto &setting : settings) {
        if (ret == kSuccess) {
            ret = writeRegister(setting[0], setting[1]);
        }
    }
    return ret;
}

void Rfm69::uninit() {
    if (!open_) {
        return;
    }
    setMode(Mode::Sleep);
    spi_.uninit();
    if (reset_) {
        reset_->uninit();  // Floating RESET: the chip's pull-down keeps it running
    }
    open_ = false;
}

Result Rfm69::configureOok(uint32_t frequencyHz, uint32_t singleSideBandwidthHz) {
    uint8_t bandwidth = 0;
    if (!rfm69RxBandwidth(singleSideBandwidthHz, true, bandwidth) || !rfm69FrequencyValid(frequencyHz)) {
        return kInvalidParameters;
    }
    Result ret = setMode(Mode::Standby);
    const uint16_t bitrate = divideRounded(kRfm69CrystalHz, kOokChipRate);
    const uint8_t settings[][2] = {
        {kRegDataModul, 0x68},  // Continuous mode without bit synchroniser, OOK, no shaping
        {kRegBitrateMsb, static_cast<uint8_t>(bitrate >> 8)},
        {kRegBitrateMsb + 1, static_cast<uint8_t>(bitrate & 0xFF)},
        {kRegFdevMsb, 0},
        {kRegFdevMsb + 1, 0},
        {kRegRxBw, bandwidth},
        {kRegAfcBw, bandwidth},
        {kRegOokPeak, 0x40},      // Peak threshold, 0.5 dB steps, decremented once per chip
        {kRegOokFix, 6},          // Threshold floor 6 dB
        {kRegDioMapping1, 0x00},  // DIO2 = data (continuous mode)
    };
    for (const auto &setting : settings) {
        if (ret == kSuccess) {
            ret = writeRegister(setting[0], setting[1]);
        }
    }
    maxLength_ = 0;
    return ret == kSuccess ? setFrequency(frequencyHz) : ret;
}

Result Rfm69::configurePacket(const protocols::PacketFormat &format, uint32_t frequencyHz) {
    if (format.crc || format.whitening) {
        return kNotSupported;
    }
    uint8_t bandwidth = 0;
    const uint32_t deviationWord = static_cast<uint32_t>((static_cast<uint64_t>(format.deviationHz) << 19) / kRfm69CrystalHz);
    if (format.baudRate < 1200 || format.baudRate > 300000 || deviationWord > 0x3FFF ||
        format.deviationHz + format.baudRate / 2 > 500000 || format.maxLength == 0 ||
        format.maxLength >= kRfm69FifoSize || format.maxLength > kMaxPacketSize ||
        !rfm69RxBandwidth(format.rxBandwidthHz / 2, false, bandwidth) || !rfm69FrequencyValid(frequencyHz)) {
        return kInvalidParameters;
    }
    Result ret = setMode(Mode::Standby);
    const uint16_t bitrate = divideRounded(kRfm69CrystalHz, format.baudRate);
    const uint8_t shaping = format.modulation == protocols::Modulation::Gfsk ? 0x02 : 0x00;  // Gaussian BT 0.5
    const uint8_t settings[][2] = {
        {kRegDataModul, shaping},  // Packet mode, FSK
        {kRegBitrateMsb, static_cast<uint8_t>(bitrate >> 8)},
        {kRegBitrateMsb + 1, static_cast<uint8_t>(bitrate & 0xFF)},
        {kRegFdevMsb, static_cast<uint8_t>(deviationWord >> 8)},
        {kRegFdevMsb + 1, static_cast<uint8_t>(deviationWord & 0xFF)},
        {kRegRxBw, bandwidth},
        {kRegAfcBw, bandwidth},
        {kRegPreambleMsb, 0},
        {kRegPreambleMsb + 1, format.preambleBytes},
        {kRegSyncConfig, 0x88},  // Sync word on, 2 bytes, no error allowed
        {kRegSyncValue1, static_cast<uint8_t>(format.syncWord >> 8)},
        {kRegSyncValue1 + 1, static_cast<uint8_t>(format.syncWord & 0xFF)},
        // Variable length; Manchester (DcFree 01) covers the length byte and the payload, like the CC1101
        {kRegPacketConfig1, static_cast<uint8_t>(0x80 | (format.manchester ? 0x20 : 0x00))},
        {kRegPayloadLength, format.maxLength},  // Longest packet accepted
        {kRegFifoThresh, 0x8F},                 // TX starts as soon as the FIFO is not empty
        {kRegPacketConfig2, 0x02},              // RX restarts on its own once the FIFO is read
        {kRegDioMapping1, 0x40},                // DIO0 = PayloadReady (not needed: the flags are polled)
    };
    for (const auto &setting : settings) {
        if (ret == kSuccess) {
            ret = writeRegister(setting[0], setting[1]);
        }
    }
    maxLength_ = format.maxLength;
    preambleBytes_ = format.preambleBytes;
    bitRate_ = format.baudRate;
    return ret == kSuccess ? setFrequency(frequencyHz) : ret;
}

Result Rfm69::setFrequency(uint32_t frequencyHz) {
    if (!rfm69FrequencyValid(frequencyHz)) {
        return kInvalidParameters;
    }
    const uint32_t word = rfm69FrequencyWord(frequencyHz);
    const uint8_t data[3] = {static_cast<uint8_t>(word >> 16), static_cast<uint8_t>(word >> 8),
                             static_cast<uint8_t>(word)};
    return writeBurst(kRegFrfMsb, data, sizeof(data));  // Applied on the next RX / TX entry
}

Result Rfm69::setBoost(bool on) {
    if (boost_ == on) {
        return kSuccess;
    }
    // Datasheet 3.3.7: +20 dBm needs these test registers in TX only, and the over current protection off
    Result ret = writeRegister(kRegTestPa1, on ? 0x5D : 0x55);
    if (ret == kSuccess) {
        ret = writeRegister(kRegTestPa2, on ? 0x7C : 0x70);
    }
    if (ret == kSuccess) {
        ret = writeRegister(kRegOcp, on ? 0x0F : 0x1A);
    }
    boost_ = on && ret == kSuccess;
    return ret;
}

Result Rfm69::setMode(Mode mode) {
    Result ret = setBoost(mode == Mode::Transmit && boostWanted_);
    if (ret != kSuccess) {
        return ret;
    }
    ret = writeRegister(kRegOpMode, static_cast<uint8_t>(static_cast<uint8_t>(mode) << 2));
    if (ret != kSuccess) {
        return ret;
    }
    mode_ = mode;
    if (mode == Mode::Sleep) {
        return kSuccess;  // ModeReady is not set in sleep
    }
    return waitFlag(kRegIrqFlags1, kModeReady, kModeTimeoutMs) ? kSuccess : kTimeout;
}

Result Rfm69::send(const uint8_t *payload, size_t size) {
    if (!payload || size == 0 || size > maxLength_) {
        return kInvalidParameters;
    }
    const Mode previous = mode_;
    Result ret = setMode(Mode::Standby);
    if (ret == kSuccess) {
        ret = writeRegister(kRegIrqFlags2, kFifoOverrun);  // Clears the FIFO
    }
    if (ret == kSuccess) {
        uint8_t data[kRfm69FifoSize];
        data[0] = static_cast<uint8_t>(size);
        memcpy(data + 1, payload, size);
        ret = writeBurst(kRegFifo, data, size + 1);
    }
    if (ret == kSuccess) {
        ret = setMode(Mode::Transmit);
    }
    if (ret == kSuccess) {
        // Preamble, sync word, length and payload, Manchester at most: two chips per bit
        const uint32_t chips = (preambleBytes_ + 2u + 1u + static_cast<uint32_t>(size)) * 16u;
        const uint32_t timeoutMs = chips * 1000u / (bitRate_ ? bitRate_ : 1u) + 50u;
        if (!waitFlag(kRegIrqFlags2, kPacketSent, timeoutMs)) {
            RF32_LOG_ERROR("RFM69 packet not sent");
            ret = kTimeout;
        }
    }
    const Result back = setMode(previous == Mode::Receive ? Mode::Receive : Mode::Standby);
    return ret != kSuccess ? ret : back;
}

Result Rfm69::receive(Packet &packet) {
    uint8_t flags = 0;
    Result ret = readRegister(kRegIrqFlags2, flags);
    if (ret != kSuccess) {
        return ret;
    }
    if ((flags & kPayloadReady) == 0) {
        return kNoData;
    }
    uint8_t rssi = 0;
    readRegister(kRegRssiValue, rssi);
    uint8_t length = 0;
    ret = readRegister(kRegFifo, length);
    if (ret != kSuccess) {
        return ret;
    }
    if (length == 0 || length > maxLength_ || length > kMaxPacketSize) {
        writeRegister(kRegIrqFlags2, kFifoOverrun);  // Drops the rest
        return kInvalidData;
    }
    ret = readBurst(kRegFifo, packet.data, length);
    if (ret != kSuccess) {
        return ret;
    }
    packet.length = length;
    packet.rssiDbm = static_cast<int16_t>(-static_cast<int16_t>(rssi) / 2);  // Last value, measured in RX
    packet.lqi = 0;
    return kSuccess;
}

// --- Low level: address byte (bit 7 = write), then the data. The FIFO address does not advance. ---

Result Rfm69::readRegister(uint8_t address, uint8_t &value) { return readBurst(address, &value, 1); }

Result Rfm69::writeRegister(uint8_t address, uint8_t value) { return writeBurst(address, &value, 1); }

Result Rfm69::writeBurst(uint8_t address, const uint8_t *data, size_t size) {
    if (size >= kRfm69FifoSize + 1) {
        return kInvalidParameters;
    }
    uint8_t buffer[kRfm69FifoSize + 1];
    buffer[0] = static_cast<uint8_t>(address | kWrite);
    memcpy(buffer + 1, data, size);
    Result ret = spi_.select();
    if (ret == kSuccess) {
        ret = spi_.transfer(buffer, size + 1);
        spi_.deselect();
    }
    return ret;
}

Result Rfm69::readBurst(uint8_t address, uint8_t *data, size_t size) {
    if (size >= kRfm69FifoSize + 1) {
        return kInvalidParameters;
    }
    uint8_t buffer[kRfm69FifoSize + 1] = {};
    buffer[0] = static_cast<uint8_t>(address & 0x7F);
    Result ret = spi_.select();
    if (ret == kSuccess) {
        ret = spi_.transfer(buffer, size + 1);
        spi_.deselect();
    }
    if (ret == kSuccess) {
        memcpy(data, buffer + 1, size);
    }
    return ret;
}

bool Rfm69::waitFlag(uint8_t address, uint8_t mask, uint32_t timeoutMs) {
    const uint32_t start = time_now_ms();
    while (true) {
        uint8_t value = 0;
        if (readRegister(address, value) == kSuccess && (value & mask) != 0) {
            return true;
        }
        if (time_now_ms() - start > timeoutMs) {
            return false;
        }
    }
}

}  // namespace radio
}  // namespace rf32
