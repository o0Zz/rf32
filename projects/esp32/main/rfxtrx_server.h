#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/bridge/rfxtrx.h"
#include "rf32/hub.h"

// WiFi station + TCP server carrying the RFXtrx protocol: Home Assistant adds the gateway as a
// network RFXCOM (RFXCOM integration, "network" connection, host = the IP printed at boot, port).
// One host at a time: a new connection replaces the previous one.
class RfxtrxServer {
public:
    RfxtrxServer(rf32::Hub &hub, uint16_t port);

    // Joins the WiFi network (reconnects on its own), listens on the port and registers the bridge
    // on the hub. Call once, before the loop.
    void begin(const char *ssid, const char *password);

    // Accepts the host and passes its bytes to the bridge. Call from the thread of hub.poll().
    void poll();

    // For setSettings() / setSomfy(), before begin().
    rf32::bridge::Rfxtrx &bridge() { return bridge_; }

private:
    static void write(const uint8_t *data, size_t size, void *context);
    void closeClient();

    rf32::Hub &hub_;
    rf32::bridge::Rfxtrx bridge_;
    uint16_t port_;
    int listen_{-1};
    int client_{-1};
};
