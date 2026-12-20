#include "rf32/radio/rfm69_radios.h"

#include "rf32/platform/system.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace radio {

// --- Rfm69PulseRadio ---

Result Rfm69PulseRadio::init() {
    ready_ = false;
    Result ret = chip_.init();
    if (ret == kSuccess) {
        ret = chip_.configureOok(rxFrequencyHz_, bandwidthHz_);
    }
    if (ret == kSuccess) {
        ret = io_.init();
    }
    if (ret == kSuccess) {
        ret = listen();
    }
    ready_ = ret == kSuccess;
    return ret;
}

void Rfm69PulseRadio::uninit() {
    ready_ = false;
    chip_.setMode(Rfm69::Mode::Standby);  // DIO2 stops driving before the pin is released
    io_.uninit();
    chip_.uninit();
}

Result Rfm69PulseRadio::listen() {
    Result ret = chip_.setFrequency(rxFrequencyHz_);
    startCapture();  // DIO2 pin back to an input before the chip drives it
    if (ret == kSuccess) {
        ret = chip_.setMode(Rfm69::Mode::Receive);
    }
    return ret;
}

Result Rfm69PulseRadio::transmit(const protocols::PulseProtocol &protocol, const Message &message) {
    if (!ready_) {
        return kInvalidState;
    }
    // Chip out of RX first: it stops driving DIO2, then the MCU pin becomes an output
    Result ret = chip_.setMode(Rfm69::Mode::Standby);
    io_.setCapture(false);
    io_.setTx(false);
    if (ret == kSuccess) {
        ret = chip_.setFrequency(protocol.frequencyHz());
    }
    if (ret == kSuccess) {
        ret = chip_.setMode(Rfm69::Mode::Transmit);
    }
    if (ret == kSuccess) {
        play(protocol, message);
    } else {
        RF32_LOG_ERROR("%s: RFM69 cannot start TX (%d)", protocol.name(), ret);
    }
    chip_.setMode(Rfm69::Mode::Standby);
    const Result listenRet = listen();
    return ret != kSuccess ? ret : listenRet;
}

// --- Rfm69PacketRadio ---

Result Rfm69PacketRadio::init(const protocols::PacketProtocol &protocol) {
    ready_ = false;
    Result ret = chip_.init();
    if (ret == kSuccess) {
        ret = chip_.configurePacket(protocol.format(), protocol.frequencyHz());
    }
    if (ret == kSuccess) {
        ret = chip_.setMode(Rfm69::Mode::Receive);
    }
    ready_ = ret == kSuccess;
    return ret;
}

void Rfm69PacketRadio::uninit() {
    ready_ = false;
    chip_.uninit();
}

Result Rfm69PacketRadio::send(const uint8_t *data, size_t size) {
    return ready_ ? chip_.send(data, size) : kInvalidState;
}

Result Rfm69PacketRadio::receive(Packet &packet) {
    return ready_ ? chip_.receive(packet) : kInvalidState;
}

}  // namespace radio
}  // namespace rf32
