// rf32 ESP-IDF example: a 433 + 868 MHz gateway on the SuperMini carrier.
//
// - Registers every protocol on its radio and logs each received message as JSON (also sent to MQTT).
// - Web page on port 80 (web.h): status, settings (WiFi, MQTT, RFXtrx port), console, firmware update.
//   No WiFi configured or joined: access point "rf32-setup", page on http://192.168.4.1.
// - Optionally sends a Sauter comfort command on boot (menuconfig "rf32 example").
// - Commands from the serial console, the web console or MQTT <topic>/tx, one per line:
//     somfy <address hex> up|down|stop|prog|toggle  e.g. somfy 1A2B3C toggle (gate)
//     dio <sender hex> <unit> on|off              e.g. dio C33C12 0 on
//     seamaid on|off|<code hex>                   e.g. seamaid 21
//     arc <house A-P> <unit 1-16> on|off          e.g. arc C 3 on
//     pt2262 <code hex>                           e.g. pt2262 ABCDE2
//     sauter off|comfort|eco|boost <temperature>  e.g. sauter comfort 21
//     settings                                    lists the stored settings (Somfy rolling codes, ...)
//     dump on [gap us] [min pulses] | dump off    prints every burst of raw pulses (unknown remotes)
//     {"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}
//                                                 any message as JSON, as an MQTT gateway would get it
// - "RFXtrx link" in menuconfig: the RFXtrx protocol (rf32/bridge/rfxtrx.h) on WiFi (TCP server, port set
//   on the web page), on the USB port or on UART pins. Home Assistant adds the gateway as an RFXCOM (network or serial) and gets the ARC,
//   AC, Lighting4, RFY and sensor messages.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "rf32/bridge/rfxtrx.h"
#include "rf32/core/settings.h"
#include "rf32/hub.h"
#include "rf32/platform/esp32/partition_flash.h"
#include "rf32/platform/esp32/pins.h"
#include "rf32/platform/esp32/pulse_io.h"
#include "rf32/platform/esp32/serial.h"
#include "rf32/platform/esp32/spi.h"
#include "rf32/protocols/ambient_f007th.h"
#include "rf32/protocols/arc.h"
#include "rf32/protocols/byron_sx.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/chacon_emw200.h"
#include "rf32/protocols/elro_ab400d.h"
#include "rf32/protocols/energenie5.h"
#include "rf32/protocols/fine_offset_wh2.h"
#include "rf32/protocols/hideki.h"
#include "rf32/protocols/homeeasy_eu.h"
#include "rf32/protocols/impuls.h"
#include "rf32/protocols/lacrosse_tx.h"
#include "rf32/protocols/lacrosse_tx141.h"
#include "rf32/protocols/livolo.h"
#include "rf32/protocols/nexus.h"
#include "rf32/protocols/oregon.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/rising_sun.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/select_plus.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/protocols/x10.h"
#include "rf32/radio/cc1101_radios.h"
#include "mqtt_link.h"
#include "network.h"
#include "web.h"

using namespace rf32;

static const char *TAG = "rf32";

static Hub hub;

#if CONFIG_RF32_RFXTRX_SERVER
static TcpServerPort rfxtrxPort;  // Port from the web settings
#elif CONFIG_RF32_RFXTRX_USB
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG || CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG
#error "RFXtrx on USB: move the console to UART0 (SDKCONFIG_DEFAULTS=\"sdkconfig.defaults;sdkconfig.usb.defaults\")"
#endif
static esp32::UsbSerial rfxtrxPort;
#elif CONFIG_RF32_RFXTRX_UART
static esp32::Uart rfxtrxPort(UART_NUM_1, CONFIG_RF32_RFXTRX_UART_TX, CONFIG_RF32_RFXTRX_UART_RX, 38400);
#endif
static bridge::Rfxtrx rfxtrx(hub, rfxtrxPort);
// Settings (Somfy rolling codes, web settings) in the "rf32" partition of partitions.csv
static esp32::PartitionFlash settingsFlash("rf32");
static FlashSettings settings(settingsFlash);

#if CONFIG_RF32_RADIO_868
static esp32::Pin cs868(CONFIG_RF32_PIN_CS_868);
static esp32::SpiTransport spi868(SPI2_HOST, CONFIG_RF32_PIN_SCK, CONFIG_RF32_PIN_MOSI, CONFIG_RF32_PIN_MISO, cs868);
static radio::Cc1101 cc868(spi868);
static radio::Cc1101PacketRadio radio868(cc868);
static protocols::Sauter sauter;
#endif

#if CONFIG_RF32_RADIO_433
static esp32::Pin cs433(CONFIG_RF32_PIN_CS_433);
static esp32::SpiTransport spi433(SPI2_HOST, CONFIG_RF32_PIN_SCK, CONFIG_RF32_PIN_MOSI, CONFIG_RF32_PIN_MISO, cs433);
static radio::Cc1101 cc433(spi433);
static esp32::PulseIo pins433(CONFIG_RF32_PIN_GDO0_433, CONFIG_RF32_PIN_GDO2_433);
static radio::Cc1101PulseRadio radio433(cc433, pins433);
static protocols::SomfyRts somfy(&settings);  // Rolling codes in the settings
static protocols::ChaconDio dio;
static protocols::Seamaid seamaid;
static protocols::Nexus nexus;
static protocols::Rs8706w rs8706w;
static protocols::Oregon oregon;
static protocols::Arc arc;
static protocols::Pt2262 pt2262;
static protocols::LaCrosseTx lacrosse;
static protocols::FineOffsetWh2 fineOffset;
static protocols::HomeEasyEu homeEasy;
static protocols::X10 x10;
static protocols::ByronSx byron;
static protocols::ElroAb400d elro;
static protocols::Impuls impuls;
static protocols::ChaconEmw200 emw200;
static protocols::RisingSun risingSun;
static protocols::Energenie5 energenie;
static protocols::Hideki hideki;
static protocols::LaCrosseTx141 tx141;
static protocols::AmbientF007th f007th;
static protocols::Livolo livolo;
static protocols::SelectPlus selectPlus;
#endif

static void onMessage(const Message &message, void *context) {
    (void) context;
    char json[256];
    toJson(message, json, sizeof(json));
    ESP_LOGI(TAG, "RX %s", json);
    mqttPublish(json);
}

// Raw pulse dump: every burst the pulse radios capture, as signed durations in microseconds
// (+ carrier on, - carrier off), one line per burst. A burst ends at a silence of at least gapUs.
// Bursts shorter than minPulses are noise. Decoding keeps running.
struct PulseDump {
    static constexpr size_t kMaxPulses = 512;

    bool enabled{false};
    uint32_t gapUs{5000};
    size_t minPulses{16};
    int32_t pulses[kMaxPulses]{};
    size_t count{0};
    bool overflow{false};  // Longer than kMaxPulses: noise, dropped
    int64_t lastUs{0};     // When the last pulse was read

    void flush(uint32_t silenceUs) {
        if (count >= minPulses && !overflow) {
            static char line[40 + kMaxPulses * 8];
            int length = snprintf(line, sizeof(line), "RAW %u pulses, gap %lu us:", static_cast<unsigned>(count),
                                  static_cast<unsigned long>(silenceUs));
            for (size_t i = 0; i < count; ++i) {
                length += snprintf(line + length, sizeof(line) - length, " %+ld", static_cast<long>(pulses[i]));
            }
            logLine(line);
        }
        count = 0;
        overflow = false;
    }

    void add(const Pulse &pulse) {
        lastUs = esp_timer_get_time();
        if (!pulse.level && pulse.durationUs >= gapUs) {
            flush(pulse.durationUs);
            return;
        }
        if (count == 0 && !pulse.level) {
            return;  // A burst starts with the carrier on
        }
        if (count >= kMaxPulses) {
            overflow = true;
            return;
        }
        const int32_t us = static_cast<int32_t>(pulse.durationUs > static_cast<uint32_t>(INT32_MAX) ? INT32_MAX : pulse.durationUs);
        pulses[count++] = pulse.level ? us : -us;
    }

    // The last silence of a transmission has no closing edge: end the burst after gapUs without pulses.
    void poll() {
        if (count > 0 && esp_timer_get_time() - lastUs > static_cast<int64_t>(gapUs) + 20000) {
            flush(gapUs);
        }
    }
};
static PulseDump dump;

static void onPulse(const radio::PulseRadio &radio, const Pulse &pulse, void *context) {
    (void) radio;
    static_cast<PulseDump *>(context)->add(pulse);
}

static void runCommand(char *line) {
    if (line[0] == '#') {
        logLine(line);  // Comment: labels a capture in the dump output
        return;
    }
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
        Message message;
        message.protocol = ProtocolId::SomfyRts;
        message.address = strtoul(argv[1], nullptr, 16);
        ret = parseCommand(argv[2], message.command) ? hub.send(message) : kInvalidParameters;
    } else if (strcmp(argv[0], "dio") == 0 && argc == 4) {
        const bool on = strcmp(argv[3], "on") == 0;
        ret = on || strcmp(argv[3], "off") == 0
                  ? hub.send(protocols::ChaconDio::message(strtoul(argv[1], nullptr, 16),
                                                           static_cast<uint8_t>(atoi(argv[2])), on))
                  : kInvalidParameters;
    } else if (strcmp(argv[0], "seamaid") == 0 && argc == 2) {
        using protocols::SeamaidCode;
        const SeamaidCode code = strcmp(argv[1], "on") == 0    ? SeamaidCode::On
                                 : strcmp(argv[1], "off") == 0 ? SeamaidCode::Off
                                                               : static_cast<SeamaidCode>(strtoul(argv[1], nullptr, 16));
        ret = hub.send(protocols::Seamaid::message(code));
    } else if (strcmp(argv[0], "arc") == 0 && argc == 4) {
        const bool on = strcmp(argv[3], "on") == 0;
        ret = on || strcmp(argv[3], "off") == 0
                  ? hub.send(protocols::Arc::message(argv[1][0], static_cast<uint8_t>(atoi(argv[2])), on))
                  : kInvalidParameters;
    } else if (strcmp(argv[0], "pt2262") == 0 && argc == 2) {
        ret = hub.send(protocols::Pt2262::message(strtoul(argv[1], nullptr, 16)));
    }
#endif
    if (strcmp(argv[0], "dump") == 0 && argc >= 2) {
        dump.enabled = strcmp(argv[1], "on") == 0;
        if (dump.enabled) {
            dump.gapUs = argc >= 3 ? strtoul(argv[2], nullptr, 10) : 5000;
            dump.minPulses = argc >= 4 ? strtoul(argv[3], nullptr, 10) : 16;
            dump.count = 0;
            dump.overflow = false;
        }
        hub.setPulseCallback(dump.enabled ? onPulse : nullptr, &dump);
        ESP_LOGI(TAG, "dump %s (gap %lu us, min %u pulses)", dump.enabled ? "on" : "off",
                 static_cast<unsigned long>(dump.gapUs), static_cast<unsigned>(dump.minPulses));
        return;
    }
    if (strcmp(argv[0], "settings") == 0) {
        settings.forEach(
            [](const char *key, const char *value, void *) {
                ESP_LOGI(TAG, "  %s = %s", key, strstr(key, "password") ? "***" : value);
            },
            nullptr);
        return;
    }
#if CONFIG_RF32_RADIO_868
    if (strcmp(argv[0], "sauter") == 0 && argc >= 2) {
        const float temperature = argc >= 3 ? static_cast<float>(atof(argv[2])) : 19.0f;
        HeaterMode mode;
        ret = parseHeaterMode(argv[1], mode)
                  ? hub.send(protocols::Sauter::message(CONFIG_RF32_SAUTER_REMOTE_ID, mode, temperature))
                  : kInvalidParameters;
    }
#endif
    ESP_LOGI(TAG, "TX %s: %s (%d)", argv[0], ret == kSuccess ? "ok" : "failed", ret);
}

// Commands from the web page: HTTP server task, the hub and the settings under the lock
static void runLocked(char *line) {
    appLock();
    runCommand(line);
    appUnlock();
}

// The SuperMini has no USB-UART chip: its USB port is the USB-Serial-JTAG console (sdkconfig.defaults),
// unless the RFXtrx link takes it (sdkconfig.usb.defaults: the console moves to UART0).
static void consoleInit() {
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
    logInit();
    consoleInit();
    if (settingsFlash.init() != kSuccess || settings.load() != kSuccess) {
        ESP_LOGE(TAG, "No \"rf32\" settings partition: flash the partition table (idf.py flash)");
    }

    // Both chips share MISO: keep every CSn high before talking to the first one.
#if CONFIG_RF32_RADIO_868
    cs868.init(true);
#endif
#if CONFIG_RF32_RADIO_433
    cs433.init(true);
#endif

#if CONFIG_RF32_RADIO_868
    hub.add(sauter, radio868);
#endif
#if CONFIG_RF32_RADIO_433
    hub.add(somfy, radio433);
    hub.add(dio, radio433);
    hub.add(seamaid, radio433);
    hub.add(nexus, radio433);
    hub.add(rs8706w, radio433);
    hub.add(oregon, radio433);
    // PT2262 remotes: the most specific formats first, Pt2262 (any code) last
    hub.add(risingSun, radio433);
    hub.add(emw200, radio433);
    hub.add(energenie, radio433);
    hub.add(impuls, radio433);
    hub.add(arc, radio433);
    hub.add(elro, radio433);
    hub.add(pt2262, radio433);
    hub.add(lacrosse, radio433);
    hub.add(fineOffset, radio433);
    hub.add(homeEasy, radio433);
    hub.add(x10, radio433);
    hub.add(byron, radio433);
    hub.add(selectPlus, radio433);
    hub.add(hideki, radio433);
    hub.add(tx141, radio433);
    hub.add(f007th, radio433);
    hub.add(livolo, radio433);
#endif
    hub.setCallback(onMessage);
    if (hub.init() != kSuccess) {
        ESP_LOGE(TAG, "A radio failed to start, check the wiring (the others keep running)");
    }

    char ssid[33], password[65], hostname[33];
    wifiInit(webSetting(settings, "wifi_ssid", ssid, sizeof(ssid)),
             webSetting(settings, "wifi_password", password, sizeof(password)),
             webSetting(settings, "hostname", hostname, sizeof(hostname)));

    rfxtrx.setSettings(settings);  // Receiving modes saved by the host
#if CONFIG_RF32_RADIO_433
    rfxtrx.setSomfy(somfy);  // RFY list / erase remotes
#endif
    char value[Settings::kMaxValueLength + 1];
#if CONFIG_RF32_RFXTRX_SERVER
    rfxtrxPort.setPort(static_cast<uint16_t>(atoi(webSetting(settings, "rfxtrx_port", value, sizeof(value)))));
    const bool rfxtrxOn = rfxtrxPort.port() != 0;
#else
    const bool rfxtrxOn = true;
#endif
    if (rfxtrxOn && rfxtrx.init() != kSuccess) {
        ESP_LOGE(TAG, "RFXtrx link not started");
    }

    webInit(settings, runLocked);
    char uri[Settings::kMaxValueLength + 1], user[65], topic[65];
    mqttInit(webSetting(settings, "mqtt_uri", uri, sizeof(uri)), webSetting(settings, "mqtt_user", user, sizeof(user)),
             webSetting(settings, "mqtt_password", value, sizeof(value)),
             webSetting(settings, "mqtt_topic", topic, sizeof(topic)));

#if CONFIG_RF32_SAUTER_SEND_ON_BOOT
    const Result sent = hub.send(protocols::Sauter::message(CONFIG_RF32_SAUTER_REMOTE_ID, HeaterMode::Comfort,
                                                            CONFIG_RF32_SAUTER_BOOT_TEMPERATURE));
    ESP_LOGI(TAG, "Sauter comfort %d C: %s", CONFIG_RF32_SAUTER_BOOT_TEMPERATURE, sent == kSuccess ? "ok" : "failed");
#endif

    ESP_LOGI(TAG, "Listening. Commands: somfy <addr> up|down|stop|prog|toggle, dio <sender> <unit> on|off, "
                  "seamaid on|off|<code>, arc <house> <unit> on|off, pt2262 <code>, sauter <mode> <temp>, settings, "
                  "dump on [gap us] [min pulses] | off");
    while (true) {
        appLock();
        hub.poll();  // The 868 MHz CC1101 holds one packet: poll at least every 50 ms
        readConsole();
        char line[192];
        while (mqttReceive(line, sizeof(line))) {
            runCommand(line);
        }
        if (dump.enabled) {
            dump.poll();
        }
        if (rfxtrxOn) {
            rfxtrx.poll();
        }
        appUnlock();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
