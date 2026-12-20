#include "rf32/radio/cc1101_radios.h"

#include "rf32/platform/system.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace radio {

// --- Cc1101PulseRadio ---

Cc1101PulseRadio::Cc1101PulseRadio(Cc1101 &chip, PulseIo &io, uint32_t rxFrequencyHz,
                                   const Cc1101Config &config)
    : PulseIoRadio(io), chip_(chip), rxFrequencyHz_(rxFrequencyHz), config_(config) {}

Result Cc1101PulseRadio::init() {
    ready_ = false;
    // Chip first: until IOCFG0 is written, GDO0 is a clock output and must not be driven by the MCU.
    Result ret = chip_.init(config_);
    if (ret != kSuccess) {
        return ret;
    }
    ret = io_.init();
    if (ret != kSuccess) {
        return ret;
    }
    ret = listen();
    ready_ = ret == kSuccess;
    return ret;
}

void Cc1101PulseRadio::uninit() {
    ready_ = false;
    io_.uninit();  // Pins released before the chip sleeps: GDO0 must not be driven then
    chip_.uninit();
}

Result Cc1101PulseRadio::listen() {
    Result ret = chip_.setFrequency(rxFrequencyHz_);
    if (ret == kSuccess) {
        ret = chip_.startReceive();
    }
    startCapture();
    return ret;
}

Result Cc1101PulseRadio::transmit(const protocols::PulseProtocol &protocol, const Message &message) {
    if (!ready_) {
        return kInvalidState;
    }

    io_.setCapture(false);
    io_.setTx(false);
    Result ret = chip_.idle();
    if (ret == kSuccess) {
        ret = chip_.setFrequency(protocol.frequencyHz());
    }
    if (ret == kSuccess) {
        ret = chip_.startTransmit();
    }
    if (ret == kSuccess) {
        play(protocol, message);
    } else {
        RF32_LOG_ERROR("%s: cannot start TX (%d)", protocol.name(), ret);
    }

    chip_.idle();
    const Result listenRet = listen();
    return ret != kSuccess ? ret : listenRet;
}

// --- Cc1101PacketRadio ---

Result Cc1101PacketRadio::init(const protocols::PacketProtocol &protocol) {
    ready_ = false;
    Cc1101Config config;
    Result ret = cc1101PacketConfig(protocol.format(), protocol.frequencyHz(), paValue_, config);
    if (ret == kSuccess) {
        ret = chip_.init(config);
    }
    if (ret == kSuccess) {
        ret = chip_.startReceive();
    }
    ready_ = ret == kSuccess;
    return ret;
}

void Cc1101PacketRadio::uninit() {
    ready_ = false;
    chip_.uninit();
}

Result Cc1101PacketRadio::send(const uint8_t *data, size_t size) {
    return ready_ ? chip_.send(data, size) : kInvalidState;
}

Result Cc1101PacketRadio::receive(Packet &packet) {
    return ready_ ? chip_.receive(packet) : kInvalidState;
}

}  // namespace radio
}  // namespace rf32
