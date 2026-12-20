#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "rf32/core/result.h"

namespace rf32 {

// Byte stream to a host: a UART, a USB CDC port, a TCP connection. Carries the RFXtrx protocol
// (bridge::Rfxtrx) or a text console.
class SerialPort {
public:
    virtual ~SerialPort() = default;

    virtual Result init() = 0;
    virtual void uninit() = 0;

    // Sends every byte (blocks while the transmit buffer is full). Bytes are dropped when the
    // port cannot send them at all (no host on a USB or TCP port).
    virtual void write(const uint8_t *data, size_t size) = 0;
    // Never blocks: copies up to `size` received bytes, returns how many (0 when none is waiting).
    virtual size_t read(uint8_t *data, size_t size) = 0;

    void print(const char *text) { write(reinterpret_cast<const uint8_t *>(text), strlen(text)); }
};

}  // namespace rf32
