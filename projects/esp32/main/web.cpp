#include "web.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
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
#include "mqtt_link.h"
#include "web_page.h"

using rf32::Settings;

static const char *TAG = "web";

// Settings shown on the web page. A new setting is one line here.
struct WebField {
    const char *key;
    const char *label;
    const char *defaultValue;
    bool secret;  // Never sent to the browser, never printed
};
static const WebField kWebFields[] = {
    {"wifi_ssid", "WiFi network", "", false},
    {"wifi_password", "WiFi password", "", true},
    {"hostname", "Hostname", "rf32", false},
    {"mqtt_uri", "MQTT broker (mqtt://host:1883, empty = no MQTT)", "", false},
    {"mqtt_user", "MQTT user", "", false},
    {"mqtt_password", "MQTT password", "", true},
    {"mqtt_topic", "MQTT topic", "rf32", false},
    {"rfxtrx_port", "RFXtrx TCP port for Home Assistant (0 = off)", "10001", false},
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

static char logRing[16 * 1024];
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

// Appends "text" as a JSON string.
static void jsonString(char *out, size_t size, const char *text) {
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

static esp_err_t getPage(httpd_req_t *req) {
    return httpd_resp_send(req, kWebPage, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t getStatus(httpd_req_t *req) {
    char json[768];
    const esp_app_desc_t *app = esp_app_get_description();
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    esp_netif_ip_info_t ip = {};
    esp_netif_get_ip_info(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"), &ip);
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_wifi_get_mode(&mode);
    wifi_ap_record_t ap = {};
    char wifi[64] = "";
    if (mode == WIFI_MODE_AP) {
        snprintf(wifi, sizeof(wifi), "setup access point rf32-setup");
    } else if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        jsonString(wifi, sizeof(wifi) - 16, reinterpret_cast<const char *>(ap.ssid));
        snprintf(wifi + strlen(wifi), 16, ", %d dBm", ap.rssi);
    } else {
        snprintf(wifi, sizeof(wifi), "not connected");
    }
    char mqtt[96] = "";
    webSetting(*webSettings, "mqtt_uri", mqtt, sizeof(mqtt));
    const uint32_t uptime = static_cast<uint32_t>(esp_timer_get_time() / 1000000);
    snprintf(json, sizeof(json),
             "{\"Version\":\"%s\",\"Built\":\"%s %s\",\"ESP-IDF\":\"%s\",\"WiFi\":\"%s\",\"IP\":\"" IPSTR "\","
             "\"MAC\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"MQTT\":\"%s\",\"Uptime\":\"%lud %02luh %02lum\","
             "\"Free heap\":\"%lu bytes\"}",
             app->version, app->date, app->time, app->idf_ver, wifi, IP2STR(&ip.ip), mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5], mqtt[0] == '\0' ? "off" : mqttConnected() ? "connected" : "not connected",
             static_cast<unsigned long>(uptime / 86400), static_cast<unsigned long>(uptime / 3600 % 24),
             static_cast<unsigned long>(uptime / 60 % 60), static_cast<unsigned long>(esp_get_free_heap_size()));
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t getSettings(httpd_req_t *req) {
    char json[1536] = "[";
    appLock();
    for (const WebField &field : kWebFields) {
        char value[Settings::kMaxValueLength + 1] = "";
        if (!field.secret) {
            webSetting(*webSettings, field.key, value, sizeof(value));
        }
        snprintf(json + strlen(json), sizeof(json) - strlen(json), "%s{\"key\":\"%s\",\"label\":\"%s\",\"secret\":%s,\"value\":\"",
                 json[1] ? "," : "", field.key, field.label, field.secret ? "true" : "false");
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
        if (field && !(field->secret && value[0] == '\0')) {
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

static esp_err_t postRestart(httpd_req_t *req) {
    restartSoon(req, "Restarting...");
    return ESP_OK;
}

void webInit(Settings &settings, void (*run)(char *line)) {
    webSettings = &settings;
    runCommand = run;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;  // Commands run here (JSON parser, Somfy encoder...)
    config.max_open_sockets = 4;
    config.lru_purge_enable = true;
    httpd_handle_t server = nullptr;
    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server not started");
        return;
    }
    const httpd_uri_t routes[] = {
        {"/", HTTP_GET, getPage, nullptr},
        {"/api/status", HTTP_GET, getStatus, nullptr},
        {"/api/settings", HTTP_GET, getSettings, nullptr},
        {"/api/settings", HTTP_POST, postSettings, nullptr},
        {"/api/logs", HTTP_GET, getLogs, nullptr},
        {"/api/command", HTTP_POST, postCommand, nullptr},
        {"/api/update", HTTP_POST, postUpdate, nullptr},
        {"/api/restart", HTTP_POST, postRestart, nullptr},
    };
    for (const httpd_uri_t &route : routes) {
        httpd_register_uri_handler(server, &route);
    }
}
