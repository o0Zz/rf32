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

class FakeCc1101 : public SpiTransport {
public:
    Result open() override { return kSuccess; }
    Result close() override { return kSuccess; }
    Result select() override { return kSuccess; }
    void deselect() override {}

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

void testConfigs() {
    const radio::Cc1101Config *sauter = radio::cc1101ConfigFor(ProtocolId::Sauter);
    check(sauter && sauter->registers[0x0D] == 0x21 && sauter->registers[0x0E] == 0x64 &&
              sauter->registers[0x0F] == 0xF2,
          "cc1101 configs", "sauter 868.25 MHz");
    check(radio::cc1101ConfigFor(ProtocolId::SomfyRts) == nullptr, "cc1101 configs", "no packet config for OOK");
}

// The packet radio tunes to protocol.frequencyHz(), not to the FREQ registers of the set.
void testPacketRadioFrequency() {
    FakeCc1101 spi;
    radio::Cc1101 chip(spi);
    radio::Cc1101PacketRadio packetRadio(chip);
    protocols::Sauter sauter;
    check(packetRadio.begin(sauter) == kSuccess && spi.state == kRx, "cc1101 packet radio", "listening");
    bool same = true;
    for (size_t i = 0; i < radio::kCc1101ConfigRegisterCount; ++i) {
        same = same && spi.registers[i] == radio::kCc1101Sauter868.registers[i];
    }
    check(same, "cc1101 packet radio", "sauter: same registers as the original remote");

    class Sauter869 : public protocols::Sauter {
        uint32_t frequencyHz() const override { return 869000000; }
    } other;
    check(packetRadio.begin(other) == kSuccess && spi.registers[0x0D] == 0x21 && spi.registers[0x0E] == 0x6C &&
              spi.registers[0x0F] == 0x4E,
          "cc1101 packet radio", "frequency from the protocol");
}

void runCc1101Tests() {
    testConfigs();
    testPacketRadioFrequency();
    testReceive();
    testSendKeepsPendingPacket();
    testWakeUpRestoresPaTable();
}

}  // namespace test
