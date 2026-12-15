#pragma once

// rf32: multi-protocol sub-GHz RF gateway library for ESP32 (and Arduino), like an RFXCOM box.
// Arduino entry point: includes everything.

#include "rf32/core/message.h"
#include "rf32/hal/system.h"
#include "rf32/core/result.h"
#include "rf32/devices/devices.h"
#include "rf32/hub.h"
#include "rf32/platform/arduino/flash.h"
#include "rf32/platform/arduino/pulse_io.h"
#include "rf32/platform/arduino/spi.h"
#include "rf32/platform/arduino/system.h"
#include "rf32/platform/esp32/partition_flash.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/digoo_r8h.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/radio/cc1101.h"
#include "rf32/radio/cc1101_radios.h"
#include "rf32/radio/pulse_io_radio.h"
#include "rf32/storage/settings.h"
