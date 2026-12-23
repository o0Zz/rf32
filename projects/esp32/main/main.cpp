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
#include "led.h"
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

// Radios: built at boot from the "Hardware" web settings (function-local statics, no heap).
// Both CC1101 share the SPI bus (SCK, MOSI, MISO), each has its own CSn.
struct Spi {
    int sck, mosi, miso;
};

struct Radio868 {
    esp32::Pin cs;
    esp32::SpiTransport spi;
    radio::Cc1101 chip{spi};
    radio::Cc1101PacketRadio radio{chip};
    Radio868(const Spi &bus, int csPin) : cs(csPin), spi(SPI2_HOST, bus.sck, bus.mosi, bus.miso, cs) {}
};

struct Radio433 {
    esp32::Pin cs;
    esp32::SpiTransport spi;
    radio::Cc1101 chip{spi};
    esp32::PulseIo io;
    radio::Cc1101PulseRadio radio{chip, io};
    Radio433(const Spi &bus, int csPin, int gdo0, int gdo2)
        : cs(csPin), spi(SPI2_HOST, bus.sck, bus.mosi, bus.miso, cs), io(gdo0, gdo2) {}
};

static protocols::Sauter sauter;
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

static uint32_t rxCount = 0;  // Messages received, for the LED

static void onMessage(const Message &message, void *context) {
    (void) context;
    ++rxCount;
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
    if (strcmp(argv[0], "sauter") == 0 && argc >= 2) {
        const float temperature = argc >= 3 ? static_cast<float>(atof(argv[2])) : 19.0f;
        HeaterMode mode;
        ret = parseHeaterMode(argv[1], mode)
                  ? hub.send(protocols::Sauter::message(CONFIG_RF32_SAUTER_REMOTE_ID, mode, temperature))
                  : kInvalidParameters;
    }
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

// "Radios" card of the web Status tab (HTTP server task: reads plain values only)
static const char *radio433State = "not fitted";
static const char *radio868State = "not fitted";

static void radioStatus(char *json, size_t size) {
    snprintf(json, size,
             "\"Radios\":{\"433 MHz\":\"%s\",\"868 MHz\":\"%s\",\"Messages received\":\"%lu\","
             "\"Raw dump\":\"%s\"}",
             radio433State, radio868State, static_cast<unsigned long>(rxCount), dump.enabled ? "on" : "off");
}

static bool mqttOk() {
    return !mqttEnabled() || mqttConnected();
}

static int settingInt(const char *key) {
    char value[16];
    return atoi(webSetting(settings, key, value, sizeof(value)));
}

// Status LED: red = a radio failed, blinking blue = setup access point, blue = joining WiFi or MQTT,
// green = running. Goes dark for a moment on each received message.
static void updateLed(bool radioError) {
    static uint32_t lastRxCount = 0;
    static int64_t rxUntilUs = 0;
    const int64_t now = esp_timer_get_time();
    if (rxCount != lastRxCount) {
        lastRxCount = rxCount;
        rxUntilUs = now + 80000;
    }
    const WifiState wifi = wifiState();
    if (now < rxUntilUs) {
        ledSet(0, 0, 0);
    } else if (radioError) {
        ledSet(32, 0, 0);
    } else if (wifi == WifiState::AccessPoint) {
        ledSet(0, 0, (now / 500000) % 2 ? 32 : 0);
    } else if (wifi == WifiState::Joining || !mqttOk()) {
        ledSet(0, 0, 32);
    } else {
        ledSet(0, 24, 0);
    }
}

extern "C" void app_main(void) {
    logInit();
    consoleInit();
    if (settingsFlash.init() != kSuccess || settings.load() != kSuccess) {
        ESP_LOGE(TAG, "No \"rf32\" settings partition: flash the partition table (idf.py flash)");
    }
    ledInit(settingInt("led_pin"));

    // Radios from the "Hardware" settings. Both chips share MISO: every CSn high before the first transfer.
    const Spi bus{settingInt("pin_sck"), settingInt("pin_mosi"), settingInt("pin_miso")};
    Radio868 *r868 = nullptr;
    Radio433 *r433 = nullptr;
    if (settingInt("radio_868")) {
        static Radio868 radio(bus, settingInt("pin_cs_868"));
        r868 = &radio;
        r868->cs.init(true);
    }
    if (settingInt("radio_433")) {
        static Radio433 radio(bus, settingInt("pin_cs_433"), settingInt("pin_gdo0_433"), settingInt("pin_gdo2_433"));
        r433 = &radio;
        r433->cs.init(true);
    }
    if (r868) {
        hub.add(sauter, r868->radio);
    }
    if (r433) {
        radio::PulseRadio &radio = r433->radio;
        hub.add(somfy, radio);
        hub.add(dio, radio);
        hub.add(seamaid, radio);
        hub.add(nexus, radio);
        hub.add(rs8706w, radio);
        hub.add(oregon, radio);
        // PT2262 remotes: the most specific formats first, Pt2262 (any code) last
        hub.add(risingSun, radio);
        hub.add(emw200, radio);
        hub.add(energenie, radio);
        hub.add(impuls, radio);
        hub.add(arc, radio);
        hub.add(elro, radio);
        hub.add(pt2262, radio);
        hub.add(lacrosse, radio);
        hub.add(fineOffset, radio);
        hub.add(homeEasy, radio);
        hub.add(x10, radio);
        hub.add(byron, radio);
        hub.add(selectPlus, radio);
        hub.add(hideki, radio);
        hub.add(tx141, radio);
        hub.add(f007th, radio);
        hub.add(livolo, radio);
    }
    hub.setCallback(onMessage);
    const bool radioError = hub.init() != kSuccess;
    if (radioError) {
        ESP_LOGE(TAG, "A radio failed to start, check the wiring and the Hardware settings");
    }
    const char *state = radioError ? "fitted, start failed (see the logs)" : "running";
    radio433State = r433 ? state : radio433State;
    radio868State = r868 ? state : radio868State;

    char ssid[33], password[65], hostname[33];
    wifiInit(webSetting(settings, "wifi_ssid", ssid, sizeof(ssid)),
             webSetting(settings, "wifi_password", password, sizeof(password)),
             webSetting(settings, "hostname", hostname, sizeof(hostname)));

    rfxtrx.setSettings(settings);  // Receiving modes saved by the host
    rfxtrx.setSomfy(somfy);        // RFY list / erase remotes
#if CONFIG_RF32_RFXTRX_SERVER
    rfxtrxPort.setPort(static_cast<uint16_t>(settingInt("rfxtrx_port")));
    const bool rfxtrxOn = rfxtrxPort.port() != 0;
#else
    const bool rfxtrxOn = true;
#endif
    if (rfxtrxOn && rfxtrx.init() != kSuccess) {
        ESP_LOGE(TAG, "RFXtrx link not started");
    }

    webInit(settings, runLocked, radioStatus);
    char uri[Settings::kMaxValueLength + 1], user[65], topic[65], mqttPassword[65];
    mqttInit(webSetting(settings, "mqtt_uri", uri, sizeof(uri)), webSetting(settings, "mqtt_user", user, sizeof(user)),
             webSetting(settings, "mqtt_password", mqttPassword, sizeof(mqttPassword)),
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
        updateLed(radioError);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
