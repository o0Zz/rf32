#include "mqtt_link.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mqtt_client.h"

static const char *TAG = "mqtt";

static esp_mqtt_client_handle_t client = nullptr;
static bool connected = false;
static char rxTopic[80];
static char txTopic[80];
static char statusTopic[80];
static constexpr size_t kLineSize = 192;
static QueueHandle_t commands = nullptr;  // kLineSize-byte lines

static void onEvent(void *, esp_event_base_t, int32_t id, void *data) {
    const esp_mqtt_event_handle_t event = static_cast<esp_mqtt_event_handle_t>(data);
    if (id == MQTT_EVENT_CONNECTED) {
        connected = true;
        esp_mqtt_client_subscribe(client, txTopic, 0);
        esp_mqtt_client_publish(client, statusTopic, "online", 0, 1, 1);
        ESP_LOGI(TAG, "Connected, commands on %s", txTopic);
    } else if (id == MQTT_EVENT_DISCONNECTED) {
        connected = false;
        ESP_LOGW(TAG, "Disconnected");
    } else if (id == MQTT_EVENT_DATA && event->current_data_offset == 0) {
        char line[kLineSize];
        const int length = event->data_len < static_cast<int>(sizeof(line)) - 1 ? event->data_len : sizeof(line) - 1;
        memcpy(line, event->data, length);
        line[length] = '\0';
        if (xQueueSend(commands, line, 0) != pdTRUE) {
            ESP_LOGW(TAG, "Command dropped, too many waiting");
        }
    }
}

void mqttInit(const char *uri, const char *user, const char *password, const char *topic) {
    if (uri[0] == '\0') {
        return;
    }
    commands = xQueueCreate(4, kLineSize);
    snprintf(rxTopic, sizeof(rxTopic), "%s/rx", topic);
    snprintf(txTopic, sizeof(txTopic), "%s/tx", topic);
    snprintf(statusTopic, sizeof(statusTopic), "%s/status", topic);

    esp_mqtt_client_config_t config = {};
    config.broker.address.uri = uri;
    config.credentials.username = user[0] ? user : nullptr;
    config.credentials.authentication.password = password[0] ? password : nullptr;
    config.session.last_will.topic = statusTopic;
    config.session.last_will.msg = "offline";
    config.session.last_will.qos = 1;
    config.session.last_will.retain = 1;
    client = esp_mqtt_client_init(&config);  // Copies the strings
    if (!client) {
        ESP_LOGE(TAG, "Invalid broker \"%s\"", uri);
        return;
    }
    esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, onEvent, nullptr);
    esp_mqtt_client_start(client);
}

void mqttPublish(const char *json) {
    if (connected) {
        esp_mqtt_client_enqueue(client, rxTopic, json, 0, 0, 0, true);  // Never blocks the caller
    }
}

bool mqttReceive(char *line, size_t size) {
    char received[kLineSize];
    if (!commands || xQueueReceive(commands, received, 0) != pdTRUE) {
        return false;
    }
    snprintf(line, size, "%s", received);
    return true;
}

bool mqttEnabled() {
    return client != nullptr;
}

bool mqttConnected() {
    return connected;
}
