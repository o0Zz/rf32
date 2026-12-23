#pragma once

#include <stdint.h>

// One WS2812 RGB LED (GPIO8 on the ESP32-C6 SuperMini), driven by the RMT peripheral.
// gpio < 0: no LED, ledSet() does nothing.
void ledInit(int gpio);
// Sent only when the color changes.
void ledSet(uint8_t red, uint8_t green, uint8_t blue);
