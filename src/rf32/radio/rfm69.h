#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"
#include "rf32/platform/gpio.h"
#include "rf32/platform/spi.h"
#include "rf32/protocols/protocol.h"
#include "rf32/radio/radio.h"

// HopeRF RFM69 modules (Semtech SX1231 / SX1231H): 290-1020 MHz FSK / GFSK / OOK transceiver.
// Datasheet: https://www.semtech.com/products/wireless-rf/fsk-transceivers/sx1231
//
// RFM69W / CW: PA0, up to +13 dBm. RFM69HW / HCW: PA1 + PA2, up to +20 dBm (highPower = true).
// A module is matched for one band (433 or 868/915 MHz): use the one of the protocols.
//
// Use it through Rfm69PacketRadio (FSK packets) or Rfm69PulseRadio (OOK pulses).

namespace rf32 {
namespace radio {

constexpr uint32_t kRfm69CrystalHz = 32000000;
constexpr size_t kRfm69FifoSize = 66;

constexpr bool rfm69FrequencyValid(uint32_t frequencyHz) {
    return frequencyHz >= 290000000u && frequencyHz <= 1020000000u;
}

// RegFrf value: frequency / Fstep, Fstep = 32 MHz / 2^19.
constexpr uint32_t rfm69FrequencyWord(uint32_t frequencyHz) {
    return static_cast<uint32_t>((static_cast<uint64_t>(frequencyHz) << 19) / kRfm69CrystalHz);
}

// RegRxBw / RegAfcBw value (DccFreq 4 % of the bandwidth) for the smallest single-side bandwidth
// >= singleSideHz. OOK halves every step. False when even the widest is too narrow.
bool rfm69RxBandwidth(uint32_t singleSideHz, bool ook, uint8_t &reg);

// RegPaLevel value and the +20 dBm boost for an output power. kInvalidParameters out of range:
// -18..+13 dBm (PA0), -2..+20 dBm (highPower: PA1, PA1 + PA2, then the boost above +17 dBm).
Result rfm69PowerLevel(int8_t dBm, bool highPower, uint8_t &paLevel, bool &boost);

class Rfm69 {
public:
    enum class Mode : uint8_t { Sleep = 0, Standby = 1, Synthesizer = 2, Transmit = 3, Receive = 4 };

    static constexpr int8_t kDefaultPowerDbm = 13;

    // reset: optional RESET pin (active high). highPower: RFM69HW / HCW.
    Rfm69(SpiTransport &spi, OutputPin *reset = nullptr, bool highPower = false,
          int8_t powerDbm = kDefaultPowerDbm);

    // Resets the chip, checks its version and writes the settings shared by both modes.
    Result init();
    // SLEEP, then the SPI transport is released. init() again to use it.
    void uninit();

    // OOK, continuous mode without bit synchroniser: DIO2 is the data pin, the MCU drives it in TX
    // and reads it in RX. singleSideBandwidthHz: up to 250 kHz.
    Result configureOok(uint32_t frequencyHz, uint32_t singleSideBandwidthHz);
    // Packet mode, variable length (length byte first). kNotSupported for a radio CRC or whitening:
    // the SX1231 CRC (CCITT) is not the CRC-16 of the CC1101, protocols that need one check it in software.
    Result configurePacket(const protocols::PacketFormat &format, uint32_t frequencyHz);

    Result setFrequency(uint32_t frequencyHz);
    Result setMode(Mode mode);
    Mode mode() const { return mode_; }

    // Packet mode. send() returns to the previous mode (receive or standby) afterwards.
    Result send(const uint8_t *payload, size_t size);
    // kNoData when no packet is waiting.
    Result receive(Packet &packet);

    Result readRegister(uint8_t address, uint8_t &value);
    Result writeRegister(uint8_t address, uint8_t value);

private:
    Result writeBurst(uint8_t address, const uint8_t *data, size_t size);
    Result readBurst(uint8_t address, uint8_t *data, size_t size);
    bool waitFlag(uint8_t address, uint8_t mask, uint32_t timeoutMs);
    Result setBoost(bool on);

    SpiTransport &spi_;
    OutputPin *reset_;
    bool highPower_;
    int8_t powerDbm_;
    bool open_{false};
    bool boostWanted_{false};  // Output power above +17 dBm
    bool boost_{false};        // Boost registers set (transmit only)
    uint8_t paLevel_{0};
    uint8_t maxLength_{0};
    uint8_t preambleBytes_{0};
    uint32_t bitRate_{0};  // Chips per second, for the send() timeout
    Mode mode_{Mode::Standby};
};

}  // namespace radio
}  // namespace rf32
