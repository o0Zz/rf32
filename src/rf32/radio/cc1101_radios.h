#pragma once

#include "rf32/radio/cc1101.h"
#include "rf32/radio/pulse_io_radio.h"

namespace rf32 {
namespace radio {

// CC1101 as an OOK pulse radio (433 MHz remotes and sensors), asynchronous serial mode:
// GDO0 = TX data from the MCU, GDO2 = RX data to the MCU, both through `io`.
// Listens on one frequency; each transmission retunes to the protocol frequency, then comes back.
class Cc1101PulseRadio : public PulseIoRadio {
public:
    static constexpr uint32_t kDefaultRxFrequencyHz = 433670000;  // Between 433.42 and 433.92 MHz

    Cc1101PulseRadio(Cc1101 &chip, PulseIo &io, uint32_t rxFrequencyHz = kDefaultRxFrequencyHz,
                     const Cc1101Config &config = kCc1101Ook433);

    Result init() override;
    void uninit() override;
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;

private:
    Result listen();

    Cc1101 &chip_;
    uint32_t rxFrequencyHz_;
    const Cc1101Config &config_;
    bool ready_{false};
};

// CC1101 as a packet radio (868 MHz FSK heaters). The registers are computed from the protocol:
// format() and frequencyHz().
class Cc1101PacketRadio : public PacketRadio {
public:
    static constexpr uint8_t kDefaultPaValue = 0x26;  // Same output power as the original Sauter remote

    // paValue: PATABLE byte, depends on the band (PATABLE settings in the CC1101 datasheet).
    explicit Cc1101PacketRadio(Cc1101 &chip, uint8_t paValue = kDefaultPaValue) : chip_(chip), paValue_(paValue) {}

    Result init(const protocols::PacketProtocol &protocol) override;
    void uninit() override;
    Result send(const uint8_t *data, size_t size) override;
    Result receive(Packet &packet) override;

private:
    Cc1101 &chip_;
    uint8_t paValue_;
    bool ready_{false};
};

}  // namespace radio
}  // namespace rf32
