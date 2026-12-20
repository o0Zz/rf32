#include <vector>

#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/sauter.h"
#include "rf32/radio/rfm69_radios.h"
#include "test_common.h"

using namespace rf32;
using radio::Rfm69;

namespace test {

namespace {

constexpr uint8_t kRegOpMode = 0x01;
constexpr uint8_t kRegIrqFlags1 = 0x27;
constexpr uint8_t kRegIrqFlags2 = 0x28;

// SX1231 register file behind the SPI: mode changes are ready at once, a packet written in TX is
// sent at once, a packet put in rxPacket is waiting in the FIFO.
class FakeSx1231 : public SpiTransport {
public:
    FakeSx1231() { reg[0x10] = 0x24; }

    Result init() override {
        open = true;
        return kSuccess;
    }
    void uninit() override { open = false; }
    Result select() override { return kSuccess; }
    void deselect() override {}
    bool misoHigh() override { return false; }

    Result transfer(uint8_t *buffer, size_t size) override {
        const bool write = (buffer[0] & 0x80) != 0;
        uint8_t address = buffer[0] & 0x7F;
        for (size_t i = 1; i < size; ++i) {
            if (write) {
                writeRegister(address, buffer[i]);
            } else {
                buffer[i] = readRegister(address);
            }
            if (address != 0x00) {
                ++address;  // The FIFO address does not advance
            }
        }
        return kSuccess;
    }

    uint8_t mode() const { return (reg[kRegOpMode] >> 2) & 7; }

    uint8_t reg[0x80]{};
    std::vector<uint8_t> fifo;
    std::vector<std::vector<uint8_t>> sent;  // FIFO contents of each transmission
    std::vector<uint8_t> rxPacket;           // Length byte + payload
    bool open{false};

private:
    void writeRegister(uint8_t address, uint8_t value) {
        if (address == 0x00) {
            fifo.push_back(value);
            return;
        }
        if (address == kRegIrqFlags2) {
            if (value & 0x10) {
                fifo.clear();
            }
            return;
        }
        reg[address] = value;
        if (address == kRegOpMode && mode() == 3 && !fifo.empty()) {
            sent.push_back(fifo);
            fifo.clear();
        }
    }

    uint8_t readRegister(uint8_t address) {
        if (address == 0x00) {
            if (rxPacket.empty()) {
                return 0;
            }
            const uint8_t value = rxPacket.front();
            rxPacket.erase(rxPacket.begin());
            return value;
        }
        if (address == kRegIrqFlags1) {
            return 0x80;  // ModeReady
        }
        if (address == kRegIrqFlags2) {
            return static_cast<uint8_t>((mode() == 3 ? 0x08 : 0) | (!rxPacket.empty() ? 0x04 : 0));
        }
        return reg[address];
    }
};

// One pin for TX and RX (DIO2): records its direction and the transmitted pulses.
class SharedDataPin : public PulseIo {
public:
    Result init() override { return kSuccess; }
    void uninit() override { released = true; }
    void setTx(bool level) override {
        if (level && output) {
            ++highs;
        }
    }
    void setCapture(bool enabled) override { output = !enabled; }
    bool readPulse(Pulse &) override { return false; }

    bool output{false};
    bool released{false};
    int highs{0};
};

uint32_t frequency(const FakeSx1231 &chip) {
    return (static_cast<uint32_t>(chip.reg[0x07]) << 16) | (chip.reg[0x08] << 8) | chip.reg[0x09];
}

void testCalculations() {
    uint8_t reg = 0;
    check(radio::rfm69RxBandwidth(100000, false, reg) && reg == 0x4A, "rfm69 bandwidth", "FSK 100 kHz: mant 20, exp 2");
    check(radio::rfm69RxBandwidth(250000, true, reg) && reg == 0x40, "rfm69 bandwidth", "OOK 250 kHz: widest");
    check(!radio::rfm69RxBandwidth(300000, true, reg), "rfm69 bandwidth", "OOK above 250 kHz");
    check(radio::rfm69RxBandwidth(90000, false, reg) && reg == 0x4A, "rfm69 bandwidth", "rounded up");

    uint8_t pa = 0;
    bool boost = true;
    check(radio::rfm69PowerLevel(13, false, pa, boost) == kSuccess && pa == 0x9F && !boost, "rfm69 power", "PA0 +13 dBm");
    check(radio::rfm69PowerLevel(14, false, pa, boost) == kInvalidParameters, "rfm69 power", "W: +14 dBm refused");
    check(radio::rfm69PowerLevel(10, true, pa, boost) == kSuccess && pa == 0x5C && !boost, "rfm69 power", "HW: PA1 +10 dBm");
    check(radio::rfm69PowerLevel(17, true, pa, boost) == kSuccess && pa == 0x7F && !boost, "rfm69 power", "HW: PA1+PA2 +17 dBm");
    check(radio::rfm69PowerLevel(20, true, pa, boost) == kSuccess && pa == 0x7F && boost, "rfm69 power", "HW: boost +20 dBm");

    check(radio::rfm69FrequencyWord(868000000) == 0xD90000, "rfm69 frequency", "868 MHz");
    check(radio::rfm69FrequencyWord(433920000) == 0x6C7AE1, "rfm69 frequency", "433.92 MHz");
}

void testPacketRadio() {
    FakeSx1231 spi;
    Rfm69 chip(spi, nullptr, true, 20);
    radio::Rfm69PacketRadio packetRadio(chip);
    protocols::Sauter sauter;

    check(packetRadio.init(sauter) == kSuccess && spi.open && spi.mode() == 4, "rfm69 packet radio", "listening");
    check(spi.reg[0x02] == 0x00 && spi.reg[0x03] == 0x0D && spi.reg[0x04] == 0x05, "rfm69 packet radio",
          "sauter: FSK, 9600 baud");
    check(spi.reg[0x05] == 0x01 && spi.reg[0x06] == 0xD2, "rfm69 packet radio", "sauter: 28.5 kHz deviation");
    check(spi.reg[0x19] == 0x4A && spi.reg[0x2D] == 24, "rfm69 packet radio", "sauter: 100 kHz single side, 24 preamble bytes");
    check(spi.reg[0x2E] == 0x88 && spi.reg[0x2F] == 0x50 && spi.reg[0x30] == 0x56, "rfm69 packet radio", "sauter: sync 0x5056");
    check(spi.reg[0x37] == 0xA0 && spi.reg[0x38] == 40, "rfm69 packet radio", "sauter: variable length, Manchester");
    check(frequency(spi) == radio::rfm69FrequencyWord(sauter.frequencyHz()), "rfm69 packet radio", "sauter: 868.25 MHz");
    check(spi.reg[0x11] == 0x7F && spi.reg[0x5A] == 0x55, "rfm69 packet radio", "+20 dBm, boost off in RX");

    const uint8_t payload[3] = {0x11, 0x22, 0x33};
    check(packetRadio.send(payload, sizeof(payload)) == kSuccess && spi.sent.size() == 1 &&
              spi.sent[0] == std::vector<uint8_t>({3, 0x11, 0x22, 0x33}),
          "rfm69 send", "length byte, then the payload");
    check(spi.mode() == 4 && spi.reg[0x5A] == 0x55 && spi.reg[0x13] == 0x1A, "rfm69 send",
          "back to RX, boost off again");

    radio::Packet packet;
    check(packetRadio.receive(packet) == kNoData, "rfm69 receive", "nothing waiting");
    spi.rxPacket = {2, 0xAB, 0xCD};
    spi.reg[0x24] = 120;
    check(packetRadio.receive(packet) == kSuccess && packet.length == 2 && packet.data[0] == 0xAB &&
              packet.data[1] == 0xCD && packet.rssiDbm == -60,
          "rfm69 receive", "payload and RSSI");
    spi.rxPacket = {50, 1, 2};
    check(packetRadio.receive(packet) == kInvalidData, "rfm69 receive", "too long: dropped");

    packetRadio.uninit();
    check(spi.mode() == 0 && !spi.open, "rfm69 packet radio", "uninit: sleep, SPI released");
    check(packetRadio.send(payload, sizeof(payload)) == kInvalidState, "rfm69 packet radio", "uninit: no send");

    FakeSx1231 absent;
    absent.reg[0x10] = 0x00;
    Rfm69 missing(absent);
    check(missing.init() == kDeviceNotFound, "rfm69 init", "wrong version: not found");

    protocols::PacketFormat crc = sauter.format();
    crc.crc = true;
    check(chip.init() == kSuccess && chip.configurePacket(crc, 868000000) == kNotSupported, "rfm69 packet radio",
          "radio CRC refused");
}

void testPulseRadio() {
    FakeSx1231 spi;
    Rfm69 chip(spi);
    SharedDataPin dio2;
    radio::Rfm69PulseRadio pulseRadio(chip, dio2);
    protocols::ChaconDio dio;

    check(pulseRadio.init() == kSuccess && spi.mode() == 4 && !dio2.output, "rfm69 pulse radio", "listening, DIO2 input");
    check(spi.reg[0x02] == 0x68 && spi.reg[0x19] == 0x40, "rfm69 pulse radio", "OOK continuous, 250 kHz");
    check(frequency(spi) == radio::rfm69FrequencyWord(433670000), "rfm69 pulse radio", "433.67 MHz");

    check(pulseRadio.transmit(dio, protocols::ChaconDio::message(0xC33C12, 3, true)) == kSuccess && dio2.highs > 0,
          "rfm69 pulse radio", "pulses played on DIO2");
    check(spi.mode() == 4 && !dio2.output && frequency(spi) == radio::rfm69FrequencyWord(433670000),
          "rfm69 pulse radio", "back to RX on 433.67 MHz, DIO2 input");

    pulseRadio.uninit();
    check(spi.mode() == 0 && dio2.released, "rfm69 pulse radio", "uninit: sleep, pin released");
}

}  // namespace

void runRfm69Tests() {
    testCalculations();
    testPacketRadio();
    testPulseRadio();
}

}  // namespace test
