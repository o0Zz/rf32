#include "led.h"

#include "driver/rmt_tx.h"
#include "esp_log.h"

static rmt_channel_handle_t channel = nullptr;
static rmt_encoder_handle_t encoder = nullptr;
static uint32_t current = 0xFFFFFFFF;

void ledInit(int gpio) {
    if (gpio < 0) {
        return;
    }
    rmt_tx_channel_config_t config = {};
    config.gpio_num = static_cast<gpio_num_t>(gpio);
    config.clk_src = RMT_CLK_SRC_DEFAULT;
    config.resolution_hz = 10000000;  // 0.1 us ticks
    config.mem_block_symbols = 48;
    config.trans_queue_depth = 1;
    // WS2812 bits: 0 = 0.3 us high + 0.9 us low, 1 = 0.9 us high + 0.3 us low, MSB first
    rmt_bytes_encoder_config_t bits = {};
    bits.bit0 = {3, 1, 9, 0};
    bits.bit1 = {9, 1, 3, 0};
    bits.flags.msb_first = 1;
    if (rmt_new_tx_channel(&config, &channel) != ESP_OK || rmt_new_bytes_encoder(&bits, &encoder) != ESP_OK ||
        rmt_enable(channel) != ESP_OK) {
        ESP_LOGE("led", "No LED on GPIO%d", gpio);
        channel = nullptr;
    }
}

void ledSet(uint8_t red, uint8_t green, uint8_t blue) {
    const uint32_t color = (static_cast<uint32_t>(red) << 16) | (green << 8) | blue;
    if (!channel || color == current) {
        return;
    }
    current = color;
    static uint8_t grb[3];  // Read by the RMT driver after this function returns
    rmt_tx_wait_all_done(channel, 10);
    grb[0] = green;
    grb[1] = red;
    grb[2] = blue;
    rmt_transmit_config_t transmit = {};
    rmt_transmit(channel, encoder, grb, sizeof(grb), &transmit);
}
