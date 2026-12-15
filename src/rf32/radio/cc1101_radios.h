#pragma once

#include "rf32/io/pulse_io.h"
#include "rf32/radio/cc1101.h"
#include "rf32/radio/radio.h"

namespace rf32 {
namespace radio {

// CC1101 as an OOK pulse radio (433 MHz remotes and sensors), asynchronous serial mode:
// GDO0 = TX data from the MCU, GDO2 = RX data to the MCU, both through `io`.
// Listens on one frequency; each transmission retunes to the protocol frequency, then comes back.
class Cc1101PulseRadio : public PulseRadio {
public:
    static constexpr uint32_t kDefaultRxFrequencyHz = 433670000;  // Between 433.42 and 433.92 MHz

    Cc1101PulseRadio(Cc1101 &chip, io::PulseIo &io, uint32_t rxFrequencyHz = kDefaultRxFrequencyHz,
                     const Cc1101Config &config = kCc1101Ook433);

    Result begin() override;
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;
    bool readPulse(Pulse &pulse) override;

private:
    Result listen();

    Cc1101 &chip_;
    io::PulseIo &io_;
    uint32_t rxFrequencyHz_;
    const Cc1101Config &config_;
    io::PulseMerger merger_;
    bool ready_{false};
};

// CC1101 as a packet radio (868 MHz FSK heaters).
class Cc1101PacketRadio : public PacketRadio {
public:
    explicit Cc1101PacketRadio(Cc1101 &chip) : chip_(chip) {}

    Result begin(const protocols::PacketProtocol &protocol) override;
    Result send(const uint8_t *data, size_t size) override;
    Result receive(Packet &packet) override;

private:
    Cc1101 &chip_;
    bool ready_{false};
};

// Plain 433 MHz modules without SPI (FS1000A transmitter, RXB6 / SRX882 receiver):
// fixed frequency, only the data pins.
class GpioPulseRadio : public PulseRadio {
public:
    explicit GpioPulseRadio(io::PulseIo &io) : io_(io) {}

    Result begin() override;
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;
    bool readPulse(Pulse &pulse) override;

private:
    io::PulseIo &io_;
    io::PulseMerger merger_;
};

}  // namespace radio
}  // namespace rf32
