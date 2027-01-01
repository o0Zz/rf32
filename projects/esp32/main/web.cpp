#include "web.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "mqtt_link.h"
#include "network.h"
#include "web_page.h"

using rf32::Settings;

static const char *TAG = "web";

// Settings shown on the web page, one tab per group. A new setting is one line here.
// Types: 't' text, 'p' password (never sent to the browser, never printed), 'n' number, 'b' on/off ("1"/"0").
struct WebField {
    const char *group;
    const char *key;
    const char *label;
    char type;
    const char *defaultValue;
};
static const WebField kWebFields[] = {
    {"WiFi", "wifi_ssid", "Network (empty: setup access point rf32-setup)", 't', ""},
    {"WiFi", "wifi_password", "Password", 'p', ""},
    {"WiFi", "hostname", "Hostname", 't', "rf32"},
    {"MQTT", "mqtt_uri", "Broker (mqtt://host:1883, empty: no MQTT)", 't', ""},
    {"MQTT", "mqtt_user", "User", 't', ""},
    {"MQTT", "mqtt_password", "Password", 'p', ""},
    {"MQTT", "mqtt_topic", "Topic (<topic>/rx, <topic>/tx, <topic>/status)", 't', "rf32"},
    {"MQTT", "ha_discovery", "Home Assistant discovery (heaters, switches and sensors of the enabled protocols)", 'b',
     "1"},
    {"MQTT", "ha_prefix", "Home Assistant discovery prefix", 't', "homeassistant"},
    {"Login", "web_user", "User of this web page", 't', "admin"},
    {"Login", "web_password", "Password of this web page (default admin: change it)", 'p', "admin"},
    {"RFXCOM", "rfxtrx_port", "TCP port of the RFXCOM emulation (Home Assistant RFXCOM integration, 0: off)", 'n',
     "10001"},
};

static const WebField *findField(const char *key) {
    for (const WebField &field : kWebFields) {
        if (strcmp(field.key, key) == 0) {
            return &field;
        }
    }
    return nullptr;
}

const char *webSetting(const Settings &settings, const char *key, char *out, size_t size) {
    if (settings.get(key, out, size) != rf32::kSuccess) {
        const WebField *field = findField(key);
        snprintf(out, size, "%s", field ? field->defaultValue : "");
    }
    return out;
}

// --- Logs: ring buffer fed by ESP_LOG and logLine() ---

static char logRing[32 * 1024];
static size_t logHead = 0;  // Next byte written
static bool logFull = false;
static SemaphoreHandle_t logMutex = nullptr;
static vprintf_like_t logPrevious = nullptr;

static void logAppend(const char *text, size_t length) {
    if (!logMutex) {
        return;
    }
    xSemaphoreTake(logMutex, portMAX_DELAY);
    while (length > 0) {
        const size_t chunk = length < sizeof(logRing) - logHead ? length : sizeof(logRing) - logHead;
        memcpy(logRing + logHead, text, chunk);
        text += chunk;
        length -= chunk;
        logHead += chunk;
        if (logHead == sizeof(logRing)) {
            logHead = 0;
            logFull = true;
        }
    }
    xSemaphoreGive(logMutex);
}

static int logVprintf(const char *format, va_list args) {
    char line[256];
    va_list copy;
    va_copy(copy, args);
    int length = vsnprintf(line, sizeof(line), format, copy);
    va_end(copy);
    if (length >= static_cast<int>(sizeof(line))) {
        length = sizeof(line) - 1;
        line[length - 1] = '\n';
    }
    if (length > 0) {
        logAppend(line, length);
    }
    return logPrevious(format, args);
}

void logInit() {
    logMutex = xSemaphoreCreateMutex();
    logPrevious = esp_log_set_vprintf(logVprintf);
}

void logLine(const char *text) {
    printf("%s\n", text);
    logAppend(text, strlen(text));
    logAppend("\n", 1);
}

// --- Application lock ---

static SemaphoreHandle_t appMutex = xSemaphoreCreateMutex();

void appLock() {
    xSemaphoreTake(appMutex, portMAX_DELAY);
}

void appUnlock() {
    xSemaphoreGive(appMutex);
}

// --- HTTP ---

static Settings *webSettings = nullptr;
static void (*runCommand)(char *line) = nullptr;
static void (*appStatus)(char *json, size_t size) = nullptr;
static void (*appJson)(const char *name, char *json, size_t size) = nullptr;

// Reads the request body (terminated). False when it does not fit.
static bool readBody(httpd_req_t *req, char *body, size_t size) {
    if (req->content_len >= size) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Too long");
        return false;
    }
    size_t received = 0;
    while (received < req->content_len) {
        const int count = httpd_req_recv(req, body + received, req->content_len - received);
        if (count <= 0) {
            return false;
        }
        received += count;
    }
    body[received] = '\0';
    return true;
}

void jsonString(char *out, size_t size, const char *text) {
    size_t length = strlen(out);
    for (const char *c = text; *c && length + 3 < size; ++c) {
        if (*c == '"' || *c == '\\') {
            out[length++] = '\\';
        }
        out[length++] = static_cast<unsigned char>(*c) < 0x20 ? ' ' : *c;
    }
    out[length] = '\0';
}

static void restartSoon(httpd_req_t *req, const char *text) {
    httpd_resp_sendstr(req, text);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

// --- Login: HTTP basic authentication on every URL ---

// Compares without stopping at the first difference (no timing hint).
static bool sameText(const char *a, const char *b) {
    const size_t length = strlen(a);
    const size_t other = strlen(b);
    unsigned char diff = length != other;
    for (size_t i = 0; i < length; ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ (i < other ? b[i] : 0));
    }
    return diff == 0;
}

// True when the request carries the user and password of the settings.
static bool loggedIn(httpd_req_t *req) {
    char header[384];  // Base64 of the longest user and password
    if (httpd_req_get_hdr_value_str(req, "Authorization", header, sizeof(header)) != ESP_OK ||
        strncmp(header, "Basic ", 6) != 0) {
        return false;
    }
    unsigned char decoded[272];
    size_t length = 0;
    if (mbedtls_base64_decode(decoded, sizeof(decoded) - 1, &length,
                              reinterpret_cast<const unsigned char *>(header + 6), strlen(header + 6)) != 0) {
        return false;
    }
    decoded[length] = '\0';
    char *password = strchr(reinterpret_cast<char *>(decoded), ':');
    if (!password) {
        return false;
    }
    *password++ = '\0';
    char user[Settings::kMaxValueLength + 1];
    char expected[Settings::kMaxValueLength + 1];
    appLock();
    webSetting(*webSettings, "web_user", user, sizeof(user));
    webSetting(*webSettings, "web_password", expected, sizeof(expected));
    appUnlock();
    const bool ok = sameText(reinterpret_cast<char *>(decoded), user) & sameText(password, expected);
    memset(decoded, 0, sizeof(decoded));
    memset(expected, 0, sizeof(expected));
    return ok;
}

// Every route goes through here; the real handler is in user_ctx.
static esp_err_t guarded(httpd_req_t *req) {
    if (!loggedIn(req)) {
        httpd_resp_set_status(req, "401 Unauthorized");
        httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"rf32\", charset=\"UTF-8\"");
        return httpd_resp_sendstr(req, "Login required");
    }
    return reinterpret_cast<esp_err_t (*)(httpd_req_t *)>(req->user_ctx)(req);
}

static bool defaultLogin() {
    char user[Settings::kMaxValueLength + 1];
    char password[Settings::kMaxValueLength + 1];
    webSetting(*webSettings, "web_user", user, sizeof(user));
    webSetting(*webSettings, "web_password", password, sizeof(password));
    return strcmp(user, "admin") == 0 && strcmp(password, "admin") == 0;
}

static esp_err_t getPage(httpd_req_t *req) {
    return httpd_resp_send(req, kWebPage, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t getFavicon(httpd_req_t *req) {
    httpd_resp_set_type(req, "image/svg+xml");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    return httpd_resp_send(req, kFavicon, HTTPD_RESP_USE_STRLEN);
}

// Appends printf-style text.
static void append(char *out, size_t size, const char *format, ...) {
    const size_t length = strlen(out);
    va_list args;
    va_start(args, format);
    vsnprintf(out + length, size - length, format, args);
    va_end(args);
}

static const char *resetReason() {
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restart";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    default: return "other";
    }
}

// {"group": {"name": "value", ...}, ...}: one card per group on the Status tab.
void webStatus(char *json, size_t size) {
    json[0] = '\0';
    char text[96] = "";
    const esp_app_desc_t *app = esp_app_get_description();
    const uint32_t uptime = static_cast<uint32_t>(esp_timer_get_time() / 1000000);
    append(json, size,
           "{\"Gateway\":{\"Version\":\"%s\",\"Built\":\"%s %s\",\"ESP-IDF\":\"%s\",\"Uptime\":\"%lud %02luh %02lum\","
           "\"Last restart\":\"%s\",\"Web login\":\"%s\"}",
           app->version, app->date, app->time, app->idf_ver, static_cast<unsigned long>(uptime / 86400),
           static_cast<unsigned long>(uptime / 3600 % 24), static_cast<unsigned long>(uptime / 60 % 60), resetReason(),
           defaultLogin() ? "admin / admin: change it (Login tab)" : "custom");

    wifi_ap_record_t ap = {};
    const WifiState wifi = wifiState();
    if (wifi == WifiState::AccessPoint) {
        snprintf(text, sizeof(text), "setup access point rf32-setup");
    } else if (wifi == WifiState::Connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        jsonString(text, sizeof(text) - 20, reinterpret_cast<const char *>(ap.ssid));
        append(text, sizeof(text), " (%d dBm)", ap.rssi);
    } else {
        snprintf(text, sizeof(text), "joining...");
    }
    esp_netif_ip_info_t ip = {};
    esp_netif_get_ip_info(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"), &ip);
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char hostname[33];
    append(json, size,
           ",\"Network\":{\"WiFi\":\"%s\",\"IP\":\"" IPSTR "\",\"Hostname\":\"", text, IP2STR(&ip.ip));
    jsonString(json, size - 64, webSetting(*webSettings, "hostname", hostname, sizeof(hostname)));
    append(json, size, "\",\"MAC\":\"%02X:%02X:%02X:%02X:%02X:%02X\"}", mac[0], mac[1], mac[2], mac[3], mac[4],
           mac[5]);

    char broker[Settings::kMaxValueLength + 1];
    char topic[65];
    webSetting(*webSettings, "mqtt_uri", broker, sizeof(broker));
    webSetting(*webSettings, "mqtt_topic", topic, sizeof(topic));
    append(json, size, ",\"MQTT\":{\"State\":\"%s\",\"Broker\":\"",
           !mqttEnabled() ? "off" : mqttConnected() ? "connected" : "not connected");
    jsonString(json, size - 64, broker);
    append(json, size, "\",\"Topic\":\"");
    jsonString(json, size - 64, topic);
    append(json, size, "\"}");

    if (appStatus) {
        append(json, size, ",");
        appStatus(json + strlen(json), size - strlen(json));
    }

    esp_chip_info_t chip = {};
    esp_chip_info(&chip);
    uint32_t flash = 0;
    esp_flash_get_size(nullptr, &flash);
    const esp_partition_t *running = esp_ota_get_running_partition();
    append(json, size,
           ",\"System\":{\"Chip\":\"%s rev %d.%d, %d core(s), %d MHz\",\"Flash\":\"%lu MB\",\"Firmware slot\":\"%s (%lu KB)\","
           "\"Free memory\":\"%lu KB of %lu KB (lowest %lu KB)\"}}",
           CONFIG_IDF_TARGET, chip.revision / 100, chip.revision % 100, chip.cores, CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
           static_cast<unsigned long>(flash >> 20), running ? running->label : "?",
           static_cast<unsigned long>(running ? running->size >> 10 : 0),
           static_cast<unsigned long>(esp_get_free_heap_size() >> 10),
           static_cast<unsigned long>(heap_caps_get_total_size(MALLOC_CAP_8BIT) >> 10),
           static_cast<unsigned long>(esp_get_minimum_free_heap_size() >> 10));
}

static esp_err_t getStatus(httpd_req_t *req) {
    char json[1536];
    webStatus(json, sizeof(json));
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, json);
}

// GET /api/<name> of the application (protocols, somfy...)
static esp_err_t getApp(httpd_req_t *req) {
    constexpr size_t kSize = 8192;
    char *json = static_cast<char *>(malloc(kSize));
    if (!json) {
        return httpd_resp_send_500(req);
    }
    json[0] = '\0';
    appLock();
    appJson(req->uri + strlen("/api/"), json, kSize);
    appUnlock();
    httpd_resp_set_type(req, "application/json");
    const esp_err_t ret = httpd_resp_sendstr(req, json);
    free(json);
    return ret;
}

static esp_err_t getSettings(httpd_req_t *req) {
    char json[3072] = "[";
    appLock();
    for (const WebField &field : kWebFields) {
        char value[Settings::kMaxValueLength + 1] = "";
        if (field.type != 'p') {
            webSetting(*webSettings, field.key, value, sizeof(value));
        }
        append(json, sizeof(json), "%s{\"group\":\"%s\",\"key\":\"%s\",\"label\":\"%s\",\"type\":\"%c\",\"value\":\"",
               json[1] ? "," : "", field.group, field.key, field.label, field.type);
        jsonString(json, sizeof(json) - 4, value);
        strcat(json, "\"}");
    }
    appUnlock();
    strcat(json, "]");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t postSettings(httpd_req_t *req) {
    char body[1024];
    if (!readBody(req, body, sizeof(body))) {
        return ESP_FAIL;
    }
    appLock();
    char *save = nullptr;
    for (char *line = strtok_r(body, "\n", &save); line; line = strtok_r(nullptr, "\n", &save)) {
        char *value = strchr(line, '\t');
        if (!value) {
            continue;
        }
        *value++ = '\0';
        const WebField *field = findField(line);
        if (field && !(field->type == 'p' && value[0] == '\0')) {
            webSettings->set(field->key, value);
        }
    }
    appUnlock();
    ESP_LOGI(TAG, "Settings saved, restarting");
    restartSoon(req, "Saved, restarting...");
    return ESP_OK;
}

static esp_err_t getLogs(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/plain");
    char *copy = static_cast<char *>(malloc(sizeof(logRing)));  // Not sent under the lock
    if (!copy) {
        return httpd_resp_send_500(req);
    }
    xSemaphoreTake(logMutex, portMAX_DELAY);
    const size_t oldest = logFull ? logHead : 0;
    const size_t size = logFull ? sizeof(logRing) : logHead;
    memcpy(copy, logRing + oldest, size - oldest);
    memcpy(copy + size - oldest, logRing, oldest);
    xSemaphoreGive(logMutex);
    const esp_err_t ret = httpd_resp_send(req, copy, size);
    free(copy);
    return ret;
}

static esp_err_t postCommand(httpd_req_t *req) {
    char line[192];
    if (!readBody(req, line, sizeof(line))) {
        return ESP_FAIL;
    }
    runCommand(line);
    return httpd_resp_sendstr(req, "ok");
}

static esp_err_t postUpdate(httpd_req_t *req) {
    const esp_partition_t *partition = esp_ota_get_next_update_partition(nullptr);
    esp_ota_handle_t ota = 0;
    if (!partition || esp_ota_begin(partition, OTA_SIZE_UNKNOWN, &ota) != ESP_OK) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No update partition");
    }
    ESP_LOGI(TAG, "Firmware update: %u bytes", static_cast<unsigned>(req->content_len));
    char buffer[1024];
    size_t received = 0;
    while (received < req->content_len) {
        const int count = httpd_req_recv(req, buffer, sizeof(buffer));
        if (count == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (count <= 0 || esp_ota_write(ota, buffer, count) != ESP_OK) {
            esp_ota_abort(ota);
            return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Write failed");
        }
        received += count;
    }
    if (esp_ota_end(ota) != ESP_OK || esp_ota_set_boot_partition(partition) != ESP_OK) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid firmware image");
    }
    ESP_LOGI(TAG, "Firmware updated, restarting");
    restartSoon(req, "Updated, restarting...");
    return ESP_OK;
}

// Back to the defaults: the web settings only (Somfy remotes, protocols and RFXtrx modes stay).
static esp_err_t postReset(httpd_req_t *req) {
    appLock();
    for (const WebField &field : kWebFields) {
        webSettings->remove(field.key);
    }
    appUnlock();
    ESP_LOGW(TAG, "Settings reset, restarting");
    restartSoon(req, "Settings reset, restarting...");
    return ESP_OK;
}

static esp_err_t postRestart(httpd_req_t *req) {
    restartSoon(req, "Restarting...");
    return ESP_OK;
}

void webInit(Settings &settings, void (*run)(char *line), void (*status)(char *json, size_t size),
             void (*json)(const char *name, char *json, size_t size)) {
    webSettings = &settings;
    runCommand = run;
    appStatus = status;
    appJson = json;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;  // Commands run here (JSON parser, Somfy encoder...)
    config.max_open_sockets = 4;
    config.lru_purge_enable = true;
    httpd_uri_t routes[] = {
        {"/", HTTP_GET, getPage, nullptr},
        {"/favicon.svg", HTTP_GET, getFavicon, nullptr},
        {"/favicon.ico", HTTP_GET, getFavicon, nullptr},  // Browsers that ignore the <link>
        {"/api/status", HTTP_GET, getStatus, nullptr},
        {"/api/settings", HTTP_GET, getSettings, nullptr},
        {"/api/settings", HTTP_POST, postSettings, nullptr},
        {"/api/protocols", HTTP_GET, getApp, nullptr},
        {"/api/somfy", HTTP_GET, getApp, nullptr},
        {"/api/sauter", HTTP_GET, getApp, nullptr},
        {"/api/logs", HTTP_GET, getLogs, nullptr},
        {"/api/command", HTTP_POST, postCommand, nullptr},
        {"/api/update", HTTP_POST, postUpdate, nullptr},
        {"/api/reset", HTTP_POST, postReset, nullptr},
        {"/api/restart", HTTP_POST, postRestart, nullptr},
    };
    config.max_uri_handlers = sizeof(routes) / sizeof(routes[0]);
    httpd_handle_t server = nullptr;
    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server not started");
        return;
    }
    for (httpd_uri_t &route : routes) {
        route.user_ctx = reinterpret_cast<void *>(route.handler);  // Login checked first
        route.handler = guarded;
        httpd_register_uri_handler(server, &route);
    }
}
