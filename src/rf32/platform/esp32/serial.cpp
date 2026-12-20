#include "rf32/platform/esp32/serial.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include "freertos/FreeRTOS.h"

#if SOC_USB_SERIAL_JTAG_SUPPORTED
#include "driver/usb_serial_jtag.h"
#endif

namespace rf32 {
namespace esp32 {

// --- Uart ---

Result Uart::init() {
    if (installed_) {
        uninit();
    }
    uart_config_t config = {};
    config.baud_rate = static_cast<int>(baud_);
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    if (uart_driver_install(port_, static_cast<int>(rxBufferSize_), 0, 0, nullptr, 0) != ESP_OK) {
        return kDeviceInitFailed;
    }
    installed_ = true;
    if (uart_param_config(port_, &config) != ESP_OK ||
        uart_set_pin(port_, txPin_, rxPin_, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
        uninit();
        return kFailSetPin;
    }
    return kSuccess;
}

void Uart::uninit() {
    if (installed_) {
        uart_wait_tx_done(port_, pdMS_TO_TICKS(100));
        uart_driver_delete(port_);
        installed_ = false;
    }
}

void Uart::write(const uint8_t *data, size_t size) {
    if (installed_ && size > 0) {
        uart_write_bytes(port_, data, size);
    }
}

size_t Uart::read(uint8_t *data, size_t size) {
    if (!installed_ || size == 0) {
        return 0;
    }
    const int count = uart_read_bytes(port_, data, size, 0);
    return count > 0 ? static_cast<size_t>(count) : 0;
}

// --- UsbSerial ---

#if SOC_USB_SERIAL_JTAG_SUPPORTED

Result UsbSerial::init() {
    if (installed_) {
        uninit();
    }
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    config.rx_buffer_size = static_cast<uint32_t>(bufferSize_);
    config.tx_buffer_size = static_cast<uint32_t>(bufferSize_);
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) {
        return kDeviceInitFailed;  // Already installed (by the console?)
    }
    installed_ = true;
    return kSuccess;
}

void UsbSerial::uninit() {
    if (installed_) {
        usb_serial_jtag_driver_uninstall();
        installed_ = false;
    }
}

void UsbSerial::write(const uint8_t *data, size_t size) {
    if (installed_ && size > 0) {
        usb_serial_jtag_write_bytes(data, size, pdMS_TO_TICKS(kWriteTimeoutMs));
    }
}

size_t UsbSerial::read(uint8_t *data, size_t size) {
    if (!installed_ || size == 0) {
        return 0;
    }
    const int count = usb_serial_jtag_read_bytes(data, static_cast<uint32_t>(size), 0);
    return count > 0 ? static_cast<size_t>(count) : 0;
}

#endif

}  // namespace esp32
}  // namespace rf32

#endif
