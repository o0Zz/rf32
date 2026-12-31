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
static constexpr size_t kTopicSize = 96;
static constexpr size_t kLineSize = 192;
struct Received {
    char topic[kTopicSize];
    char payload[kLineSize];
};
static QueueHandle_t commands = nullptr;  // Received
static char extraFilter[kTopicSize];
static volatile bool justConnected = false;

static void onEvent(void *, esp_event_base_t, int32_t id, void *data) {
    const esp_mqtt_event_handle_t event = static_cast<esp_mqtt_event_handle_t>(data);
    if (id == MQTT_EVENT_CONNECTED) {
        connected = true;
        justConnected = true;
        esp_mqtt_client_subscribe(client, txTopic, 0);
        if (extraFilter[0]) {
            esp_mqtt_client_subscribe(client, extraFilter, 0);
        }
        esp_mqtt_client_publish(client, statusTopic, "online", 0, 1, 1);
        ESP_LOGI(TAG, "Connected, commands on %s", txTopic);
    } else if (id == MQTT_EVENT_DISCONNECTED) {
        connected = false;
        ESP_LOGW(TAG, "Disconnected");
    } else if (id == MQTT_EVENT_DATA && event->current_data_offset == 0) {
        Received received;
        snprintf(received.topic, sizeof(received.topic), "%.*s", event->topic_len, event->topic);
        snprintf(received.payload, sizeof(received.payload), "%.*s", event->data_len, event->data);
        if (xQueueSend(commands, &received, 0) != pdTRUE) {
            ESP_LOGW(TAG, "Command dropped, too many waiting");
        }
    }
}

void mqttInit(const char *uri, const char *user, const char *password, const char *topic) {
    if (uri[0] == '\0') {
        return;
    }
    commands = xQueueCreate(6, sizeof(Received));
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
    config.buffer.size = 2048;  // Home Assistant discovery configs (about 1.3 KB)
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

void mqttSubscribe(const char *filter) {
    snprintf(extraFilter, sizeof(extraFilter), "%s", filter);
}

void mqttPublishTo(const char *topic, const char *payload, bool retain) {
    if (connected) {
        esp_mqtt_client_enqueue(client, topic, payload, 0, 1, retain ? 1 : 0, true);
    }
}

bool mqttJustConnected() {
    const bool was = justConnected;
    justConnected = false;
    return was;
}

const char *mqttCommandTopic() {
    return txTopic;
}

bool mqttReceive(char *topic, size_t topicSize, char *payload, size_t payloadSize) {
    static Received received;  // Large for the caller's stack, one reader
    if (!commands || xQueueReceive(commands, &received, 0) != pdTRUE) {
        return false;
    }
    snprintf(topic, topicSize, "%s", received.topic);
    snprintf(payload, payloadSize, "%s", received.payload);
    return true;
}

bool mqttEnabled() {
    return client != nullptr;
}

bool mqttConnected() {
    return connected;
}
