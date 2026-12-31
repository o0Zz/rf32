#pragma once

// Minimal MQTT link, as JSON:
//  - <topic>/rx: every received message (rf32 JSON, see rf32/core/message.h),
//  - <topic>/tx: commands, a JSON message or a console line ("somfy 1A2B3C up"),
//  - <topic>/status: "online" / "offline" (retained, last will),
//  - any other topic through mqttPublishTo() and mqttSubscribe() (Home Assistant discovery).

#include <stddef.h>

// Empty uri: no MQTT.
void mqttInit(const char *uri, const char *user, const char *password, const char *topic);
// Also subscribed on every connection (wildcards allowed). Before mqttInit().
void mqttSubscribe(const char *filter);
// Next message received (terminated), false when none. topic: <topic>/tx for console commands. The
// application runs it in its own loop: the MQTT task holds the client lock while it delivers data, a
// command run there would deadlock with a publish.
bool mqttReceive(char *topic, size_t topicSize, char *payload, size_t payloadSize);
// Sent when connected, dropped otherwise. Any task.
void mqttPublish(const char *json);  // On <topic>/rx
void mqttPublishTo(const char *topic, const char *payload, bool retain);
// True once after each new connection (the application announces its devices again).
bool mqttJustConnected();
// <topic>/tx
const char *mqttCommandTopic();
bool mqttEnabled();  // A broker is configured
bool mqttConnected();
