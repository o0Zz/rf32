#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/platform/serial_port.h"

// Joins a WiFi network as a station, reconnects on its own. Logs the IP address once connected.
void wifiInit(const char *ssid, const char *password);

// TCP server seen as a serial port: one host at a time, a new connection replaces the previous one.
// Carries the RFXtrx protocol: Home Assistant adds the gateway as a network RFXCOM (RFXCOM
// integration, "network" connection, host = the IP printed at boot, port).
class TcpServerPort : public rf32::SerialPort {
public:
    explicit TcpServerPort(uint16_t port) : port_(port) {}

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
