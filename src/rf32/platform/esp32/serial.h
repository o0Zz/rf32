#pragma once

#include "rf32/platform/serial_port.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "driver/uart.h"
#include "soc/soc_caps.h"

namespace rf32 {
namespace esp32 {

// ESP-IDF UART, 8N1, on any pins. Not the console UART (UART0 by default).
class Uart : public SerialPort {
public:
    Uart(uart_port_t port, int txPin, int rxPin, uint32_t baud, size_t rxBufferSize = 512)
        : port_(port), txPin_(txPin), rxPin_(rxPin), baud_(baud), rxBufferSize_(rxBufferSize) {}

    Result init() override;
    void uninit() override;
    void write(const uint8_t *data, size_t size) override;
    size_t read(uint8_t *data, size_t size) override;

private:
    uart_port_t port_;
    int txPin_;
    int rxPin_;
    uint32_t baud_;
    size_t rxBufferSize_;
    bool installed_{false};
};

#if SOC_USB_SERIAL_JTAG_SUPPORTED
// USB Serial/JTAG port of the ESP32-C3 / C6 / S3 / H2: the host sees a CDC serial port
// (/dev/ttyACM0, COMx). The console must be elsewhere (CONFIG_ESP_CONSOLE_UART_DEFAULT and
// CONFIG_ESP_CONSOLE_SECONDARY_NONE), or its logs mix with the data.
class UsbSerial : public SerialPort {
public:
    explicit UsbSerial(size_t bufferSize = 512) : bufferSize_(bufferSize) {}

    Result init() override;
    void uninit() override;
    // Waits at most kWriteTimeoutMs for the host: without one, the bytes are dropped.
    void write(const uint8_t *data, size_t size) override;
    size_t read(uint8_t *data, size_t size) override;

    static constexpr uint32_t kWriteTimeoutMs = 50;

private:
    size_t bufferSize_;
    bool installed_{false};
};
#endif

}  // namespace esp32
}  // namespace rf32

#endif
