#pragma once

#include "rf32/radio/pulse_io_radio.h"
#include "rf32/radio/rfm69.h"

namespace rf32 {
namespace radio {

// RFM69 as an OOK pulse radio (433 MHz remotes and sensors), continuous mode: DIO2 carries the TX
// data from the MCU and the RX data to the MCU. Wire DIO2 to one MCU pin and give the PulseIo the
// same pin for TX and RX: it is an input while listening, an output while transmitting.
// Listens on one frequency; each transmission retunes to the protocol frequency, then comes back.
class Rfm69PulseRadio : public PulseIoRadio {
public:
    static constexpr uint32_t kDefaultRxFrequencyHz = 433670000;  // Between 433.42 and 433.92 MHz
    static constexpr uint32_t kDefaultBandwidthHz = 250000;       // Single side: the widest in OOK

    Rfm69PulseRadio(Rfm69 &chip, PulseIo &io, uint32_t rxFrequencyHz = kDefaultRxFrequencyHz,
                    uint32_t singleSideBandwidthHz = kDefaultBandwidthHz)
        : PulseIoRadio(io), chip_(chip), rxFrequencyHz_(rxFrequencyHz), bandwidthHz_(singleSideBandwidthHz) {}

    Result init() override;
    void uninit() override;
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;

private:
    Result listen();

    Rfm69 &chip_;
    uint32_t rxFrequencyHz_;
    uint32_t bandwidthHz_;
    bool ready_{false};
};

// RFM69 as a packet radio (868 MHz FSK heaters). The registers are computed from the protocol:
// format() and frequencyHz().
class Rfm69PacketRadio : public PacketRadio {
public:
    explicit Rfm69PacketRadio(Rfm69 &chip) : chip_(chip) {}

    Result init(const protocols::PacketProtocol &protocol) override;
    void uninit() override;
    Result send(const uint8_t *data, size_t size) override;
    Result receive(Packet &packet) override;

private:
    Rfm69 &chip_;
    bool ready_{false};
};

}  // namespace radio
}  // namespace rf32
