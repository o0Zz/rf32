#pragma once

// Minimal MQTT link, as JSON:
//  - <topic>/rx: every received message (rf32 JSON, see rf32/core/message.h),
//  - <topic>/tx: commands, a JSON message or a console line ("somfy 1A2B3C up"),
//  - <topic>/status: "online" / "offline" (retained, last will).

#include <stddef.h>

// Empty uri: no MQTT.
void mqttInit(const char *uri, const char *user, const char *password, const char *topic);
// Next command received on <topic>/tx (terminated), false when none. The application runs it in
// its own loop: the MQTT task holds the client lock while it delivers data, a command run there
// would deadlock with a publish.
bool mqttReceive(char *line, size_t size);
// Sent when connected, dropped otherwise. Any task.
void mqttPublish(const char *json);
bool mqttEnabled();  // A broker is configured
bool mqttConnected();
