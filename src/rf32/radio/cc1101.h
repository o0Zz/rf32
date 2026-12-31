#pragma once

#include "rf32/core/result.h"
#include "rf32/radio/cc1101_config.h"
#include "rf32/radio/radio.h"
#include "rf32/platform/spi.h"

// TI CC1101 sub-GHz transceiver: low-level chip driver.
// Datasheet: https://www.ti.com/lit/ds/symlink/cc1101.pdf
// Errata:    https://www.ti.com/lit/er/swrz020e/swrz020e.pdf
//
// Use it through Cc1101PacketRadio (FSK packets) or Cc1101PulseRadio (OOK pulses).

namespace rf32 {
namespace radio {

constexpr size_t kCc1101FifoSize = 64;

class Cc1101 {
public:
    explicit Cc1101(SpiTransport &spi);

    // Resets the chip, writes the configuration and checks it was applied.
    Result init(const Cc1101Config &config);
    // Puts the chip in SLEEP and releases the SPI transport. init() again to use it.
    void uninit();

    // Carrier frequency, written while idle. Calibrated on the next RX/TX (MCSM0.FS_AUTOCAL).
    Result setFrequency(uint32_t frequencyHz);

    // --- Packet mode ---
    // The configuration must use variable length (PKTCTRL0.LENGTH_CONFIG=1) and
    // MCSM1 RXOFF_MODE = TXOFF_MODE = IDLE: the driver detects the end of a packet by the IDLE state.
    // The length byte is added by this call. The radio returns to RX afterwards if it was listening.
    Result send(const uint8_t *payload, size_t size);
    // kNoData when no complete packet is waiting.
    Result receive(Packet &packet);

    // --- Both modes ---
    Result startReceive();
    Result stopReceive();
    bool isReceiving() const { return receiving_; }

    // Asynchronous serial mode: enters TX, the MCU then drives the data on GDO0.
    Result startTransmit();
    Result idle();

    // Diagnostics: signal strength now (valid in RX) and the main radio state (MARCSTATE, 0x0D = RX).
    Result readRssi(int16_t &dbm);
    // Carrier offset the demodulator measured on the last packet (FREQEST), in Hz.
    Result readFrequencyOffset(int32_t &hz);
    uint8_t state() { return marcState(); }

    // SLEEP state. The chip loses PATABLE[1..7] (OOK "on" power) while asleep: call wakeUp().
    Result powerDown();
    // Leaves SLEEP and restores the PA table written by init(). The radio is then idle.
    Result wakeUp();

private:
    Result select();  // CSn low, then waits for CHIP_RDYn
    Result strobe(uint8_t command);
    Result writeBurst(uint8_t address, const uint8_t *data, size_t size);
    Result readRegister(uint8_t address, uint8_t &value);
    Result readStatus(uint8_t address, uint8_t &value);
    Result readBurst(uint8_t address, uint8_t *data, size_t size);
    Result readStatusStable(uint8_t address, uint8_t &value);
    uint8_t marcState();
    bool waitForState(uint8_t state, uint32_t timeoutMs);
    void enterIdle();

    SpiTransport &spi_;
    bool open_{false};
    bool receiving_{false};
    uint8_t paTable_[8]{};
    uint8_t paTableSize_{0};
};

}  // namespace radio
}  // namespace rf32
