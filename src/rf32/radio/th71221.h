#pragma once

#include <stdint.h>

#include "rf32/platform/gpio.h"
#include "rf32/radio/pulse_io_radio.h"

// Melexis TH71221: 300-930 MHz ASK/FSK transceiver with an integer-N PLL, configured through a
// 3-wire bus (SDEN, SCLK, SDTA: four 24-bit control words A, B, C, D). Used here in ASK: the
// modulation comes from the IN_DTA pin, the demodulated data goes out on OUT_DTA.

namespace rf32 {
namespace radio {

// One PLL setting: frequencyHz = n * crystalHz / r.
struct Th71221Divider {
    uint16_t r{0};
    uint32_t n{0};
    uint32_t frequencyHz{0};
};

// Picks R (4..1023) and N (64..131071) for targetHz. Among the settings within toleranceHz of the
// target, keeps the comparison frequency (crystalHz / R) closest to preferredStepHz, because the
// loop filter on the board is designed for it. If none is that close: the closest frequency.
Result th71221Divider(uint32_t crystalHz, uint32_t targetHz, uint32_t preferredStepHz, uint32_t toleranceHz,
                      Th71221Divider &divider);

class Th71221 {
public:
    enum class Mode : uint8_t { Standby = 0, Receive = 1, Transmit = 2, Idle = 3 };

    struct Words {
        uint32_t a{0}, b{0}, c{0}, d{0};
    };

    static constexpr uint32_t kIntermediateHz = 10700000;  // Ceramic IF filter; low-side LO in receive
    static constexpr uint32_t kDefaultCrystalHz = 8000000;

    // lockDetect (FS1/LD pin) is optional: without it, each mode change waits the start-up time.
    Th71221(OutputPin &sden, OutputPin &sclk, OutputPin &sdta, InputPin *lockDetect = nullptr,
            uint32_t crystalHz = kDefaultCrystalHz);

    // Pins as outputs, then standby.
    Result init();
    // Standby, then the pins are released (floating inputs).
    void uninit();
    Result receive(uint32_t frequencyHz) { return setMode(Mode::Receive, frequencyHz); }
    Result transmit(uint32_t frequencyHz) { return setMode(Mode::Transmit, frequencyHz); }
    Result standby() { return setMode(Mode::Standby, frequencyHz_); }

    // PLL locked (FS1/LD high). False without the lock detect pin.
    bool locked() const { return lockDetect_ && lockDetect_->read(); }

    // The four control words for a mode and a carrier frequency (both dividers are always set).
    static Result words(Mode mode, uint32_t crystalHz, uint32_t frequencyHz, Words &words);

private:
    Result setMode(Mode mode, uint32_t frequencyHz);
    void write(uint32_t word);

    OutputPin &sden_;
    OutputPin &sclk_;
    OutputPin &sdta_;
    InputPin *lockDetect_;
    uint32_t crystalHz_;
    uint32_t frequencyHz_{433920000};
};

// TH71221 as an OOK pulse radio: IN_DTA = TX data from the MCU, OUT_DTA = RX data to the MCU,
// both through `io`. Listens on one frequency; each transmission retunes to the protocol frequency.
class Th71221PulseRadio : public PulseIoRadio {
public:
    static constexpr uint32_t kDefaultRxFrequencyHz = 433920000;

    Th71221PulseRadio(Th71221 &chip, PulseIo &io, uint32_t rxFrequencyHz = kDefaultRxFrequencyHz)
        : PulseIoRadio(io), chip_(chip), rxFrequencyHz_(rxFrequencyHz) {}

    Result init() override;
    void uninit() override;
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override;

private:
    Result listen();

    Th71221 &chip_;
    uint32_t rxFrequencyHz_;
    bool ready_{false};
};

}  // namespace radio
}  // namespace rf32
