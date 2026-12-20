#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"

namespace rf32 {

// SPI bus with a software-driven chip select.
class SpiTransport {
public:
    virtual ~SpiTransport() = default;

    virtual Result init() = 0;
    virtual void uninit() = 0;  // CSn high; the bus itself stays up while another device shares it

    virtual Result select() = 0;  // CSn low
    virtual void deselect() = 0;  // CSn high

    // MISO level while selected, before any clock: the CC1101 pulls it low when ready (CHIP_RDYn).
    virtual bool misoHigh() = 0;

    // Full-duplex transfer: sends `size` bytes from `buffer`, then overwrites `buffer` with the received bytes.
    virtual Result transfer(uint8_t *buffer, size_t size) = 0;
};

}  // namespace rf32
