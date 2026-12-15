#include "rf32/transport/spi_transport_esp32.h"

#if defined(ESP_PLATFORM) && !defined(ARDUINO)

#include <string.h>

#include "driver/gpio.h"
#include "esp_timer.h"

namespace rf32 {
namespace transport {

namespace {
constexpr size_t kMaxChunk = 64;               // SPI FIFO size without DMA
constexpr int64_t kChipReadyTimeoutUs = 5000;  // CHIP_RDYn normally drops in < 1 ms (crystal start-up)
}  // namespace

SpiTransportESP32::SpiTransportESP32(spi_host_device_t host, int sckPin, int mosiPin, int misoPin, int csPin,
                                     int clockHz)
    : host_(host), sckPin_(sckPin), mosiPin_(mosiPin), misoPin_(misoPin), csPin_(csPin), clockHz_(clockHz) {}

void SpiTransportESP32::holdDeselected(int csPin) {
    if (csPin < 0) {
        return;
    }
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << csPin;
    config.mode = GPIO_MODE_OUTPUT;
    gpio_config(&config);
    gpio_set_level(static_cast<gpio_num_t>(csPin), 1);
}

Result SpiTransportESP32::open() {
    if (device_) {
        close();
    }

    gpio_config_t csConfig{};
    csConfig.pin_bit_mask = 1ULL << csPin_;
    csConfig.mode = GPIO_MODE_OUTPUT;
    if (gpio_config(&csConfig) != ESP_OK) {
        return kFailSetPin;
    }
    gpio_set_level(static_cast<gpio_num_t>(csPin_), 1);

    spi_bus_config_t bus{};
    bus.mosi_io_num = mosiPin_;
    bus.miso_io_num = misoPin_;
    bus.sclk_io_num = sckPin_;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = kMaxChunk;

    const esp_err_t busErr = spi_bus_initialize(host_, &bus, SPI_DMA_DISABLED);
    if (busErr == ESP_OK) {
        busOwner_ = true;
    } else if (busErr == ESP_ERR_INVALID_STATE) {
        busOwner_ = false;  // Bus already initialised by another radio: share it
    } else {
        return kDeviceInitFailed;
    }

    spi_device_interface_config_t dev{};
    dev.mode = 0;
    dev.clock_speed_hz = clockHz_;
    dev.spics_io_num = -1;  // CSn is driven by hand: the CC1101 needs a MISO check after CSn goes low
    dev.queue_size = 1;

    if (spi_bus_add_device(host_, &dev, &device_) != ESP_OK) {
        device_ = nullptr;
        if (busOwner_) {
            spi_bus_free(host_);
            busOwner_ = false;
        }
        return kDeviceInitFailed;
    }

    return kSuccess;
}

Result SpiTransportESP32::close() {
    if (selected_) {
        deselect();
    }
    if (device_) {
        spi_bus_remove_device(device_);
        device_ = nullptr;
    }
    if (busOwner_) {
        // Fails (and keeps the bus) while another radio still uses it.
        if (spi_bus_free(host_) == ESP_OK) {
            busOwner_ = false;
        }
    }
    return kSuccess;
}

Result SpiTransportESP32::select() {
    if (!device_) {
        return kInvalidState;
    }

    if (spi_device_acquire_bus(device_, portMAX_DELAY) != ESP_OK) {
        return kInvalidState;
    }
    selected_ = true;

    gpio_set_level(static_cast<gpio_num_t>(csPin_), 0);

    const int64_t start = esp_timer_get_time();
    while (gpio_get_level(static_cast<gpio_num_t>(misoPin_)) != 0) {
        if (esp_timer_get_time() - start > kChipReadyTimeoutUs) {
            deselect();
            return kTimeout;
        }
    }

    return kSuccess;
}

void SpiTransportESP32::deselect() {
    gpio_set_level(static_cast<gpio_num_t>(csPin_), 1);
    if (selected_) {
        spi_device_release_bus(device_);
        selected_ = false;
    }
}

Result SpiTransportESP32::transfer(uint8_t *buffer, size_t size) {
    if (!buffer || size == 0) {
        return kInvalidParameters;
    }
    if (!selected_) {
        return kInvalidState;
    }

    uint8_t rx[kMaxChunk];
    size_t offset = 0;
    while (offset < size) {
        const size_t chunk = (size - offset) < kMaxChunk ? (size - offset) : kMaxChunk;

        spi_transaction_t t{};
        t.length = chunk * 8;
        t.tx_buffer = buffer + offset;
        t.rx_buffer = rx;

        if (spi_device_polling_transmit(device_, &t) != ESP_OK) {
            return kWriteError;
        }

        memcpy(buffer + offset, rx, chunk);
        offset += chunk;
    }

    return kSuccess;
}

}  // namespace transport
}  // namespace rf32

#endif
