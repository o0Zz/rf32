#pragma once

// Device helpers: typed APIs on top of Hub::send() / Listener, one per kind of device.
// Anything they do can also be done with a raw Message (e.g. from MQTT), except the Somfy
// rolling code: SomfyRemote keeps it in the settings.

#include "rf32/devices/chacon_dio_remote.h"
#include "rf32/devices/sauter_heater.h"
#include "rf32/devices/seamaid_light.h"
#include "rf32/devices/somfy_remote.h"
