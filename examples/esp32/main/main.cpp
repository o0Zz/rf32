// rf32 ESP-IDF example: a 433 + 868 MHz gateway on the SuperMini carrier.
//
// - Registers every protocol on its radio and prints each received message as JSON
//   (the same line could be published to MQTT).
// - Optionally sends a Sauter comfort command on boot (menuconfig "rf32 example").
// - Commands from the serial console, one per line:
//     somfy <address hex> up|down|stop|prog|toggle  e.g. somfy 1A2B3C toggle (gate)
//     dio <sender hex> <unit> on|off              e.g. dio C33C12 0 on
//     seamaid on|off|<code hex>                   e.g. seamaid 21
//     sauter off|comfort|eco|boost <temperature>  e.g. sauter comfort 21
//     settings                                    lists the stored settings (Somfy rolling codes, ...)
//     {"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}
//                                                 any message as JSON, as an MQTT gateway would get it

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "rf32/devices/devices.h"
#include "rf32/hub.h"
#include "rf32/io/pulse_io_esp32.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/digoo_r8h.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/radio/cc1101_radios.h"
#include "rf32/storage/esp_partition_flash.h"
#include "rf32/storage/settings.h"
#include "rf32/transport/spi_transport_esp32.h"

using namespace rf32;

static const char *TAG = "rf32-example";

static Hub hub;
// Settings (Somfy rolling codes) in the "rf32" partition of partitions.csv
static storage::EspPartitionFlash settingsFlash("rf32");
static storage::FlashSettings settings(settingsFlash);

#if CONFIG_RF32_RADIO_868
static transport::SpiTransportESP32 spi868(SPI2_HOST, CONFIG_RF32_PIN_SCK, CONFIG_RF32_PIN_MOSI, CONFIG_RF32_PIN_MISO,
                                           CONFIG_RF32_PIN_CS_868);
static radio::Cc1101 cc868(spi868);
static radio::Cc1101PacketRadio radio868(cc868);
static protocols::Sauter sauter;
static devices::SauterHeater heater(hub, CONFIG_RF32_SAUTER_REMOTE_ID);  // Follows the original remote too
#endif

#if CONFIG_RF32_RADIO_433
static transport::SpiTransportESP32 spi433(SPI2_HOST, CONFIG_RF32_PIN_SCK, CONFIG_RF32_PIN_MOSI, CONFIG_RF32_PIN_MISO,
                                           CONFIG_RF32_PIN_CS_433);
static radio::Cc1101 cc433(spi433);
static io::PulseIoEsp32 pins433(CONFIG_RF32_PIN_GDO0_433, CONFIG_RF32_PIN_GDO2_433);
static radio::Cc1101PulseRadio radio433(cc433, pins433);
static protocols::SomfyRts somfy(&settings);  // Rolling codes in the settings
static protocols::ChaconDio dio;
static protocols::Seamaid seamaid;
static protocols::DigooR8h digoo;
static protocols::Rs8706w rs8706w;
#endif

static void onMessage(const Message &message, void *context) {
    (void) context;
    char json[256];
    toJson(message, json, sizeof(json));
    ESP_LOGI(TAG, "RX %s", json);
}

static HeaterMode parseMode(const char *text) {
    if (strcmp(text, "comfort") == 0) return HeaterMode::Comfort;
    if (strcmp(text, "eco") == 0) return HeaterMode::Eco;
    if (strcmp(text, "boost") == 0) return HeaterMode::Boost;
    return HeaterMode::Off;
}

static void runCommand(char *line) {
    if (line[0] == '{') {
        Message message;
        Result ret = fromJson(line, message);
        if (ret == kSuccess) {
            ret = hub.send(message);
        }
        ESP_LOGI(TAG, "json: %s (%d)", ret == kSuccess ? "ok" : "failed", ret);
        return;
    }

    char *argv[4] = {};
    int argc = 0;
    for (char *token = strtok(line, " \t\r\n"); token && argc < 4; token = strtok(nullptr, " \t\r\n")) {
        argv[argc++] = token;
    }
    if (argc == 0) {
        return;
    }

    Result ret = kNotSupported;
#if CONFIG_RF32_RADIO_433
    if (strcmp(argv[0], "somfy") == 0 && argc == 3) {
        devices::SomfyRemote remote(hub, strtoul(argv[1], nullptr, 16));
        const char *cmd = argv[2];
        ret = strcmp(cmd, "up") == 0     ? remote.up()
              : strcmp(cmd, "down") == 0 ? remote.down()
              : strcmp(cmd, "stop") == 0 ? remote.stop()
              : strcmp(cmd, "prog") == 0 ? remote.prog()
              : strcmp(cmd, "toggle") == 0 ? remote.toggle()
                                         : kInvalidParameters;
    } else if (strcmp(argv[0], "dio") == 0 && argc == 4) {
        devices::ChaconDioRemote remote(hub, strtoul(argv[1], nullptr, 16));
        const uint8_t unit = static_cast<uint8_t>(atoi(argv[2]));
        ret = strcmp(argv[3], "on") == 0    ? remote.on(unit)
              : strcmp(argv[3], "off") == 0 ? remote.off(unit)
                                            : kInvalidParameters;
    } else if (strcmp(argv[0], "seamaid") == 0 && argc == 2) {
        devices::SeamaidLight light(hub);
        ret = strcmp(argv[1], "on") == 0    ? light.on()
              : strcmp(argv[1], "off") == 0 ? light.off()
                                            : light.send(static_cast<protocols::SeamaidCode>(strtoul(argv[1], nullptr, 16)));
    }
#endif
    if (strcmp(argv[0], "settings") == 0) {
        settings.forEach([](const char *key, const char *value, void *) { ESP_LOGI(TAG, "  %s = %s", key, value); },
                         nullptr);
        return;
    }
#if CONFIG_RF32_RADIO_868
    if (strcmp(argv[0], "sauter") == 0 && argc >= 2) {
        devices::HeaterSettings state;
        state.mode = parseMode(argv[1]);
        state.temperature = argc >= 3 ? static_cast<float>(atof(argv[2])) : 19.0f;
        ret = heater.setState(state);
    }
#endif
    ESP_LOGI(TAG, "TX %s: %s (%d)", argv[0], ret == kSuccess ? "ok" : "failed", ret);
}

// The SuperMini has no USB-UART chip: its USB port is the USB-Serial-JTAG console (sdkconfig.defaults).
static void consoleBegin() {
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    usb_serial_jtag_driver_install(&config);
    usb_serial_jtag_vfs_use_driver();
#else
    uart_driver_install(static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM), 256, 0, 0, nullptr, 0);
#endif
}

static bool consoleRead(uint8_t &c) {
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    return usb_serial_jtag_read_bytes(&c, 1, 0) == 1;
#else
    return uart_read_bytes(static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM), &c, 1, 0) == 1;
#endif
}

static void readConsole() {
    static char line[192];
    static size_t length = 0;
    uint8_t c;
    while (consoleRead(c)) {
        if (c == '\n' || c == '\r') {
            line[length] = '\0';
            if (length > 0) {
                runCommand(line);
            }
            length = 0;
        } else if (length + 1 < sizeof(line)) {
            line[length++] = static_cast<char>(c);
        }
    }
}

extern "C" void app_main(void) {
    consoleBegin();
    if (settingsFlash.begin() != kSuccess || settings.load() != kSuccess) {
        ESP_LOGE(TAG, "No \"rf32\" settings partition: flash the partition table (idf.py flash)");
    }

    // Both chips share MISO: keep every CSn high before talking to the first one.
#if CONFIG_RF32_RADIO_868
    transport::SpiTransportESP32::holdDeselected(CONFIG_RF32_PIN_CS_868);
#endif
#if CONFIG_RF32_RADIO_433
    transport::SpiTransportESP32::holdDeselected(CONFIG_RF32_PIN_CS_433);
#endif

#if CONFIG_RF32_RADIO_868
    hub.add(sauter, radio868);
#endif
#if CONFIG_RF32_RADIO_433
    hub.add(somfy, radio433);
    hub.add(dio, radio433);
    hub.add(seamaid, radio433);
    hub.add(digoo, radio433);
    hub.add(rs8706w, radio433);
#endif
    hub.setCallback(onMessage);

    if (hub.begin() != kSuccess) {
        ESP_LOGE(TAG, "A radio failed to start, check the wiring (the others keep running)");
    }

#if CONFIG_RF32_SAUTER_SEND_ON_BOOT
    devices::HeaterSettings state;
    state.mode = HeaterMode::Comfort;
    state.temperature = CONFIG_RF32_SAUTER_BOOT_TEMPERATURE;
    ESP_LOGI(TAG, "Sauter comfort %d C: %s", CONFIG_RF32_SAUTER_BOOT_TEMPERATURE,
             heater.setState(state) == kSuccess ? "ok" : "failed");
#endif

    ESP_LOGI(TAG, "Listening. Commands: somfy <addr> up|down|stop|prog|toggle, dio <sender> <unit> on|off, "
                  "seamaid on|off|<code>, sauter <mode> <temp>, settings");
    while (true) {
        hub.poll();  // The 868 MHz CC1101 holds one packet: poll at least every 50 ms
        readConsole();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
