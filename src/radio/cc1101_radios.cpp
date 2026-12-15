#include "rf32/radio/cc1101_radios.h"

#include "rf32/core/platform.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace radio {

// --- Cc1101PulseRadio ---

Cc1101PulseRadio::Cc1101PulseRadio(Cc1101 &chip, io::PulseIo &io, uint32_t rxFrequencyHz,
                                   const Cc1101Config &config)
    : chip_(chip), io_(io), rxFrequencyHz_(rxFrequencyHz), config_(config) {}

Result Cc1101PulseRadio::begin() {
    ready_ = false;
    // Chip first: until IOCFG0 is written, GDO0 is a clock output and must not be driven by the MCU.
    Result ret = chip_.init(config_);
    if (ret != kSuccess) {
        return ret;
    }
    ret = io_.begin();
    if (ret != kSuccess) {
        return ret;
    }
    ret = listen();
    ready_ = ret == kSuccess;
    return ret;
}

Result Cc1101PulseRadio::listen() {
    Result ret = chip_.setFrequency(rxFrequencyHz_);
    if (ret == kSuccess) {
        ret = chip_.startReceive();
    }
    merger_.clear();
    io_.setCapture(true);
    return ret;
}

Result Cc1101PulseRadio::transmit(const protocols::PulseProtocol &protocol, const Message &message) {
    if (!ready_) {
        return kInvalidState;
    }
    Result ret = protocol.validate(message);
    if (ret != kSuccess) {
        return ret;
    }

    io_.setCapture(false);
    io_.setTx(false);
    ret = chip_.idle();
    if (ret == kSuccess) {
        ret = chip_.setFrequency(protocol.frequencyHz());
    }
    if (ret == kSuccess) {
        ret = chip_.startTransmit();
    }
    if (ret == kSuccess) {
        io::BitBangSink sink(io_);
        protocol.encode(message, sink);
        sink.finish();
    } else {
        RF32_LOG_ERROR("%s: cannot start TX (%d)", protocol.name(), ret);
    }

    chip_.idle();
    const Result listenRet = listen();
    return ret != kSuccess ? ret : listenRet;
}

bool Cc1101PulseRadio::readPulse(Pulse &pulse) {
    return merger_.next(io_, pulse);
}

// --- Cc1101PacketRadio ---

Result Cc1101PacketRadio::begin(const protocols::PacketProtocol &protocol) {
    ready_ = false;
    const Cc1101Config *config = protocol.cc1101Config();
    if (!config) {
        return kNotSupported;
    }
    Result ret = chip_.init(*config);
    if (ret == kSuccess) {
        ret = chip_.startReceive();
    }
    ready_ = ret == kSuccess;
    return ret;
}

Result Cc1101PacketRadio::send(const uint8_t *data, size_t size) {
    return ready_ ? chip_.send(data, size) : kInvalidState;
}

Result Cc1101PacketRadio::receive(Packet &packet) {
    return ready_ ? chip_.receive(packet) : kInvalidState;
}

// --- GpioPulseRadio ---

Result GpioPulseRadio::begin() {
    Result ret = io_.begin();
    if (ret == kSuccess) {
        merger_.clear();
        io_.setCapture(true);
    }
    return ret;
}

Result GpioPulseRadio::transmit(const protocols::PulseProtocol &protocol, const Message &message) {
    Result ret = protocol.validate(message);
    if (ret != kSuccess) {
        return ret;
    }
    io_.setCapture(false);  // Most receivers also hear our own transmitter
    {
        io::BitBangSink sink(io_);
        protocol.encode(message, sink);
        sink.finish();
    }
    merger_.clear();
    io_.setCapture(true);
    return kSuccess;
}

bool GpioPulseRadio::readPulse(Pulse &pulse) {
    return merger_.next(io_, pulse);
}

}  // namespace radio
}  // namespace rf32
