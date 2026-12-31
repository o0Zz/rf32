// Cc1101 chip driver against a fake CC1101 on SPI (status registers, strobes, RX FIFO).

#include <vector>

#include "rf32/radio/cc1101.h"
#include "rf32/protocols/sauter.h"
#include "rf32/radio/cc1101_config.h"
#include "rf32/radio/cc1101_radios.h"
#include "test_common.h"

using namespace rf32;

namespace test {

namespace {

constexpr uint8_t kIdle = 0x01;
constexpr uint8_t kRx = 0x0D;
constexpr uint8_t kSleep = 0x00;

class FakeCc1101 : public SpiTransport {
public:
    Result init() override {
        open = true;
        return kSuccess;
    }
    void uninit() override { open = false; }
    Result select() override { return kSuccess; }
    void deselect() override {}
    bool misoHigh() override { return false; }

    Result transfer(uint8_t *buffer, size_t size) override {
        const uint8_t address = buffer[0] & 0x3F;
        const bool read = (buffer[0] & 0x80) != 0;
        const bool burst = (buffer[0] & 0x40) != 0;
        if (size == 1 && address >= 0x30 && address <= 0x3D) {
            strobe(address);
        } else if (read && burst && address >= 0x30 && address <= 0x3D) {
            buffer[1] = status(address);
        } else if (address == 0x3F && read) {
            for (size_t i = 1; i < size; ++i) {
                buffer[i] = 0;
                if (visible && !rxFifo.empty()) {
                    buffer[i] = rxFifo.front();
                    rxFifo.erase(rxFifo.begin());
                    --visible;
                }
            }
        } else if (address == 0x3F) {
            ++txPackets;
        } else if (address == 0x3E && !read) {
            paTable.assign(buffer + 1, buffer + size);
        } else if (address < sizeof(registers)) {
            for (size_t i = 1; i < size && address + i - 1 < sizeof(registers); ++i) {
                uint8_t &reg = registers[address + i - 1];
                if (read) {
                    buffer[i] = reg;
                } else {
                    reg = buffer[i];
                }
            }
        }
        return kSuccess;
    }

    // Packet in progress: `received` bytes in the FIFO, the rest arrives later.
    void receiving(const std::vector<uint8_t> &packet, size_t received) {
        rxFifo = packet;
        visible = received;
        state = kRx;
    }
    void complete() {
        visible = rxFifo.size();
        state = kIdle;  // RXOFF_MODE = IDLE
    }

    std::vector<uint8_t> rxFifo;
    size_t visible{0};
    uint8_t state{kIdle};
    bool open{false};
    bool completeOnStateRead{false};  // The last byte lands right before MARCSTATE is read
    int rxFlushes{0};
    int txPackets{0};
    std::vector<uint8_t> paTable;
    uint8_t registers[radio::kCc1101ConfigRegisterCount]{};

private:
    void strobe(uint8_t command) {
        switch (command) {
            case 0x34: state = kRx; break;    // SRX
            case 0x35: state = kIdle; break;  // STX: packet sent at once, back to IDLE
            case 0x36: state = kIdle; break;  // SIDLE
            case 0x39: state = kSleep; break;  // SPWD
            case 0x3A: rxFifo.clear(); visible = 0; ++rxFlushes; break;  // SFRX
            default: break;
        }
    }
    uint8_t status(uint8_t address) {
        if (address == 0x35) {  // MARCSTATE
            if (completeOnStateRead) {
                completeOnStateRead = false;
                complete();
            }
            return state;
        }
        if (address == 0x3B) {  // RXBYTES
            return static_cast<uint8_t>(visible);
        }
        if (address == 0x31) {  // VERSION
            return 0x14;
        }
        return 0;
    }
};

std::vector<uint8_t> packet(uint8_t length) {
    std::vector<uint8_t> data(1, length);
    for (uint8_t i = 0; i < length; ++i) {
        data.push_back(static_cast<uint8_t>(i + 1));
    }
    data.push_back(0x40);  // RSSI
    data.push_back(0x80);  // LQI | CRC OK
    return data;
}

void testReceive() {
    FakeCc1101 spi;
    radio::Cc1101 chip(spi);
    check(chip.startReceive() == kSuccess, "cc1101 receive", "start");

    // Packet in progress: nothing to read, nothing flushed
    spi.receiving(packet(25), 10);
    radio::Packet p;
    const int flushes = spi.rxFlushes;
    check(chip.receive(p) == kNoData && spi.rxFlushes == flushes, "cc1101 receive", "partial packet kept");

    // The last byte arrives between two status reads
    spi.completeOnStateRead = true;
    check(chip.receive(p) == kSuccess && p.length == 25 && p.data[0] == 1 && p.data[24] == 25, "cc1101 receive",
          "packet completing during the poll");
    check(spi.state == kRx, "cc1101 receive", "listening again");
}

void testSendKeepsPendingPacket() {
    FakeCc1101 spi;
    radio::Cc1101 chip(spi);
    chip.startReceive();
    spi.receiving(packet(12), 0);
    spi.complete();  // Received, not polled yet

    const uint8_t payload[3] = {1, 2, 3};
    check(chip.send(payload, sizeof(payload)) == kSuccess && spi.txPackets == 1, "cc1101 send", "sent");
    radio::Packet p;
    check(chip.receive(p) == kSuccess && p.length == 12, "cc1101 send", "pending packet not lost");
    check(spi.state == kRx, "cc1101 send", "listening again");

    // No pending packet: back to RX right after the transmission
    check(chip.send(payload, sizeof(payload)) == kSuccess && spi.state == kRx, "cc1101 send", "back to RX");
}

void testWakeUpRestoresPaTable() {
    FakeCc1101 spi;
    radio::Cc1101 chip(spi);
    check(chip.wakeUp() == kInvalidState, "cc1101 wake up", "before init");
    chip.init(radio::kCc1101Ook433);  // Fails the register readback (fake chip), PA table already written
    if (spi.paTable.size() != 2) {
        check(false, "cc1101 wake up", "init wrote no PA table");
        return;
    }
    check(spi.paTable.size() == 2 && spi.paTable[1] == radio::kCc1101Ook433.paTable[1], "cc1101 wake up", "init");
    chip.powerDown();
    spi.paTable.resize(1);  // SLEEP keeps only PATABLE[0]
    check(chip.wakeUp() == kSuccess && spi.paTable.size() == 2 && spi.paTable[1] == radio::kCc1101Ook433.paTable[1],
          "cc1101 wake up", "PA table restored");
}

}  // namespace

// Sauter heaters: CC1101 registers 0x00..0x28 captured on the SPI bus of the original remote.
// 868.25 MHz in the capture (the protocol uses the measured 868.38 MHz), 2-FSK, 28.5 kHz deviation, 9.6 kBaud, Manchester, sync word 0x5056,
// variable packet length, no hardware CRC, 24 bytes preamble.
const radio::Cc1101Config kSauterCapture = {
    {
        0x29,  // 0x00 IOCFG2
        0x2E,  // 0x01 IOCFG1   high-Z while CSn is high (shared MISO)
        0x06,  // 0x02 IOCFG0   GDO0 asserts on sync word, de-asserts at end of packet
        0x0F,  // 0x03 FIFOTHR
        0x50,  // 0x04 SYNC1
        0x56,  // 0x05 SYNC0
        0x28,  // 0x06 PKTLEN   max 40 bytes
        0x40,  // 0x07 PKTCTRL1 PQT=2, no status append, no address check
        0x01,  // 0x08 PKTCTRL0 variable length, CRC off, whitening off
        0x00,  // 0x09 ADDR
        0x00,  // 0x0A CHANNR
        0x06,  // 0x0B FSCTRL1
        0x00,  // 0x0C FSCTRL0
        0x21,  // 0x0D FREQ2
        0x64,  // 0x0E FREQ1
        0xF2,  // 0x0F FREQ0    868.25 MHz
        0x88,  // 0x10 MDMCFG4
        0x83,  // 0x11 MDMCFG3  9.6 kBaud
        0x09,  // 0x12 MDMCFG2  2-FSK, Manchester, 15/16 sync bits
        0x72,  // 0x13 MDMCFG1  24 bytes preamble
        0xF8,  // 0x14 MDMCFG0
        0x41,  // 0x15 DEVIATN  28.5 kHz
        0x07,  // 0x16 MCSM2
        0x00,  // 0x17 MCSM1    IDLE after RX and TX
        0x18,  // 0x18 MCSM0    auto calibrate IDLE -> RX/TX
        0x36,  // 0x19 FOCCFG
        0x6C,  // 0x1A BSCFG
        0x03,  // 0x1B AGCCTRL2
        0x40,  // 0x1C AGCCTRL1
        0x91,  // 0x1D AGCCTRL0
        0x00,  // 0x1E WOREVT1
        0x00,  // 0x1F WOREVT0
        0x00,  // 0x20 WORCTRL
        0x56,  // 0x21 FREND1
        0x10,  // 0x22 FREND0
        0xE9,  // 0x23 FSCAL3
        0x2A,  // 0x24 FSCAL2
        0x00,  // 0x25 FSCAL1
        0x1F,  // 0x26 FSCAL0
        0x00,  // 0x27 RCCTRL1
        0x00,  // 0x28 RCCTRL0
    },
    {0x26},  // PATABLE[0], same output power as the original remote
    1,
};

bool computed(const protocols::PacketFormat &format, uint32_t frequencyHz, radio::Cc1101Config &config) {
    return radio::cc1101PacketConfig(format, frequencyHz, 0x26, config) == kSuccess;
}

// Registers computed from the protocol description == registers captured on the original remote
void testSauterRegisters() {
    FakeCc1101 spi;
    radio::Cc1101 chip(spi);
    radio::Cc1101PacketRadio packetRadio(chip);
    protocols::Sauter sauter;
    check(packetRadio.init(sauter) == kSuccess && spi.state == kRx && spi.open, "cc1101 packet radio", "listening");
    const uint32_t freq = radio::cc1101FrequencyWord(sauter.frequencyHz());
    check(spi.registers[0x0D] == (freq >> 16) && spi.registers[0x0E] == ((freq >> 8) & 0xFF) &&
              spi.registers[0x0F] == (freq & 0xFF),
          "cc1101 packet radio", "sauter: frequency of the protocol");
    for (size_t i = 0; i < radio::kCc1101ConfigRegisterCount; ++i) {
        if (i >= 0x0D && i <= 0x0F) {
            continue;  // FREQ2..FREQ0: measured on a real remote, checked above
        }
        if (spi.registers[i] != kSauterCapture.registers[i]) {
            printf("     register 0x%02X: 0x%02X, captured 0x%02X\n", static_cast<unsigned>(i), spi.registers[i],
                   kSauterCapture.registers[i]);
            check(false, "cc1101 packet radio", "sauter: same registers as the original remote");
        }
    }
    check(spi.paTable.size() == 1 && spi.paTable[0] == kSauterCapture.paTable[0], "cc1101 packet radio",
          "sauter: same power as the original remote");

    packetRadio.uninit();
    check(spi.state == kSleep && !spi.open, "cc1101 packet radio", "uninit: chip asleep, SPI released");
    check(packetRadio.send(kSauterCapture.paTable, 1) == kInvalidState, "cc1101 packet radio", "uninit: no send");
    check(packetRadio.init(sauter) == kSuccess && spi.state == kRx && spi.open, "cc1101 packet radio",
          "init again after uninit");
}

// Other formats. Expected values: TI SmartRF Studio presets and datasheet formulas, 26 MHz crystal.
void testPacketFormats() {
    protocols::PacketFormat format = protocols::Sauter().format();
    radio::Cc1101Config config;

    format.modulation = protocols::Modulation::Gfsk;
    format.baudRate = 38400;
    format.deviationHz = 20600;
    format.rxBandwidthHz = 100000;
    format.preambleBytes = 4;
    format.syncWord = 0xD391;
    format.manchester = false;
    format.whitening = true;
    format.crc = true;
    format.maxLength = 61;
    check(computed(format, 868300000, config), "cc1101 format", "38.4 kBaud GFSK");
    const uint8_t *r = config.registers;
    check(r[0x10] == 0xCA && r[0x11] == 0x83, "cc1101 format", "38.4 kBaud, 101 kHz");
    check(r[0x15] == 0x35, "cc1101 format", "20.6 kHz deviation");
    check(r[0x04] == 0xD3 && r[0x05] == 0x91 && r[0x06] == 61, "cc1101 format", "sync word, length");
    check(r[0x07] == 0x48 && r[0x08] == 0x45, "cc1101 format", "CRC and whitening");
    check(r[0x12] == 0x11 && r[0x13] == 0x22, "cc1101 format", "GFSK, no Manchester, 4 bytes preamble");
    check(r[0x0D] == 0x21 && r[0x0E] == 0x65 && r[0x0F] == 0x6A, "cc1101 format", "868.3 MHz");

    format.baudRate = 10;
    check(!computed(format, 868300000, config), "cc1101 format", "baud rate too low");
    format.baudRate = 5000000;
    check(!computed(format, 868300000, config), "cc1101 format", "baud rate too high");
    format.baudRate = 38400;
    format.deviationHz = 1000000;
    check(!computed(format, 868300000, config), "cc1101 format", "deviation too high");
    format.deviationHz = 20600;
    format.rxBandwidthHz = 900000;
    check(!computed(format, 868300000, config), "cc1101 format", "bandwidth too wide");
    format.rxBandwidthHz = 100000;
    format.preambleBytes = 5;
    check(!computed(format, 868300000, config), "cc1101 format", "preamble length not available");
    format.preambleBytes = 4;
    format.maxLength = 64;
    check(!computed(format, 868300000, config), "cc1101 format", "longer than the FIFO");
    format.maxLength = 61;
    check(!computed(format, 2400000000u, config), "cc1101 format", "frequency out of range");
}

void runCc1101Tests() {
    testSauterRegisters();
    testPacketFormats();
    testReceive();
    testSendKeepsPendingPacket();
    testWakeUpRestoresPaTable();
}

}  // namespace test
