# ESP32 gateway (projects/esp32)

## Features

A full project is in `projects/esp32`: every protocol, a web page, MQTT, JSON output, and commands typed on the USB console.
```
cd projects/esp32
idf.py set-target esp32c6
idf.py menuconfig   # "rf32 example": pins, RFXtrx link
idf.py build flash monitor
```
The first flash after an update of `partitions.csv` must be a full `idf.py flash`: the partition table moves the `rf32` settings, they start empty.

Web page "rf32 Gateway" (port 80), one tab each:
- **Status**: cards for the gateway (version, uptime, last restart cause), network, MQTT, radios (state, messages received, raw dump) and system (chip, flash, firmware slot, memory). Refreshed every 5 s.
- **WiFi**, **MQTT**, **Login** (user and password of the page), **RFXCOM** (TCP port of the RFXCOM emulation): settings, saved in the `rf32` partition, applied by a restart.
- **Protocols**: the protocols to support. Only the enabled ones are registered in the hub (received, sent, reported to MQTT and the RFXCOM link), like the receiver modes of an RFXCOM; a radio starts only when one of its protocols is enabled. Protocols that command a device (remotes, plugs, Somfy, Sauter heaters, doorbells; not the sensors) have a **Test** form: address, unit, heater mode and setpoint, raw code, and one button per command, all built from the protocol's `capabilities()`. The **Somfy RTS remotes** card lists the virtual remotes (name, address, next rolling code) with up / my / down / prog buttons, and adds or removes remotes. The **Sauter remotes** card learns a remote (press Learn, then a button on the remote), lists the learned remotes with their heater and the mode the heater last confirmed, sends a mode and setpoint as that remote, names and removes remotes.
- **Console**: the last 32 KB of logs, a command line (same commands as the USB console) and raw dump buttons.
- **System**: firmware update with progress (`build/rf32-esp32.bin`, two app slots in `partitions.csv`), restart, reset of the web settings (Somfy rolling codes are kept).

With no WiFi network configured, or none joined 30 s after boot, the gateway opens the open access point `rf32-setup`: join it and open http://192.168.4.1. The page asks for a login, `admin` / `admin` by default: change it on the **Login** tab (the Status tab shows a warning while it is the default). Forgotten: `set web_password <new>` on the USB console, or the reset of the web settings, which puts `admin` / `admin` back. The login is HTTP basic authentication over plain HTTP: it keeps other people on the network out of the page, it does not encrypt the traffic. MQTT, the RFXCOM TCP port and the USB console do not use it. The whole page is `main/web_page.h`, its endpoints are listed in `main/web.h`, and a new setting is one line of `kWebFields` in `main/web.cpp` (its group is its tab).

Status LED (WS2812, GPIO8 on the SuperMini): red = a radio failed to start, blinking blue = setup access point, blue = joining WiFi or MQTT, green = running, a short dark blink for each message received.

MQTT (broker set on the web page): every received message as JSON on `<topic>/rx`, commands on `<topic>/tx` (a JSON message or a console line), `online`/`offline` on `<topic>/status`, and Home Assistant discovery ([home-assistant.md](home-assistant.md), on by default, MQTT tab of the web page).

Console commands: `somfy 1A2B3C up|down|stop|prog|toggle`, `dio C33C12 0 on|off`, `seamaid on|off|21`, `arc C 3 on|off`, `pt2262 ABCDE2`, `sauter 4AB507 comfort 21`, `sauter learn [seconds]`, `sauter remove 4AB507`, `sauter name 4AB507 living room`, `status` (version, uptime, WiFi, IP, MQTT, radios, memory: the Status tab), `settings`, `set <key> [value]` (any setting, e.g. `set wifi_ssid My network` and `set wifi_password ...` to join WiFi from the USB console), `restart`, `dump on|off`, or a JSON message such as `{"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}`. The example uses a custom partition table (`partitions.csv`) with an 8 KB `rf32` partition for the settings.

`tools/rf32_console.py` drives the console from a PC over USB (pyserial; the board is found by its Espressif USB id, `--port` otherwise):
```sh
python tools/rf32_console.py monitor                     # live log, type commands
python tools/rf32_console.py run -s 60 "sauter learn 60" # send commands, print the log live (--grep, --reset)
python tools/rf32_console.py wifi                        # asks the network and password, joins, prints the web page link
python tools/rf32_console.py ip                          # restarts the board, prints the web page link
python tools/rf32_console.py status                      # version, uptime, WiFi, IP, MQTT, radios, memory
python tools/rf32_console.py set <key> [value]           # any setting; settings lists them
```

`dump on [gap us] [min pulses]` prints every burst the 433 MHz radio hears, as raw durations, to work out the format of an unknown remote. Decoding keeps running. One line per burst: `RAW 50 pulses, gap 10850 us: +350 -1050 +1050 -350 ...`, where `+` is carrier on, `-` carrier off, in microseconds. A burst ends at a silence of at least `gap` (default 5000 us), and bursts shorter than `min pulses` (default 16) are dropped as noise. It also prints every packet the 868 MHz radio receives, decoded or not, in hex: `PKT sauter 25 bytes, rssi -62 dBm, lqi 12: 00 20 5A ...`. The hub API behind it is `Hub::setPulseCallback` and `Hub::setPacketCallback`.

`rssi [seconds]` prints the 868 MHz signal strength once a second (min / max in dBm) and the CC1101 state (0x0D = RX): press a remote next to the board and the max should rise well above the noise floor (about -80 dBm). Receiving keeps running, the console waits until the end.

`sweep [range kHz] [step kHz] [seconds per step] [center kHz]` (default 150, 25, 3, 0) shifts the 868 MHz receive frequency step by step from center - range to center + range around the protocol frequency while you press a remote, and prints the strongest signal and the packets heard at each step, with the carrier offset the CC1101 measured (FREQEST). It finds a crystal offset between the module and the remote. Both commands also count the sync words the radio detected (rising edges on its GDO0, GPIO2 on the carrier), even when the packet is then dropped.

"RFXtrx link" in menuconfig makes the gateway speak the RFXtrx protocol, so Home Assistant adds it with the RFXCOM RFXtrx integration:
- **WiFi, TCP server** (default; port on the web page, 10001 by default, 0 = off): add it as a network device, with the gateway IP and the port. The console keeps working for Sauter and Seamaid, which have no RFXtrx equivalent.
- **USB port**: the USB-C port of the SuperMini becomes the RFXCOM serial port (`/dev/ttyACM0`). The console and the logs move to UART0 (GPIO16 / GPIO17): build with `idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.usb.defaults" build`.
- **UART pins**: UART1 at 38400 8N1 on two GPIOs (22 / 23 by default), for a USB-UART adapter.
