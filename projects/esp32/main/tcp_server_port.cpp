#include "tcp_server_port.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"

using rf32::Result;

static const char *TAG = "net";

static void onWifiEvent(void *, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        esp_wifi_connect();  // Retries until the network is back
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = static_cast<const ip_event_got_ip_t *>(data);
        ESP_LOGI(TAG, "WiFi connected, IP " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

void wifiInit(const char *ssid, const char *password) {
    esp_err_t err = nvs_flash_init();  // The WiFi driver keeps its calibration there
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&init);
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onWifiEvent, nullptr, nullptr);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onWifiEvent, nullptr, nullptr);

    wifi_config_t config = {};
    strncpy(reinterpret_cast<char *>(config.sta.ssid), ssid, sizeof(config.sta.ssid) - 1);
    strncpy(reinterpret_cast<char *>(config.sta.password), password, sizeof(config.sta.password) - 1);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);  // The network comes from menuconfig, not from flash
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
