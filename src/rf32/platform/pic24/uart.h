#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"
#include "rf32/platform/pic24/pins.h"

#if defined(__XC16__)

namespace rf32 {
namespace pic24 {

// UART1 on remappable pins, 8N1. Receive through a 128-byte interrupt buffer, blocking transmit.
// One instance only.
class Uart {
public:
    Uart(PinName tx, PinName rx, uint32_t baud) : tx_(tx), rx_(rx), baud_(baud) {}

    Result init();
    void uninit();  // UART off, pins released
    void write(const char *data, size_t size);
    bool read(uint8_t &byte);

private:
    PinName tx_;
    PinName rx_;
    uint32_t baud_;
};

}  // namespace pic24
}  // namespace rf32

#endif
