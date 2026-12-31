// rf32 firmware for the RFXCOM RFXtrx433XL board (RFXtrx V5.1): PIC24FJ128GA202 + TH71221.
// Pin map: pinout.md. Build: python build.py [console].
//
// USB serial port (FT230X, 38400 baud 8N1), two builds:
// - Default: RFXtrx protocol (rf32/bridge/rfxtrx.h). Home Assistant, Domoticz... see an RFXCOM
//   transceiver: ARC, AC (Chacon DIO), Lighting4 (PT2262), RFY (Somfy RTS), Oregon and the
//   temperature / rain sensors. Nothing else is written on the port: no log. The receiving modes
//   saved by the host and the RFY remotes (list / erase) live in the settings.
// - "console": text console for the bring-up. Prints each received message as JSON, and the logs.
//   Commands, one per line:
//     somfy <address hex> up|down|stop|prog|toggle  e.g. somfy 1A2B3C toggle
//     dio <sender hex> <unit> on|off              e.g. dio C33C12 0 on
//     arc <house A-P> <unit 1-16> on|off          e.g. arc C 3 on
//     pt2262 <code hex>                           e.g. pt2262 ABCDE2
//     scan                                        looks for the TH71221 SDEN pin again
//     status                                      radio state
//     settings                                    stored settings (Somfy rolling codes, RFXtrx modes)
//     {"protocol":"somfy_rts","address":"0x1A2B3C","command":"toggle"}
//
// Settings (Somfy rolling codes, RFXtrx modes) in the program flash (pic24/program_flash.h). Flashing
// the firmware with a programmer erases them: pair the Somfy remotes again after that.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <xc.h>

#include "rf32/bridge/rfxtrx.h"
#include "rf32/core/settings.h"
#include "rf32/hub.h"
#include "rf32/platform/pic24/pins.h"
#include "rf32/platform/pic24/program_flash.h"
#include "rf32/platform/pic24/pulse_io.h"
#include "rf32/platform/pic24/system.h"
#include "rf32/platform/pic24/uart.h"
#include "rf32/platform/system.h"
#include "rf32/protocols/ambient_f007th.h"
#include "rf32/protocols/arc.h"
#include "rf32/protocols/blyss.h"
#include "rf32/protocols/byron_sx.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/chacon_emw200.h"
#include "rf32/protocols/dooya.h"
#include "rf32/protocols/elro_ab400d.h"
#include "rf32/protocols/energenie5.h"
#include "rf32/protocols/energenie_ener002.h"
#include "rf32/protocols/fine_offset_wh2.h"
#include "rf32/protocols/hideki.h"
#include "rf32/protocols/homeeasy_eu.h"
#include "rf32/protocols/kambrook.h"
#include "rf32/protocols/impuls.h"
#include "rf32/protocols/lacrosse_tx.h"
#include "rf32/protocols/lacrosse_tx141.h"
#include "rf32/protocols/lightwave_rf.h"
#include "rf32/protocols/livolo.h"
#include "rf32/protocols/maverick_et73x.h"
#include "rf32/protocols/nexus.h"
#include "rf32/protocols/oregon.h"
#include "rf32/protocols/oregon_v1.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/rising_sun.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/select_plus.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/protocols/x10.h"
#include "rf32/protocols/wt450.h"
#include "rf32/protocols/x10_security.h"
#include "rf32/radio/th71221.h"

// Configuration words: 8 MHz FRC x 4 PLL = 32 MHz (Fcy 16 MHz), no watchdog, JTAG off (its pins
// carry the radio lines), programming and debug on PGx1 (pins 4, 5), PPS can be changed again.
#pragma config FNOSC = FRCPLL, PLLDIV = PLL4X, POSCMD = NONE, OSCIOFCN = ON, FCKSM = CSDCMD, IESO = OFF
#pragma config FWDTEN = OFF, WINDIS = OFF, ICS = PGx1, JTAGEN = OFF, GCP = OFF, GWRP = OFF
#pragma config IOL1WAY = OFF, SOSCSEL = OFF, DSWDTEN = OFF, DSBOREN = OFF

using namespace rf32;
using pic24::PinName;

// --- Board wiring (pinout.md) ---
static pic24::Uart console(PinName::RB7, PinName::RB6, 38400);  // JP2 T (PIC TX, pin 16), R (PIC RX, pin 15)
static pic24::PulseIo radioData(PinName::RB5, PinName::RB10);    // TH71221 IN_DTA (pin 14), OUT_DTA (pin 21)
static pic24::Pin sclk(PinName::RB15);                           // TH71221 RE/SCLK (pin 26)
static pic24::Pin sdta(PinName::RB13);                           // TH71221 TE/SDTA (pin 24)
static pic24::Pin lockDetect(PinName::RB11, Pull::Down);  // TH71221 FS1/LD (pin 22)

// TH71221 FS0/SDEN: not traced yet (a resistor in series). Found at boot among these free pins:
// the right one makes the PLL lock (FS1/LD high). Once known, put it first.
static const PinName kSdenCandidates[] = {
    PinName::RA0, PinName::RA1, PinName::RB2, PinName::RB3, PinName::RA2, PinName::RA3, PinName::RB4,
    PinName::RA4, PinName::RB8, PinName::RB9, PinName::RB12, PinName::RB14, PinName::RB0, PinName::RB1,
};
static pic24::Pin sden(kSdenCandidates[0]);
static radio::Th71221 th71221(sden, sclk, sdta, &lockDetect);
static radio::Th71221PulseRadio radio433(th71221, radioData);

static pic24::ProgramFlash settingsFlash;
static FlashSettings settings(settingsFlash);

static Hub hub;
static protocols::SomfyRts somfy(&settings);  // Rolling codes in the settings
static protocols::ChaconDio dio;
static protocols::Seamaid seamaid;
static protocols::Nexus nexus;
static protocols::Rs8706w rs8706w;
static protocols::Oregon oregon;
static protocols::Arc arc;
static protocols::Pt2262 pt2262;
static protocols::LaCrosseTx lacrosse;
static protocols::FineOffsetWh2 fineOffset;
static protocols::HomeEasyEu homeEasy;
static protocols::X10 x10;
static protocols::X10Security x10Security;
static protocols::Wt450 wt450;
static protocols::MaverickEt73x maverick;
static protocols::LightwaveRf lightwave;
static protocols::Blyss blyss;
static protocols::OregonV1 oregonV1;
static protocols::Kambrook kambrook;
static protocols::Dooya dooya;
static protocols::ByronSx byron;
static protocols::ElroAb400d elro;
static protocols::Impuls impuls;
static protocols::ChaconEmw200 emw200;
static protocols::RisingSun risingSun;
static protocols::Energenie5 energenie;
static protocols::EnergenieEner002 ener002;
static protocols::Hideki hideki;
static protocols::LaCrosseTx141 tx141;
static protocols::AmbientF007th f007th;
static protocols::Livolo livolo;
static protocols::SelectPlus selectPlus;

#if __has_include("rf32_version.h")
#include "rf32_version.h"  // Written by build.py from git (tools/version.py)
#else
#define RF32_VERSION "v0.0.0+0"
#endif

#if defined(RF32_TEXT_CONSOLE)
static void consoleWrite(const char *text, size_t size) {
    console.write(reinterpret_cast<const uint8_t *>(text), size);
}

static void print(const char *text) {
    console.print(text);
    console.print("\r\n");
}
#else
static void print(const char *) {}  // The port carries the RFXtrx protocol only

static bridge::Rfxtrx rfxtrx(hub, console);
#endif

// Drives each candidate as SDEN and keeps the one that makes the PLL lock. Wrong candidates only
// see short pulses; the chip leaves its fixed-frequency mode on the first edge of the right one.
static bool findSden() {
    for (PinName candidate : kSdenCandidates) {
        sden = pic24::Pin(candidate);
        if (th71221.init() == kSuccess && th71221.receive(radio::Th71221PulseRadio::kDefaultRxFrequencyHz) == kSuccess) {
            char line[48];
            snprintf(line, sizeof(line), "TH71221 SDEN found: RA/RB 0x%02X", static_cast<unsigned>(candidate));
            print(line);
            return true;
        }
        sden.uninit();
    }
    print("TH71221 SDEN not found: the PLL never locked");
    return false;
}

#if defined(RF32_TEXT_CONSOLE)
static void onMessage(const Message &message, void *context) {
    (void) context;
    char json[192];
    toJson(message, json, sizeof(json));
    print(json);
}

static void runCommand(char *line) {
    if (line[0] == '{') {
        Message message;
        Result ret = fromJson(line, message);
        if (ret == kSuccess) {
            ret = hub.send(message);
        }
        RF32_LOG_INFO("json: %s (%d)", ret == kSuccess ? "ok" : "failed", ret);
        return;
    }

    char *argv[4] = {};
    int argc = 0;
    for (char *token = strtok(line, " \t\r\n"); token && argc < 4; token = strtok(nullptr, " \t\r\n")) {
        argv[argc++] = token;
    }
    if (argc == 0) {
        return;
    }

    Result ret = kNotSupported;
    if (strcmp(argv[0], "somfy") == 0 && argc == 3) {
        Message message;
        message.protocol = ProtocolId::SomfyRts;
        message.address = strtoul(argv[1], nullptr, 16);
        ret = parseCommand(argv[2], message.command) ? hub.send(message) : kInvalidParameters;
    } else if (strcmp(argv[0], "dio") == 0 && argc == 4) {
        const bool on = strcmp(argv[3], "on") == 0;
        ret = on || strcmp(argv[3], "off") == 0
                  ? hub.send(protocols::ChaconDio::message(strtoul(argv[1], nullptr, 16),
                                                           static_cast<uint8_t>(atoi(argv[2])), on))
                  : kInvalidParameters;
    } else if (strcmp(argv[0], "arc") == 0 && argc == 4) {
        const bool on = strcmp(argv[3], "on") == 0;
        ret = on || strcmp(argv[3], "off") == 0
                  ? hub.send(protocols::Arc::message(argv[1][0], static_cast<uint8_t>(atoi(argv[2])), on))
                  : kInvalidParameters;
    } else if (strcmp(argv[0], "pt2262") == 0 && argc == 2) {
        ret = hub.send(protocols::Pt2262::message(strtoul(argv[1], nullptr, 16)));
    } else if (strcmp(argv[0], "scan") == 0) {
        ret = findSden() ? radio433.init() : kDeviceNotFound;
    } else if (strcmp(argv[0], "settings") == 0) {
        settings.forEach([](const char *key, const char *value, void *) { RF32_LOG_INFO("  %s = %s", key, value); },
                         nullptr);
        return;
    } else if (strcmp(argv[0], "status") == 0) {
        RF32_LOG_INFO("rf32 %s, PLL %s, %lu pulses dropped", RF32_VERSION, th71221.locked() ? "locked" : "not locked",
                      static_cast<unsigned long>(radioData.droppedPulses()));
        return;
    }
    RF32_LOG_INFO("%s: %s (%d)", argv[0], ret == kSuccess ? "ok" : "failed", ret);
}

static void readConsole() {
    static char line[160];
    static size_t length = 0;
    uint8_t c;
    while (console.read(&c, 1) == 1) {
        if (c == '\n' || c == '\r') {
            line[length] = '\0';
            if (length > 0) {
                runCommand(line);
            }
            length = 0;
        } else if (length + 1 < sizeof(line)) {
            line[length++] = static_cast<char>(c);
        }
    }
}
#endif

int main() {
    CLKDIV = 0;  // 32 MHz system clock, no divider
    ANSA = 0;
    ANSB = 0;
    pic24::systemInit();
#if defined(RF32_TEXT_CONSOLE)
    console.init();
    pic24::setLogOutput(consoleWrite);
    print("rf32 " RF32_VERSION " on RFXtrx433XL");
#endif

    if (settings.load() != kSuccess) {
        RF32_LOG_ERROR("Settings flash not readable");
    }

    hub.add(somfy, radio433);
    hub.add(dio, radio433);
    hub.add(seamaid, radio433);
    hub.add(nexus, radio433);
    hub.add(rs8706w, radio433);
    hub.add(oregon, radio433);
    // PT2262 remotes: the most specific formats first, Pt2262 (any code) last
    hub.add(risingSun, radio433);
    hub.add(emw200, radio433);
    hub.add(energenie, radio433);
    hub.add(ener002, radio433);
    hub.add(impuls, radio433);
    hub.add(arc, radio433);
    hub.add(elro, radio433);
    hub.add(pt2262, radio433);
    hub.add(lacrosse, radio433);
    hub.add(fineOffset, radio433);
    hub.add(homeEasy, radio433);
    hub.add(x10, radio433);
    hub.add(x10Security, radio433);
    hub.add(byron, radio433);
    hub.add(selectPlus, radio433);
    hub.add(hideki, radio433);
    hub.add(tx141, radio433);
    hub.add(f007th, radio433);
    hub.add(livolo, radio433);
    hub.add(wt450, radio433);
    hub.add(maverick, radio433);
    hub.add(lightwave, radio433);
    hub.add(blyss, radio433);
    hub.add(oregonV1, radio433);
    hub.add(kambrook, radio433);
    hub.add(dooya, radio433);
#if defined(RF32_TEXT_CONSOLE)
    hub.setCallback(onMessage);
#else
    rfxtrx.setSettings(settings);
    rfxtrx.setSomfy(somfy);
    rfxtrx.init();  // Starts the UART
#endif

    if (!findSden() || hub.init() != kSuccess) {
        RF32_LOG_ERROR("Radio not started: type scan to retry");
    }
    print("Listening. Commands: somfy, dio, arc, pt2262, scan, status, settings, or a JSON message");

    while (true) {
        hub.poll();
#if defined(RF32_TEXT_CONSOLE)
        readConsole();
#else
        rfxtrx.poll();
#endif
    }
}
