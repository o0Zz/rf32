#pragma once

#include <stddef.h>

#include "rf32/core/settings.h"

// Web interface on port 80: status, settings, console (logs and commands), firmware update.
// One static page (web_page.h) that calls a few endpoints:
//   GET  /api/status    JSON object, shown as a table
//   GET  /api/settings  JSON array of the web settings (secrets sent empty)
//   POST /api/settings  "key<TAB>value" lines, then restart (empty secret = unchanged)
//   GET  /api/logs      the last 16 KB of logs, text
//   POST /api/command   one console line
//   POST /api/update    firmware image (build/rf32-esp32.bin), then restart
//   POST /api/restart

// Value of a web setting (kWebFields in web.cpp), or its default.
const char *webSetting(const rf32::Settings &settings, const char *key, char *out, size_t size);

// Copies the ESP_LOG output into the ring buffer shown on the console page.
void logInit();
// Prints a line of any length on the console and adds it to the ring buffer.
void logLine(const char *text);

// One task at a time uses the hub and the settings: the main loop holds this lock while it works,
// the web server task while it runs a command.
void appLock();
void appUnlock();

// Starts the HTTP server. `run` executes a console line (caller of appLock()).
void webInit(rf32::Settings &settings, void (*run)(char *line));
