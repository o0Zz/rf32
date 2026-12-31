#!/usr/bin/env python3
"""rf32 Gateway serial console (ESP32 board on USB).

Needs pyserial (pip install pyserial; the ESP-IDF Python environment has it).
The port is found automatically (Espressif USB VID 0x303A), or given with --port.

  rf32_console.py monitor                      live log, type commands (Ctrl+C to quit)
  rf32_console.py run "sauter learn 60"        sends commands, prints the log live
  rf32_console.py run -s 120 "dump on" "rssi 100" --grep "PKT|rssi"
  rf32_console.py run --reset -s 15            restarts the board and prints the boot log
  rf32_console.py wifi                         asks the WiFi network and password, joins it
  rf32_console.py ip                           restarts the board and prints the web page link
  rf32_console.py set <key> [value]            changes a setting (applied at the next restart)
  rf32_console.py settings                     lists the stored settings
  rf32_console.py status                       version, uptime, WiFi, IP, MQTT, radios, memory

Commands are those of the board console: see projects/esp32/main/main.cpp, or README.md.
"""

import argparse
import getpass
import re
import sys
import threading
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("pyserial missing: pip install pyserial (or run with the ESP-IDF Python)")

BAUD = 115200
ESPRESSIF_VID = 0x303A
COMMAND_DELAY_S = 1.5  # The console is ready this long after the port opens
COMMAND_GAP_S = 1.0    # Between two commands
IP_LINE = re.compile(r"WiFi connected, IP (\d+\.\d+\.\d+\.\d+)")
AP_LINE = re.compile(r"access point \"rf32-setup\", web page on (http://\S+)")


def find_port():
    ports = [p for p in list_ports.comports() if p.vid == ESPRESSIF_VID]
    if not ports:
        sys.exit("No rf32 board found (Espressif USB). Plug it in, or give --port")
    if len(ports) > 1:
        print("Several boards, using " + ports[0].device + " (--port to choose)", file=sys.stderr)
    return ports[0].device


def open_port(port):
    try:
        return serial.Serial(port or find_port(), BAUD, timeout=0.1)
    except serial.SerialException as e:
        sys.exit(f"{e}\nIs another monitor (idf.py monitor, a terminal) holding the port?")


def reset(link):
    # USB Serial/JTAG: RTS high with DTR low resets the chip
    link.dtr = False
    link.rts = True
    time.sleep(0.1)
    link.rts = False
    time.sleep(0.05)


def session(link, commands, seconds, on_line, quiet_secret=None):
    """Sends commands one per second, calls on_line for each log line until seconds pass or on_line
    returns True. quiet_secret: text replaced by *** in what is printed (a password)."""
    start = time.time()
    next_command = start + COMMAND_DELAY_S
    buffer = b""
    commands = list(commands)
    while seconds <= 0 or time.time() - start < seconds:
        buffer += link.read(4096)
        while b"\n" in buffer:
            raw, buffer = buffer.split(b"\n", 1)
            line = raw.decode(errors="replace").rstrip()
            if quiet_secret:
                line = line.replace(quiet_secret, "***")
            if on_line(line):
                return True
        if commands and time.time() >= next_command:
            link.write((commands.pop(0) + "\n").encode())
            next_command = time.time() + COMMAND_GAP_S
    return False


def printer(pattern):
    regex = re.compile(pattern) if pattern else None

    def on_line(line):
        if not regex or regex.search(line):
            print(line, flush=True)
        return False

    return on_line


def cmd_run(args):
    link = open_port(args.port)
    if args.reset:
        reset(link)
    session(link, args.commands, args.seconds, printer(args.grep))
    print("capture end", flush=True)


def cmd_monitor(args):
    link = open_port(args.port)
    if args.reset:
        reset(link)

    def keyboard():
        for line in sys.stdin:
            link.write((line.rstrip("\r\n") + "\n").encode())

    threading.Thread(target=keyboard, daemon=True).start()
    try:
        session(link, [], 0, printer(args.grep))
    except KeyboardInterrupt:
        pass


def wait_for_link(link, seconds):
    found = {}

    def on_line(line):
        print(line, flush=True)
        for key, regex in (("ip", IP_LINE), ("ap", AP_LINE)):
            m = regex.search(line)
            if m:
                found[key] = m.group(1)
        return "ip" in found

    session(link, [], seconds, on_line)
    if "ip" in found:
        print(f"\nWeb page: http://{found['ip']}/")
    elif "ap" in found:
        print(f"\nNot joined: setup access point rf32-setup, web page {found['ap']}")
    else:
        print("\nNo WiFi line seen")
    return "ip" in found


def cmd_wifi(args):
    ssid = args.ssid or input("WiFi network: ").strip()
    password = getpass.getpass("Password (empty: open network): ")
    link = open_port(args.port)
    commands = [f"set wifi_ssid {ssid}", f"set wifi_password {password}" if password else "set wifi_password"]
    session(link, commands, COMMAND_DELAY_S + len(commands) * COMMAND_GAP_S + 0.5,
            printer(r"set |removed "), quiet_secret=password)
    link.write(b"restart\n")
    sys.exit(0 if wait_for_link(link, args.seconds) else 1)


def cmd_ip(args):
    link = open_port(args.port)
    reset(link)
    sys.exit(0 if wait_for_link(link, args.seconds) else 1)


def cmd_set(args):
    link = open_port(args.port)
    command = f"set {args.key} {' '.join(args.value)}".rstrip()
    session(link, [command], COMMAND_DELAY_S + 1.0, printer(r"set |removed "))


def cmd_settings(args):
    link = open_port(args.port)
    session(link, ["settings"], COMMAND_DELAY_S + 1.5, printer(r"rf32: +\S+ = "))


def cmd_status(args):
    link = open_port(args.port)
    seen = []

    def on_line(line):
        if seen or "rf32: Gateway" in line:
            seen.append(line)
            print(line, flush=True)
        return False

    session(link, ["status"], COMMAND_DELAY_S + 1.5, on_line)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-p", "--port", help="serial port (default: the Espressif USB board)")
    sub = parser.add_subparsers(dest="action", required=True)

    p = sub.add_parser("run", help="send commands, print the log live")
    p.add_argument("commands", nargs="*")
    p.add_argument("-s", "--seconds", type=float, default=10, help="capture length (default 10)")
    p.add_argument("-g", "--grep", help="only lines matching this regular expression")
    p.add_argument("-r", "--reset", action="store_true", help="restart the board first")
    p.set_defaults(func=cmd_run)

    p = sub.add_parser("monitor", help="live log, type commands")
    p.add_argument("-g", "--grep", help="only lines matching this regular expression")
    p.add_argument("-r", "--reset", action="store_true", help="restart the board first")
    p.set_defaults(func=cmd_monitor)

    p = sub.add_parser("wifi", help="join a WiFi network (asks the password)")
    p.add_argument("ssid", nargs="?", help="network name (asked when missing)")
    p.add_argument("-s", "--seconds", type=float, default=30, help="wait for the IP (default 30)")
    p.set_defaults(func=cmd_wifi)

    p = sub.add_parser("ip", help="restart the board, print the web page link")
    p.add_argument("-s", "--seconds", type=float, default=20)
    p.set_defaults(func=cmd_ip)

    p = sub.add_parser("set", help="change a setting")
    p.add_argument("key")
    p.add_argument("value", nargs="*")
    p.set_defaults(func=cmd_set)

    p = sub.add_parser("settings", help="list the stored settings")
    p.set_defaults(func=cmd_settings)

    p = sub.add_parser("status", help="version, uptime, WiFi, IP, MQTT, radios, memory")
    p.set_defaults(func=cmd_status)

    args = parser.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
