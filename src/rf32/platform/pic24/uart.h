#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"
#include "rf32/platform/pic24/pins.h"
#include "rf32/platform/serial_port.h"

#if defined(__XC16__)

namespace rf32 {
namespace pic24 {

// UART1 on remappable pins, 8N1. Receive through a 128-byte interrupt buffer, blocking transmit.
// One instance only.
class Uart : public SerialPort {
public:
    Uart(PinName tx, PinName rx, uint32_t baud) : tx_(tx), rx_(rx), baud_(baud) {}

    Result init() override;
    void uninit() override;  // UART off, pins released
    void write(const uint8_t *data, size_t size) override;
    size_t read(uint8_t *data, size_t size) override;

private:
    PinName tx_;
    PinName rx_;
    uint32_t baud_;
};

}  // namespace pic24
}  // namespace rf32

#endif
