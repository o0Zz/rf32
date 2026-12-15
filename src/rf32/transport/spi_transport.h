#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"

namespace rf32 {
namespace transport {

// SPI bus with a software-driven chip select.
// The CC1101 needs MISO to go low after CSn is asserted before the first clock edge
// (CHIP_RDYn), so select() must wait for it.
class SpiTransport {
public:
    virtual ~SpiTransport() = default;

    virtual Result open() = 0;
    virtual Result close() = 0;

    virtual Result select() = 0;
    virtual void deselect() = 0;

    // Full-duplex transfer: sends `size` bytes from `buffer`, then overwrites `buffer` with the received bytes.
    virtual Result transfer(uint8_t *buffer, size_t size) = 0;
};

}  // namespace transport
}  // namespace rf32
