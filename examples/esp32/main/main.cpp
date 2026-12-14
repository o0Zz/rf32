// heater-lib ESP32 example
//
// - Sends a comfort command to a Sauter heater on boot (optional, see menuconfig "Heater example").
// - Then listens forever and prints every Sauter frame it hears, so you can see what the original
//   remote sends and find its id.

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "heater_lib/protocols/sauter.h"
#include "heater_lib/radio/cc1101.h"
#include "heater_lib/transport/spi_transport_esp32.h"

using namespace heater_lib;

static const char *TAG = "heater-example";

static const char *modeName(HeaterMode mode) {
    switch (mode) {
        case HeaterMode::Off:     return "off";
        case HeaterMode::Comfort: return "comfort";
        case HeaterMode::Eco:     return "eco";
        case HeaterMode::Boost:   return "boost";
        default:                  return "?";
    }
}

// Called from poll() each time the original remote sends a frame: push it to your app (MQTT, ...).
static void onRemoteFrame(const protocols::Sauter::Frame &frame, void *context) {
    (void) context;
    ESP_LOGI(TAG, "Remote %02X %02X %02X: mode=%s temp=%.1f room=%.2f (raw 0x%04X)",
             frame.remoteId.bytes[0], frame.remoteId.bytes[1], frame.remoteId.bytes[2],
             modeName(frame.mode), frame.temperature, frame.roomTemperatureRaw / 4.0f,
             frame.roomTemperatureRaw);
}

static void selectRfBand868() {
#if CONFIG_HEATER_RF_SWITCH
    const gpio_num_t sw0 = static_cast<gpio_num_t>(CONFIG_HEATER_PIN_RF_SW0);
    const gpio_num_t sw1 = static_cast<gpio_num_t>(CONFIG_HEATER_PIN_RF_SW1);
    gpio_reset_pin(sw0);
    gpio_reset_pin(sw1);
    gpio_set_direction(sw0, GPIO_MODE_OUTPUT);
    gpio_set_direction(sw1, GPIO_MODE_OUTPUT);
    gpio_set_level(sw0, 1);
    gpio_set_level(sw1, 0);
#endif
}

extern "C" void app_main(void) {
    selectRfBand868();

    static transport::SpiTransportESP32 spi(SPI2_HOST,
                                            CONFIG_HEATER_PIN_SCK,
                                            CONFIG_HEATER_PIN_MOSI,
                                            CONFIG_HEATER_PIN_MISO,
                                            CONFIG_HEATER_PIN_CS);
    static radio::Cc1101 cc1101(spi);

    const protocols::Sauter::RemoteId remoteId{{
        static_cast<uint8_t>((CONFIG_HEATER_REMOTE_ID >> 16) & 0xFF),
        static_cast<uint8_t>((CONFIG_HEATER_REMOTE_ID >> 8) & 0xFF),
        static_cast<uint8_t>(CONFIG_HEATER_REMOTE_ID & 0xFF),
    }};
    static protocols::Sauter sauter(cc1101, remoteId);
    HeaterInterface &heater = sauter;

    Result ret = heater.init();
    if (ret != kSuccess) {
        ESP_LOGE(TAG, "Heater init failed (%d), check the CC1101 wiring", ret);
        return;
    }

    // Print frames from every remote, not only the configured one.
    sauter.setPromiscuous(true);
    sauter.setRemoteFrameCallback(onRemoteFrame);

#if CONFIG_HEATER_SEND_ON_BOOT
    HeaterSettings settings;
    settings.mode = HeaterMode::Comfort;
    settings.temperature = CONFIG_HEATER_BOOT_TEMPERATURE;
    ret = heater.setState(settings);
    ESP_LOGI(TAG, "Sent comfort %d C: %s", CONFIG_HEATER_BOOT_TEMPERATURE, ret == kSuccess ? "ok" : "failed");
#endif

    ESP_LOGI(TAG, "Listening for Sauter frames...");
    while (true) {
        heater.poll();  // The CC1101 holds one packet only: poll often
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
