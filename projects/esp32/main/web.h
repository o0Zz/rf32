#pragma once

#include <stddef.h>

#include "rf32/core/settings.h"

// Web interface on port 80: status, settings, console (logs and commands), firmware update.
// Every URL asks for the login of the settings web_user / web_password (HTTP basic
// authentication, admin / admin by default; back to it with /api/reset).
// One static page (web_page.h) that calls a few endpoints:
//   GET  /api/status    {"group": {"name": "value"}}, one card per group
//   GET  /api/settings  JSON array of the web settings (passwords sent empty), one tab per group
//   POST /api/settings  "key<TAB>value" lines, then restart (empty password = unchanged)
//   POST /api/reset     web settings back to their defaults, then restart
//   GET  /api/protocols, /api/somfy  JSON written by the application (`json` of webInit)
//   GET  /api/logs      the last 32 KB of logs, text
//   POST /api/command   one console line
//   POST /api/update    firmware image (build/rf32-esp32.bin), then restart
//   POST /api/restart

// Value of a web setting (kWebFields in web.cpp), or its default.
const char *webSetting(const rf32::Settings &settings, const char *key, char *out, size_t size);

// Appends `text` to `out` with the JSON string escapes (no quotes added).
void jsonString(char *out, size_t size, const char *text);

// Copies the ESP_LOG output into the ring buffer shown on the console page.
void logInit();
// Prints a line of any length on the console and adds it to the ring buffer.
void logLine(const char *text);

// One task at a time uses the hub and the settings: the main loop holds this lock while it works,
// the web server task while it runs a command.
void appLock();
void appUnlock();

// Status of the gateway as JSON groups ({"Gateway":{...},"Network":{...},...}), as on the Status tab.
void webStatus(char *json, size_t size);

// Starts the HTTP server. `run` executes a console line (caller of appLock()). `status` writes the
// application's own status groups ("Radios": {...}) for /api/status. `json` writes /api/<name>
// (under the lock).
void webInit(rf32::Settings &settings, void (*run)(char *line), void (*status)(char *json, size_t size),
             void (*json)(const char *name, char *json, size_t size));
