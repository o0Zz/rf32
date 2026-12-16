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

    Result begin() override;
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;

private:
    Result listen();

    Cc1101 &chip_;
    uint32_t rxFrequencyHz_;
    const Cc1101Config &config_;
    bool ready_{false};
};

// CC1101 as a packet radio (868 MHz FSK heaters). The register set comes from
// cc1101ConfigFor(protocol id), or from `config` for a protocol of your own. The frequency comes
// from protocol.frequencyHz(), whatever the FREQ registers of the set hold.
class Cc1101PacketRadio : public PacketRadio {
public:
    explicit Cc1101PacketRadio(Cc1101 &chip, const Cc1101Config *config = nullptr) : chip_(chip), config_(config) {}

    Result begin(const protocols::PacketProtocol &protocol) override;
    Result send(const uint8_t *data, size_t size) override;
    Result receive(Packet &packet) override;

private:
    Cc1101 &chip_;
    const Cc1101Config *config_;
    bool ready_{false};
};

}  // namespace radio
}  // namespace rf32
