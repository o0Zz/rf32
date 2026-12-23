#include "network.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"

using rf32::Result;

static const char *TAG = "net";

static constexpr int kApStartS = 30;  // No network joined this long after boot: access point
static constexpr int kApIdleS = 300;  // Access point without client this long: restart
static bool connected = false;
static bool apMode = false;
static int apIdleS = 0;

static void onWifiEvent(void *, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        if (!apMode) {
            esp_wifi_connect();  // Retries until the network is back
        }
        connected = false;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = static_cast<const ip_event_got_ip_t *>(data);
        connected = true;
        ESP_LOGI(TAG, "WiFi connected, IP " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

static void startAccessPoint() {
    apMode = true;
    wifi_config_t config = {};
    strcpy(reinterpret_cast<char *>(config.ap.ssid), "rf32-setup");
    config.ap.authmode = WIFI_AUTH_OPEN;
    config.ap.max_connection = 2;
    esp_wifi_disconnect();
    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &config);
    ESP_LOGW(TAG, "No WiFi network: access point \"rf32-setup\", web page on http://192.168.4.1");
}

// Every second
static void onTimer(void *) {
    static int uptimeS = 0;
    ++uptimeS;
    if (!apMode && !connected && uptimeS == kApStartS) {
        startAccessPoint();
    }
    wifi_sta_list_t clients;
    if (apMode && esp_wifi_ap_get_sta_list(&clients) == ESP_OK) {
        apIdleS = clients.num > 0 ? 0 : apIdleS + 1;
        if (apIdleS >= kApIdleS) {
            esp_restart();
        }
    }
}

WifiState wifiState() {
    return apMode ? WifiState::AccessPoint : connected ? WifiState::Connected : WifiState::Joining;
}

void wifiInit(const char *ssid, const char *password, const char *hostname) {
    esp_err_t err = nvs_flash_init();  // The WiFi driver keeps its calibration there
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(sta, hostname);
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&init);
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onWifiEvent, nullptr, nullptr);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onWifiEvent, nullptr, nullptr);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);  // The network comes from the rf32 settings

    esp_timer_create_args_t timer = {};
    timer.callback = onTimer;
    timer.name = "wifi";
    esp_timer_handle_t handle;
    esp_timer_create(&timer, &handle);
    esp_timer_start_periodic(handle, 1000000);

    if (ssid[0] == '\0') {
        esp_wifi_start();
        startAccessPoint();
        return;
    }
    wifi_config_t config = {};
    strncpy(reinterpret_cast<char *>(config.sta.ssid), ssid, sizeof(config.sta.ssid) - 1);
    strncpy(reinterpret_cast<char *>(config.sta.password), password, sizeof(config.sta.password) - 1);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &config);
    esp_wifi_start();
    ESP_LOGI(TAG, "Joining WiFi \"%s\"", ssid);
}

static void setNonBlocking(int socket) {
    fcntl(socket, F_SETFL, fcntl(socket, F_GETFL, 0) | O_NONBLOCK);
}

Result TcpServerPort::init() {
    if (listen_ >= 0) {
        uninit();
    }
    listen_ = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (listen_ < 0) {
        ESP_LOGE(TAG, "socket failed (%d)", errno);
        return rf32::kDeviceInitFailed;
    }
    const int reuse = 1;
    setsockopt(listen_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port_);
    if (bind(listen_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 || listen(listen_, 1) != 0) {
        ESP_LOGE(TAG, "Port %u not available (%d)", port_, errno);
        close(listen_);
        listen_ = -1;
        return rf32::kDeviceInitFailed;
    }
    setNonBlocking(listen_);
    ESP_LOGI(TAG, "TCP server on port %u", port_);
    return rf32::kSuccess;
}

void TcpServerPort::uninit() {
    closeClient();
    if (listen_ >= 0) {
        close(listen_);
        listen_ = -1;
    }
}

size_t TcpServerPort::read(uint8_t *data, size_t size) {
    if (listen_ < 0) {
        return 0;
    }
    const int client = accept(listen_, nullptr, nullptr);
    if (client >= 0) {
        closeClient();
        client_ = client;
        setNonBlocking(client_);
        const int noDelay = 1;
        setsockopt(client_, IPPROTO_TCP, TCP_NODELAY, &noDelay, sizeof(noDelay));
        ESP_LOGI(TAG, "Host connected on port %u", port_);
    }
    if (client_ < 0 || size == 0) {
        return 0;
    }
    const int count = recv(client_, data, size, 0);
    if (count > 0) {
        return static_cast<size_t>(count);
    }
    if (count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
        ESP_LOGI(TAG, "Host disconnected");
        closeClient();
    }
    return 0;
}

void TcpServerPort::write(const uint8_t *data, size_t size) {
    for (int tries = 0; client_ >= 0 && size > 0 && tries < 100; ++tries) {
        const int sent = send(client_, data, size, 0);
        if (sent > 0) {
            data += sent;
            size -= static_cast<size_t>(sent);
        } else if (sent < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            closeClient();
        } else {
            vTaskDelay(1);  // Send buffer full: let the TCP stack drain it
        }
    }
}

void TcpServerPort::closeClient() {
    if (client_ >= 0) {
        close(client_);
        client_ = -1;
    }
}
