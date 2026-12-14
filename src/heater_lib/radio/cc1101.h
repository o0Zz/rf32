#pragma once

#include "heater_lib/result.h"
#include "heater_lib/transport/spi_transport.h"

// TI CC1101 sub-GHz transceiver driver.
// Datasheet: https://www.ti.com/lit/ds/symlink/cc1101.pdf
// Errata:    https://www.ti.com/lit/er/swrz020e/swrz020e.pdf

namespace heater_lib {
namespace radio {

constexpr size_t kCc1101ConfigRegisterCount = 0x29;  // IOCFG2 (0x00) .. RCCTRL0 (0x28)
constexpr size_t kCc1101FifoSize = 64;
constexpr size_t kCc1101MaxPayload = kCc1101FifoSize - 1;  // 1 byte for the length field

struct Cc1101Config {
    uint8_t registers[kCc1101ConfigRegisterCount];
    uint8_t paTable;  // PATABLE[0], output power
};

struct Cc1101Packet {
    uint8_t data[kCc1101MaxPayload]{};
    uint8_t length{0};
    int16_t rssiDbm{0};
    uint8_t lqi{0};
};

class Cc1101 {
public:
    explicit Cc1101(transport::SpiTransport &spi);

    Result init(const Cc1101Config &config);

    // Variable packet length mode (PKTCTRL0.LENGTH_CONFIG=1): the length byte is added by this call.
    // The radio returns to RX afterwards if it was listening.
    Result send(const uint8_t *payload, size_t size);

    Result startReceive();
    Result stopReceive();
    bool isReceiving() const { return receiving_; }

    // Returns kNoData when no complete packet is waiting.
    Result receive(Cc1101Packet &packet);

    Result powerDown();

private:
    Result strobe(uint8_t command);
    Result writeRegister(uint8_t address, uint8_t value);
    Result writeBurst(uint8_t address, const uint8_t *data, size_t size);
    Result readRegister(uint8_t address, uint8_t &value);
    Result readStatus(uint8_t address, uint8_t &value);
    Result readBurst(uint8_t address, uint8_t *data, size_t size);
    Result readStatusStable(uint8_t address, uint8_t &value);
    uint8_t marcState();
    bool waitForState(uint8_t state, uint32_t timeoutMs);
    void enterIdle();

    transport::SpiTransport &spi_;
    bool receiving_{false};
};

}  // namespace radio
}  // namespace heater_lib
