// rf32 ESP-IDF example: a 433 + 868 MHz gateway on the SuperMini carrier.
//
// - Registers every protocol on its radio and logs each received message as JSON (also sent to MQTT).
// - Web page on port 80 (web.h): status, settings (WiFi, MQTT, RFXtrx port), console, firmware update.
//   No WiFi configured or joined: access point "rf32-setup", page on http://192.168.4.1.
// - Commands from the serial console, the web console or MQTT <topic>/tx, one per line:
//     somfy <address hex> up|down|stop|prog|toggle  e.g. somfy 1A2B3C toggle (gate)
//     dio <sender hex> <unit> on|off              e.g. dio C33C12 0 on
//     seamaid on|off|<code hex>                   e.g. seamaid 21
//     arc <house A-P> <unit 1-16> on|off          e.g. arc C 3 on
//     pt2262 <code hex>                           e.g. pt2262 ABCDE2
//     sauter <remote hex> off|comfort|eco|boost [temperature]  e.g. sauter 4AB507 comfort 21
//     sauter learn [seconds] | sauter remove <remote hex> | sauter name <remote hex> <name>
//                                                 duplicates of Sauter remotes (press the remote while learning)
//     rssi [seconds]                              868 MHz signal strength each second (diagnostic)
//     sweep [range] [step] [s] [center] (kHz)     868 MHz frequency sweep while a remote is pressed
//     status (or info)                            version, uptime, WiFi, IP, MQTT, radios, memory
//     settings                                    lists the stored settings (Somfy rolling codes, ...)
//     set <key> [value] | restart                 changes a setting, e.g. set wifi_ssid My network
//     dump on [gap us] [min pulses] | dump off    prints every burst of raw pulses (unknown remotes)
//                                                 and every 868 MHz packet in hex
//     {"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}
//                                                 any message as JSON, as an MQTT gateway would get it
// - "RFXtrx link" in menuconfig: the RFXtrx protocol (rf32/bridge/rfxtrx.h) on WiFi (TCP server, port set
//   on the web page), on the USB port or on UART pins. Home Assistant adds the gateway as an RFXCOM (network or serial) and gets the ARC,
//   AC, Lighting4, RFY and sensor messages.

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "rf32/bridge/home_assistant.h"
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
#include "rf32/protocols/blyss.h"
#include "rf32/protocols/byron_sx.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/chacon_emw200.h"
#include "rf32/protocols/dooya.h"
#include "rf32/protocols/elro_ab400d.h"
#include "rf32/protocols/energenie5.h"
#include "rf32/protocols/energenie_ener002.h"
#include "rf32/protocols/fine_offset_wh2.h"
#include "rf32/protocols/hideki.h"
#include "rf32/protocols/homeeasy_eu.h"
#include "rf32/protocols/kambrook.h"
#include "rf32/protocols/impuls.h"
#include "rf32/protocols/lacrosse_tx.h"
#include "rf32/protocols/lacrosse_tx141.h"
#include "rf32/protocols/lightwave_rf.h"
#include "rf32/protocols/livolo.h"
#include "rf32/protocols/maverick_et73x.h"
#include "rf32/protocols/nexus.h"
#include "rf32/protocols/oregon.h"
#include "rf32/protocols/oregon_v1.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/rising_sun.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/select_plus.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/protocols/x10.h"
#include "rf32/protocols/wt450.h"
#include "rf32/protocols/x10_security.h"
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
// Home Assistant MQTT discovery: climates, switches and sensors of the enabled protocols
static bridge::HomeAssistant homeAssistant(
    hub, [](const char *topic, const char *payload, bool retain, void *) { mqttPublishTo(topic, payload, retain); });
static bool homeAssistantOn = false;
// Settings (Somfy rolling codes, web settings) in the "rf32" partition of partitions.csv
static esp32::PartitionFlash settingsFlash("rf32");
static FlashSettings settings(settingsFlash);

// Radios (pins in menuconfig). A radio starts when one of its protocols is enabled (hub.init()).
static esp32::Pin cs868(CONFIG_RF32_PIN_CS_868);
static esp32::SpiTransport spi868(SPI2_HOST, CONFIG_RF32_PIN_SCK, CONFIG_RF32_PIN_MOSI, CONFIG_RF32_PIN_MISO, cs868);
static radio::Cc1101 cc868(spi868);
static radio::Cc1101PacketRadio radio868(cc868);
static esp32::Pin cs433(CONFIG_RF32_PIN_CS_433);
static esp32::SpiTransport spi433(SPI2_HOST, CONFIG_RF32_PIN_SCK, CONFIG_RF32_PIN_MOSI, CONFIG_RF32_PIN_MISO, cs433);
static radio::Cc1101 cc433(spi433);
static esp32::PulseIo pins433(CONFIG_RF32_PIN_GDO0_433, CONFIG_RF32_PIN_GDO2_433);
static radio::Cc1101PulseRadio radio433(cc433, pins433);

static protocols::Sauter sauter(&settings);  // Duplicated remotes in the settings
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
static protocols::X10Security x10Security;
static protocols::Wt450 wt450;
static protocols::MaverickEt73x maverick;
static protocols::LightwaveRf lightwave;
static protocols::Blyss blyss;
static protocols::OregonV1 oregonV1;
static protocols::Kambrook kambrook;
static protocols::Dooya dooya;
static protocols::ByronSx byron;
static protocols::ElroAb400d elro;
static protocols::Impuls impuls;
static protocols::ChaconEmw200 emw200;
static protocols::RisingSun risingSun;
static protocols::Energenie5 energenie;
static protocols::EnergenieEner002 ener002;
static protocols::Hideki hideki;
static protocols::LaCrosseTx141 tx141;
static protocols::AmbientF007th f007th;
static protocols::Livolo livolo;
static protocols::SelectPlus selectPlus;

// 433 MHz protocols in registration order: a frame is reported by the first one that decodes it.
// PT2262 remotes: the most specific formats first, Pt2262 (any code) last.
static protocols::PulseProtocol *const kPulseProtocols[] = {
    &somfy, &dio,  &seamaid, &nexus, &rs8706w,    &oregon, &risingSun, &emw200, &energenie, &ener002, &impuls,
    &arc,   &elro, &pt2262,  &lacrosse, &fineOffset, &homeEasy, &x10,  &x10Security, &byron, &selectPlus,
    &hideki, &tx141, &f007th, &livolo, &wt450, &maverick, &lightwave, &blyss, &oregonV1, &kambrook, &dooya,
};

// Protocols switched off on the web page: bit (1 << ProtocolId), hex in the "protocols_off" setting.
// New protocols start enabled.
static uint64_t disabledProtocols = 0;

static bool enabled(const protocols::Protocol &protocol) {
    return !(disabledProtocols >> static_cast<uint8_t>(protocol.id()) & 1);
}

// status: the Status tab of the web page (version, uptime, WiFi, IP, MQTT, radios, memory), one line per
// value. The JSON is groups of string values: {"Group":{"Key":"value",...},...}.
static void printStatus() {
    static char json[1536];
    webStatus(json, sizeof(json));
    char key[40] = "";
    char value[128] = "";
    char *out = nullptr;  // String being read, nullptr between strings
    size_t length = 0;
    size_t capacity = 0;
    int depth = 0;
    bool readingValue = false;
    for (const char *c = json; *c; ++c) {
        if (out) {
            if (*c == '\\' && c[1]) {
                ++c;
            } else if (*c == '"') {
                out[length] = '\0';
                if (depth == 1) {
                    ESP_LOGI(TAG, "%s", key);
                } else if (readingValue) {
                    ESP_LOGI(TAG, "  %-14s %s", key, value);
                }
                out = nullptr;
                continue;
            }
            if (length + 1 < capacity) {
                out[length++] = *c;
            }
            continue;
        }
        switch (*c) {
            case '{': ++depth; readingValue = false; break;
            case '}': --depth; break;
            case ',': readingValue = false; break;
            case ':': readingValue = true; break;
            case '"':
                out = readingValue ? value : key;
                capacity = readingValue ? sizeof(value) : sizeof(key);
                length = 0;
                break;
            default: break;
        }
    }
}

// Name shown on the web page for a Somfy remote
static void somfyNameKey(uint32_t address, char (&key)[16]) {
    snprintf(key, sizeof(key), "name_rts_%06lX", static_cast<unsigned long>(address & 0xFFFFFF));
}

// Name shown on the web page for a Sauter remote
static void sauterNameKey(uint32_t remote, char (&key)[20]) {
    snprintf(key, sizeof(key), "name_sauter_%06lX", static_cast<unsigned long>(remote & 0xFFFFFF));
}

// Last mode each Sauter heater acknowledged (web page), by remote
struct HeaterState {
    uint32_t remote;
    HeaterMode mode;
};
static HeaterState heaterStates[8];

static uint32_t rxCount = 0;  // Messages received, for the LED

static void onMessage(const Message &message, void *context) {
    (void) context;
    ++rxCount;
    if (message.protocol == ProtocolId::Sauter && message.unit == protocols::Sauter::kUnitAck) {
        HeaterState *slot = &heaterStates[0];
        for (HeaterState &state : heaterStates) {
            if (state.remote == message.address || state.remote == 0) {
                slot = &state;
                break;
            }
        }
        *slot = {message.address, message.heaterMode};
    }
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

// Raw packet dump: every packet the packet radios (868 MHz) receive, decoded or not, in hex.
static void onPacket(const protocols::PacketProtocol &protocol, const radio::Packet &packet, void *context) {
    (void) context;
    char line[64 + radio::kMaxPacketSize * 3];
    int length = snprintf(line, sizeof(line), "PKT %s %u bytes, rssi %d dBm, lqi %u:", protocol.name(),
                          static_cast<unsigned>(packet.length), packet.rssiDbm, static_cast<unsigned>(packet.lqi));
    for (size_t i = 0; i < packet.length; ++i) {
        length += snprintf(line + length, sizeof(line) - length, " %02X", packet.data[i]);
    }
    logLine(line);
}

// Sync words the 868 MHz radio detected: its GDO0 rises on each one (IOCFG0 = 0x06), even when the packet
// is then dropped (length filter). Read by the rssi and sweep commands.
static volatile uint32_t syncCount = 0;

static void IRAM_ATTR onSync(void *) {
    syncCount = syncCount + 1;
}

static void syncCounterInit() {
    static bool done = false;
    if (done) {
        return;
    }
    done = true;
    const gpio_num_t pin = static_cast<gpio_num_t>(CONFIG_RF32_PIN_GDO0_868);
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    gpio_set_intr_type(pin, GPIO_INTR_POSEDGE);
    const esp_err_t err = gpio_install_isr_service(0);
    if ((err == ESP_OK || err == ESP_ERR_INVALID_STATE) && gpio_isr_handler_add(pin, onSync, nullptr) == ESP_OK) {
        gpio_intr_enable(pin);
    } else {
        ESP_LOGE(TAG, "GDO0 868 interrupt not installed");
    }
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
        ESP_LOGI(TAG, "TX %s: %s (%d)", line, ret == kSuccess ? "ok" : "failed", ret);
        return;
    }

    // somfy add <address hex | new> [name]: a virtual remote, next rolling code 1, then pair it (prog)
    unsigned long address = 0;
    char word[8] = "";
    int nameAt = 0;
    if (sscanf(line, "somfy add %7s %n", word, &nameAt) == 1) {
        if (strcmp(word, "new") == 0) {
            char used[12];
            do {
                address = esp_random() & 0xFFFFFF;
                protocols::SomfyRts::settingsKey(address, used);
            } while (address == 0 || settings.has(used));
        } else {
            address = strtoul(word, nullptr, 16) & 0xFFFFFF;
        }
        char key[16];
        somfyNameKey(address, key);
        Result ret = somfy.setNextRollingCode(address, somfy.nextRollingCode(address));
        if (ret == kSuccess) {
            ret = settings.set(key, nameAt > 0 ? line + nameAt : "");
        }
        ESP_LOGI(TAG, "Somfy remote %06lX added: %s (%d)", address, ret == kSuccess ? "ok" : "failed", ret);
        return;
    }
    if (sscanf(line, "somfy remove %lx", &address) == 1) {
        char key[16];
        somfyNameKey(address, key);
        settings.remove(key);
        const Result ret = somfy.forget(address);
        ESP_LOGI(TAG, "Somfy remote %06lX removed: %s (%d)", address, ret == kSuccess ? "ok" : "failed", ret);
        return;
    }
    // sauter name <remote hex> <name>: name shown on the web page
    if (sscanf(line, "sauter name %lx %n", &address, &nameAt) == 1) {
        char key[20];
        sauterNameKey(address, key);
        const Result ret = settings.set(key, nameAt > 0 ? line + nameAt : "");
        homeAssistant.announce(protocols::Sauter::message(address, HeaterMode::Off));  // New name in Home Assistant
        ESP_LOGI(TAG, "Sauter remote %06lX named: %s (%d)", address, ret == kSuccess ? "ok" : "failed", ret);
        return;
    }
    // set <key> [value]: any setting (WiFi from the USB console: set wifi_ssid ..., set wifi_password ...),
    // the value is the rest of the line (spaces kept), empty removes it. Applied at the next restart.
    char key[Settings::kMaxKeyLength + 1];
    int valueAt = 0;
    if (strncmp(line, "set ", 4) == 0 && sscanf(line + 4, "%31s %n", key, &valueAt) == 1) {
        const char *value = valueAt > 0 ? line + 4 + valueAt : "";
        const Result ret = *value ? settings.set(key, value) : settings.remove(key);
        ESP_LOGI(TAG, "%s %s: %s (%d), restart to apply", *value ? "set" : "removed", key,
                 ret == kSuccess ? "ok" : "failed", ret);
        return;
    }
    if (strcmp(line, "restart") == 0) {
        ESP_LOGI(TAG, "Restarting");
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_restart();
    }
    // protocols <hex>: protocols switched off (bit per ProtocolId), applied at the next restart
    unsigned long long mask = 0;
    if (sscanf(line, "protocols %llx", &mask) == 1) {
        char text[20];
        snprintf(text, sizeof(text), "%llx", mask);
        const Result ret = settings.set("protocols_off", text);
        ESP_LOGI(TAG, "Protocols switched off: %s, restart to apply (%d)", text, ret);
        return;
    }

    char *argv[6] = {};
    int argc = 0;
    for (char *token = strtok(line, " \t\r\n"); token && argc < 6; token = strtok(nullptr, " \t\r\n")) {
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
        hub.setPacketCallback(dump.enabled ? onPacket : nullptr);
        ESP_LOGI(TAG, "dump %s (gap %lu us, min %u pulses)", dump.enabled ? "on" : "off",
                 static_cast<unsigned long>(dump.gapUs), static_cast<unsigned>(dump.minPulses));
        return;
    }
    // rssi [seconds]: 868 MHz signal strength, min / max over each second, and the radio state.
    // Blocks the console, keeps receiving (diagnostic): press a remote and watch the max rise.
    if (strcmp(argv[0], "rssi") == 0) {
        const unsigned seconds = argc >= 2 ? strtoul(argv[1], nullptr, 10) : 10;
        syncCounterInit();
        for (unsigned s = 0; s < seconds; ++s) {
            const uint32_t syncs = syncCount;
            int16_t low = 200, high = -200, dbm = 0;
            const int64_t end = esp_timer_get_time() + 1000000;
            while (esp_timer_get_time() < end) {
                if (cc868.readRssi(dbm) == kSuccess) {
                    low = dbm < low ? dbm : low;
                    high = dbm > high ? dbm : high;
                }
                hub.poll();  // Reads received packets: the chip stays IDLE after a packet until then
                vTaskDelay(1);
            }
            ESP_LOGI(TAG, "rssi 868: min %d max %d dBm, %lu sync words, state 0x%02X", low, high,
                     static_cast<unsigned long>(syncCount - syncs), cc868.state());
        }
        return;
    }
    // sweep [range kHz] [step kHz] [seconds per step] [center kHz]: shifts the 868 MHz receive frequency from
    // center - range to center + range around the protocol frequency while a remote is pressed, and reports the packets heard at
    // each step with the offset the demodulator measured. Finds a crystal offset between two radios.
    if (strcmp(argv[0], "sweep") == 0) {
        const int range = argc >= 2 ? atoi(argv[1]) : 150;
        const int step = argc >= 3 && atoi(argv[2]) > 0 ? atoi(argv[2]) : 25;
        const unsigned seconds = argc >= 4 ? strtoul(argv[3], nullptr, 10) : 3;
        const int center = argc >= 5 ? atoi(argv[4]) : 0;
        static int sweepOffsetKhz = 0;
        static unsigned sweepPackets = 0;
        hub.setPacketCallback(
            [](const protocols::PacketProtocol &protocol, const radio::Packet &packet, void *) {
                int32_t estimate = 0;
                cc868.readFrequencyOffset(estimate);
                ++sweepPackets;
                char line[64 + radio::kMaxPacketSize * 3];
                int length = snprintf(line, sizeof(line), "PKT %s at %+d kHz, rssi %d dBm, lqi %u, freqest %+ld Hz:",
                                      protocol.name(), sweepOffsetKhz, packet.rssiDbm,
                                      static_cast<unsigned>(packet.lqi), static_cast<long>(estimate));
                for (size_t i = 0; i < packet.length; ++i) {
                    length += snprintf(line + length, sizeof(line) - length, " %02X", packet.data[i]);
                }
                logLine(line);
            });
        syncCounterInit();
        for (int offset = center - range; offset <= center + range; offset += step) {
            sweepOffsetKhz = offset;
            sweepPackets = 0;
            const uint32_t syncs = syncCount;
            cc868.setFrequency(static_cast<uint32_t>(static_cast<int32_t>(sauter.frequencyHz()) + offset * 1000));
            int16_t high = -200, dbm = 0;
            const int64_t end = esp_timer_get_time() + static_cast<int64_t>(seconds) * 1000000;
            while (esp_timer_get_time() < end) {
                if (cc868.readRssi(dbm) == kSuccess && dbm > high) {
                    high = dbm;
                }
                hub.poll();
                vTaskDelay(1);
            }
            ESP_LOGI(TAG, "sweep %+d kHz: rssi max %d dBm, %lu sync words, %u packets", offset, high,
                     static_cast<unsigned long>(syncCount - syncs), sweepPackets);
        }
        cc868.setFrequency(sauter.frequencyHz());
        hub.setPacketCallback(dump.enabled ? onPacket : nullptr);
        return;
    }
    if (strcmp(argv[0], "status") == 0 || strcmp(argv[0], "info") == 0) {
        printStatus();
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
    if (strcmp(argv[0], "sauter") == 0 && argc >= 2 && strcmp(argv[1], "learn") == 0) {
        const unsigned seconds = argc >= 3 ? strtoul(argv[2], nullptr, 10) : 60;
        sauter.learn(seconds * 1000);
        ESP_LOGI(TAG, "Sauter: learning for %u s, press a button on the remote", seconds);
        return;
    }
    if (strcmp(argv[0], "sauter") == 0 && argc == 3 && strcmp(argv[1], "remove") == 0) {
        const uint32_t remote = strtoul(argv[2], nullptr, 16);
        char key[20];
        sauterNameKey(remote, key);
        settings.remove(key);
        homeAssistant.forget(protocols::Sauter::message(remote, HeaterMode::Off));  // While still learned
        ret = sauter.forget(remote);
        ESP_LOGI(TAG, "Sauter remote %06lX removed: %s (%d)", static_cast<unsigned long>(remote),
                 ret == kSuccess ? "ok" : "failed", ret);
        return;
    }
    if (strcmp(argv[0], "sauter") == 0 && argc >= 3) {
        const float temperature = argc >= 4 ? static_cast<float>(atof(argv[3])) : 19.0f;
        HeaterMode mode;
        ret = parseHeaterMode(argv[2], mode)
                  ? hub.send(protocols::Sauter::message(strtoul(argv[1], nullptr, 16), mode, temperature))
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
static const char *radio433State = "off (no protocol enabled)";
static const char *radio868State = "off (no protocol enabled)";

static void radioStatus(char *json, size_t size) {
    snprintf(json, size,
             "\"Radios\":{\"433 MHz\":\"%s\",\"868 MHz\":\"%s\",\"Messages received\":\"%lu\","
             "\"Raw dump\":\"%s\"}",
             radio433State, radio868State, static_cast<unsigned long>(rxCount), dump.enabled ? "on" : "off");
}

// Appends printf-style text.
static void append(char *out, size_t size, const char *format, ...) {
    const size_t length = strlen(out);
    va_list args;
    va_start(args, format);
    vsnprintf(out + length, size - length, format, args);
    va_end(args);
}

// One protocol of /api/protocols: what the web page needs for its list and test form.
static void protocolJson(const protocols::Protocol &protocol, char *json, size_t size) {
    const protocols::Capabilities caps = protocol.capabilities();
    append(json, size,
           "%s{\"id\":%u,\"name\":\"%s\",\"mhz\":%.2f,\"enabled\":%s,\"minAddress\":%lu,\"maxAddress\":%lu,"
           "\"minUnit\":%u,\"maxUnit\":%u,\"commands\":[",
           json[1] ? "," : "", static_cast<unsigned>(protocol.id()), protocol.name(), protocol.frequencyHz() / 1e6,
           enabled(protocol) ? "true" : "false", static_cast<unsigned long>(caps.minAddress),
           static_cast<unsigned long>(caps.maxAddress), caps.minUnit, caps.maxUnit);
    const char *separator = "";
    for (uint8_t c = 0; c < 16; ++c) {
        if (caps.commands >> c & 1) {
            append(json, size, "%s\"%s\"", separator, commandName(static_cast<Command>(c)));
            separator = ",";
        }
    }
    append(json, size, "]}");
}

// GET /api/protocols, /api/somfy and /api/sauter of the web page (HTTP server task, under the lock)
static void appJson(const char *name, char *json, size_t size) {
    if (strcmp(name, "protocols") == 0) {
        append(json, size, "[");
        protocolJson(sauter, json, size);
        for (const protocols::PulseProtocol *protocol : kPulseProtocols) {
            protocolJson(*protocol, json, size);
        }
        append(json, size, "]");
    } else if (strcmp(name, "sauter") == 0) {
        struct Context {
            char *json;
            size_t size;
            bool first;
        } context{json, size, true};
        append(json, size, "{\"learning\":%s,\"learned\":\"%06lX\",\"remotes\":[",
               sauter.learning() ? "true" : "false", static_cast<unsigned long>(sauter.lastLearned()));
        sauter.forEachRemote(
            [](uint32_t remote, uint16_t heater, void *data) {
                Context &c = *static_cast<Context *>(data);
                char key[20];
                char label[Settings::kMaxValueLength + 1] = "";
                sauterNameKey(remote, key);
                settings.get(key, label, sizeof(label));
                const char *state = "-";
                for (const HeaterState &s : heaterStates) {
                    state = s.remote == remote ? heaterModeName(s.mode) : state;
                }
                append(c.json, c.size, "%s{\"remote\":\"%06lX\",\"heater\":\"%04X\",\"state\":\"%s\",\"name\":\"",
                       c.first ? "" : ",", static_cast<unsigned long>(remote), heater, state);
                jsonString(c.json, c.size - 8, label);
                append(c.json, c.size, "\"}");
                c.first = false;
            },
            &context);
        append(json, size, "]}");
    } else if (strcmp(name, "somfy") == 0) {
        struct Context {
            char *json;
            size_t size;
        } context{json, size};
        append(json, size, "[");
        somfy.forEachRemote(
            [](uint32_t address, uint16_t nextCode, void *data) {
                Context &c = *static_cast<Context *>(data);
                char key[16];
                char label[Settings::kMaxValueLength + 1] = "";
                somfyNameKey(address, key);
                settings.get(key, label, sizeof(label));
                append(c.json, c.size, "%s{\"address\":\"%06lX\",\"next\":%u,\"name\":\"", c.json[1] ? "," : "",
                       static_cast<unsigned long>(address), nextCode);
                jsonString(c.json, c.size - 4, label);
                append(c.json, c.size, "\"}");
            },
            &context);
        append(json, size, "]");
    }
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
    ledInit(CONFIG_RF32_PIN_LED);

    // Protocols enabled on the web page. Both chips share MISO: every CSn high before the first transfer.
    char off[20] = "0";
    settings.get("protocols_off", off, sizeof(off));
    disabledProtocols = strtoull(off, nullptr, 16);
    cs868.init(true);
    cs433.init(true);
    if (enabled(sauter)) {
        hub.add(sauter, radio868);
    }
    for (protocols::PulseProtocol *protocol : kPulseProtocols) {
        if (enabled(*protocol)) {
            hub.add(*protocol, radio433);
        }
    }
    hub.setCallback(onMessage);
    const bool radioError = hub.init() != kSuccess;
    if (radioError) {
        ESP_LOGE(TAG, "A radio failed to start, check the wiring");
    }
    const auto state = [](ProtocolId id) { return hub.ready(id) ? "running" : "start failed (see the logs)"; };
    radio868State = hub.supports(ProtocolId::Sauter) ? state(ProtocolId::Sauter) : radio868State;
    for (const protocols::PulseProtocol *protocol : kPulseProtocols) {
        radio433State = enabled(*protocol) ? state(protocol->id()) : radio433State;
    }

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

    webInit(settings, runLocked, radioStatus, appJson);
    char uri[Settings::kMaxValueLength + 1], user[65], topic[65], mqttPassword[65], prefix[33];
    homeAssistantOn = settingInt("ha_discovery") != 0;
    if (homeAssistantOn) {
        homeAssistant.setTopics(webSetting(settings, "mqtt_topic", topic, sizeof(topic)),
                                webSetting(settings, "ha_prefix", prefix, sizeof(prefix)));
        homeAssistant.setNames(
            [](const Message &device, char *name, size_t size, void *) {
                char key[20];
                if (device.protocol != ProtocolId::Sauter) {
                    return false;
                }
                sauterNameKey(device.address, key);
                return settings.get(key, name, size) == kSuccess;
            });
        hub.addListener(homeAssistant);
        mqttSubscribe(homeAssistant.commandFilter());
    }
    mqttInit(webSetting(settings, "mqtt_uri", uri, sizeof(uri)), webSetting(settings, "mqtt_user", user, sizeof(user)),
             webSetting(settings, "mqtt_password", mqttPassword, sizeof(mqttPassword)),
             webSetting(settings, "mqtt_topic", topic, sizeof(topic)));

    ESP_LOGI(TAG, "Listening. Commands: somfy <addr> up|down|stop|prog|toggle, dio <sender> <unit> on|off, "
                  "seamaid on|off|<code>, arc <house> <unit> on|off, pt2262 <code>, sauter <remote> <mode> <temp>, sauter learn, settings, "
                  "dump on [gap us] [min pulses] | off");
    while (true) {
        appLock();
        hub.poll();  // The 868 MHz CC1101 holds one packet: poll at least every 50 ms
        readConsole();
        char mqttTopic[96];
        char line[192];
        while (mqttReceive(mqttTopic, sizeof(mqttTopic), line, sizeof(line))) {
            if (strcmp(mqttTopic, mqttCommandTopic()) == 0) {
                runCommand(line);
            } else if (homeAssistantOn && !homeAssistant.command(mqttTopic, line)) {
                ESP_LOGW(TAG, "Home Assistant: unknown command %s = %s", mqttTopic, line);
            }
        }
        if (mqttJustConnected() && homeAssistantOn) {
            homeAssistant.connected();  // Gateway and known devices, then the learned heaters
            sauter.forEachRemote(
                [](uint32_t remote, uint16_t, void *) {
                    homeAssistant.announce(protocols::Sauter::message(remote, HeaterMode::Off));
                },
                nullptr);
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
