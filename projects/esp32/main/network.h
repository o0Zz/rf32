#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/platform/serial_port.h"

// Joins a WiFi network as a station, reconnects on its own. Logs the IP address once connected.
// No network configured, or none joined within 30 s of boot: opens the open access point
// "rf32-setup" (web page on http://192.168.4.1) instead. With no client on it for 5 minutes, the
// gateway restarts to try the network again.
void wifiInit(const char *ssid, const char *password, const char *hostname);

enum class WifiState { Joining, Connected, AccessPoint };
WifiState wifiState();

// TCP server seen as a serial port: one host at a time, a new connection replaces the previous one.
// Carries the RFXtrx protocol: Home Assistant adds the gateway as a network RFXCOM (RFXCOM
// integration, "network" connection, host = the IP printed at boot, port).
class TcpServerPort : public rf32::SerialPort {
public:
    explicit TcpServerPort(uint16_t port = 0) : port_(port) {}
    void setPort(uint16_t port) { port_ = port; }  // Before init()
    uint16_t port() const { return port_; }

    // Listens on the port (the network stack must be up: wifiInit() first).
    rf32::Result init() override;
    void uninit() override;
    void write(const uint8_t *data, size_t size) override;
    // Also accepts a waiting connection.
    size_t read(uint8_t *data, size_t size) override;

private:
    void closeClient();

    uint16_t port_;
    int listen_{-1};
    int client_{-1};
};
