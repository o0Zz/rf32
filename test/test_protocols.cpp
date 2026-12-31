// Pulse protocols: encode -> pulses -> decode loopback, with receiver distortion and noise,
// plus decoding with the receive timings of the original ozHardware drivers.

#include <stdlib.h>
#include <string.h>

#include <string>

#include "rf32/protocols/arc.h"
#include "rf32/protocols/blyss.h"
#include "rf32/protocols/byron_sx.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/fine_offset_wh2.h"
#include "rf32/protocols/homeeasy_eu.h"
#include "rf32/protocols/lacrosse_tx.h"
#include "rf32/protocols/nexus.h"
#include "rf32/protocols/oregon.h"
#include "rf32/protocols/oregon_v1.h"
#include "rf32/protocols/kambrook.h"
#include "rf32/protocols/dooya.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/pulse_coding.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/somfy_rts.h"
#include "rf32/protocols/maverick_et73x.h"
#include "rf32/protocols/wt450.h"
#include "rf32/protocols/x10.h"
#include "rf32/protocols/x10_security.h"
#include "rf32/protocols/ambient_f007th.h"
#include "rf32/protocols/chacon_emw200.h"
#include "rf32/protocols/elro_ab400d.h"
#include "rf32/protocols/energenie5.h"
#include "rf32/protocols/energenie_ener002.h"
#include "rf32/protocols/hideki.h"
#include "rf32/protocols/impuls.h"
#include "rf32/protocols/lacrosse_tx141.h"
#include "rf32/protocols/lightwave_rf.h"
#include "rf32/protocols/livolo.h"
#include "rf32/protocols/rising_sun.h"
#include "rf32/protocols/select_plus.h"
#include "test_common.h"

using namespace rf32;
using rf32::protocols::PulseProtocol;

namespace test {

namespace {

struct Case {
    const char *label;
    Message sent;
    Message expected;
};

std::vector<Pulse> encode(const PulseProtocol &protocol, const Message &message) {
    RecordingSink sink;
    protocol.encode(message, sink);
    return sink.pulses;
}

void loopback(PulseProtocol &protocol, const Case &c, int maxSkew = 110) {
    check(protocol.validate(c.sent) == kSuccess, c.label, "validate");
    const std::vector<Pulse> clean = encode(protocol, c.sent);
    check(!clean.empty(), c.label, "encode produced pulses");

    const int skews[] = {0, maxSkew, -maxSkew};
    for (int skew : skews) {
        protocol.reset();
        const std::vector<Message> got = decodeAll(protocol, withNoise(distort(clean, skew)));
        char what[64];
        snprintf(what, sizeof(what), "decoded (skew %+d us)", skew);
        check(!got.empty(), c.label, what);
        for (const Message &m : got) {
            snprintf(what, sizeof(what), "content (skew %+d us)", skew);
            check(sameContent(m, c.expected), c.label, what);
        }
    }
}

Message dio(uint32_t sender, uint8_t unit, bool on, bool group) {
    Message m;
    m.protocol = ProtocolId::ChaconDio;
    m.address = sender;
    m.unit = unit;
    m.setGroup(group);
    m.command = on ? Command::On : Command::Off;
    m.rawCommand = on ? 1 : 0;
    return m;
}

Message somfy(uint32_t address, Command command, uint8_t raw, uint16_t rollingCode) {
    Message m;
    m.protocol = ProtocolId::SomfyRts;
    m.address = address;
    m.command = command;
    m.rawCommand = raw;
    m.setRollingCode(rollingCode);
    return m;
}

Message seamaid(uint16_t address, Command command, uint8_t raw) {
    Message m;
    m.protocol = ProtocolId::Seamaid;
    m.address = address;
    m.command = command;
    m.rawCommand = raw;
    return m;
}

Message nexus(uint8_t id, uint8_t channel, float temperature, float humidity, bool batteryLow) {
    Message m;
    m.protocol = ProtocolId::Nexus;
    m.address = id;
    m.unit = channel;
    m.setTemperature(temperature);
    m.setHumidity(humidity);
    m.setBatteryLow(batteryLow);
    return m;
}

Message rs(uint8_t id, float temperature, float rain) {
    Message m;
    m.protocol = ProtocolId::Rs8706w;
    m.address = id;
    m.setTemperature(temperature);
    m.setRain(rain);
    return m;
}

// Old driver receive timings (pulse, then gap per bit), as captured by the ozHardware drivers.
void push(std::vector<Pulse> &v, bool level, uint32_t us) {
    Pulse p;
    p.level = level;
    p.durationUs = us;
    v.push_back(p);
}

void testChaconDio() {
    protocols::ChaconDio p;
    Message sent = dio(0xC33C12, 2, true, false);
    loopback(p, {"dio on unit 2", sent, sent});
    sent = dio(0xD44B24, 0, false, false);
    loopback(p, {"dio off unit 0", sent, sent});
    sent = dio(0x3FFFFFF, 15, true, true);
    loopback(p, {"dio group max", sent, sent});

    // Standard HomeEasy timings (T = 275 us) must decode too
    std::vector<Pulse> v;
    const uint32_t value = (0x123456u << 6) | (1u << 4) | 0x5;  // on, unit 5
    for (int frame = 0; frame < 2; ++frame) {
        push(v, true, 275);
        push(v, false, 10000);
        push(v, true, 275);
        push(v, false, 2675);
        for (int i = 31; i >= 0; --i) {
            const bool b = (value >> i) & 1u;
            push(v, true, 275);
            push(v, false, b ? 1225 : 275);
            push(v, true, 275);
            push(v, false, b ? 275 : 1225);
        }
        push(v, true, 275);
        push(v, false, 10000);
    }
    p.reset();
    const std::vector<Message> got = decodeAll(p, v);
    const Message expected = dio(0x123456, 5, true, false);
    check(got.size() == 2, "dio homeeasy timings", "two frames");
    for (const Message &m : got) {
        check(sameContent(m, expected), "dio homeeasy timings", "content");
    }

    Message bad = dio(1u << 26, 0, true, false);
    check(p.validate(bad) == kInvalidParameters, "dio validate", "sender id too large");
}

void testSomfy() {
    // Frame codec
    uint8_t frame[protocols::SomfyRts::kFrameSize];
    protocols::SomfyRts::buildFrame(0x2, 0x1234, 0xABCDEF, frame);
    uint8_t button = 0;
    uint16_t code = 0;
    uint32_t address = 0;
    check(protocols::SomfyRts::parseFrame(frame, button, code, address), "somfy codec", "parse");
    check(button == 0x2 && code == 0x1234 && address == 0xABCDEF, "somfy codec", "fields");
    // Only the last byte: a flip in bytes 0-5 changes the same nibble of two clear bytes, and the
    // Somfy nibble checksum cannot see it.
    // Address big endian (byte 4 = most significant, as ESPSomfy-RTS)
    uint8_t clear4 = frame[4] ^ frame[3];
    check(clear4 == 0xAB, "somfy codec", "address byte order");
    frame[6] ^= 0x10;
    check(!protocols::SomfyRts::parseFrame(frame, button, code, address), "somfy codec", "corruption rejected");

    protocols::SomfyRts p;
    loopback(p, {"somfy up", somfy(0x1A2B3C, Command::Up, 0, 42), somfy(0x1A2B3C, Command::Up, 0x2, 42)});
    loopback(p, {"somfy down", somfy(0x000001, Command::Down, 0, 0xFFFF), somfy(0x000001, Command::Down, 0x4, 0xFFFF)});
    loopback(p, {"somfy my", somfy(0xFFFFFF, Command::Stop, 0, 0), somfy(0xFFFFFF, Command::Stop, 0x1, 0)});
    loopback(p, {"somfy prog raw", somfy(0x123456, Command::Raw, 0x8, 7), somfy(0x123456, Command::Prog, 0x8, 7)});
    loopback(p, {"somfy toggle", somfy(0x0A0B0C, Command::Toggle, 0, 9), somfy(0x0A0B0C, Command::Toggle, 0xC, 9)});
    loopback(p, {"somfy toggle raw", somfy(0x0A0B0C, Command::Raw, 0xC, 10),
                  somfy(0x0A0B0C, Command::Toggle, 0xC, 10)});
    loopback(p, {"somfy my+up raw", somfy(0x654321, Command::Raw, 0x3, 300), somfy(0x654321, Command::Raw, 0x3, 300)});

    check(p.frequencyHz() == 433420000, "somfy frequency", "433.42 MHz");
    check(p.validate(somfy(0x1000000, Command::Up, 0, 1)) == kInvalidParameters, "somfy validate", "address");
    check(p.validate(somfy(1, Command::On, 0, 1)) == kInvalidParameters, "somfy validate", "command");
}

void testSeamaid() {
    protocols::Seamaid p;
    const Message blue = protocols::Seamaid::message(protocols::SeamaidCode::Blue);
    check(p.validate(blue) == kSuccess && protocols::Seamaid::codeFor(blue) == 0x21 && blue.address == 0x800E, "seamaid",
          "message()");
    loopback(p, {"seamaid on", seamaid(0x800E, Command::On, 0), seamaid(0x800E, Command::On, 0x80)});
    loopback(p, {"seamaid off", seamaid(0x800E, Command::Off, 0), seamaid(0x800E, Command::Off, 0x8F)});
    loopback(p, {"seamaid blue", seamaid(0x800E, Command::Raw, 0x21), seamaid(0x800E, Command::Raw, 0x21)});
    loopback(p, {"seamaid blink", seamaid(0x1234, Command::Raw, 0x29), seamaid(0x1234, Command::Raw, 0x29)});
}

Message nexusTemperature(uint8_t id, uint8_t channel, float temperature, bool batteryLow) {
    Message m;
    m.protocol = ProtocolId::Nexus;
    m.address = id;
    m.unit = channel;
    m.setTemperature(temperature);
    m.setBatteryLow(batteryLow);
    return m;
}

std::vector<Pulse> digooRows(uint64_t row, int rows) {  // Old ozHardware driver timings: 550 / 890 / 1880
    std::vector<Pulse> v;
    push(v, false, 3900);
    for (int r = 0; r < rows; ++r) {
        for (int i = 35; i >= 0; --i) {
            push(v, true, 550);
            push(v, false, ((row >> i) & 1u) ? 1880 : 890);
        }
        push(v, true, 550);
        push(v, false, 3900);
    }
    return v;
}

void testNexus() {
    protocols::Nexus p;
    // Humidity sensors (Digoo R8H, Nexus...)
    loopback(p, {"nexus 21.5", nexus(0x5A, 1, 21.5f, 48, false), nexus(0x5A, 1, 21.5f, 48, false)});
    loopback(p, {"nexus negative", nexus(0xC3, 3, -7.3f, 91, true), nexus(0xC3, 3, -7.3f, 91, true)});
    // Temperature only sensors with a CRC (Rubicson)
    loopback(p, {"nexus crc 21.5", nexusTemperature(0x5A, 1, 21.5f, false), nexusTemperature(0x5A, 1, 21.5f, false)});
    loopback(p, {"nexus crc negative", nexusTemperature(0xC3, 4, -17.8f, true),
                 nexusTemperature(0xC3, 4, -17.8f, true)});

    // Digoo R8H as seen by the old driver: id 0x5A, battery ok, channel 1, 21.5 C, 48 %
    const uint64_t row = 0x5Aull << 28 | 1ull << 27 | 0ull << 24 | 215ull << 12 | 0xFull << 8 | 48;
    protocols::Nexus digoo;
    const std::vector<Message> got = decodeAll(digoo, digooRows(row, 2));
    check(got.size() == 1 && sameContent(got[0], nexus(0x5A, 1, 21.5f, 48, false)), "nexus digoo timings",
          "two rows decoded");
    digoo.reset();
    check(decodeAll(digoo, digooRows(row, 1)).empty(), "nexus single row", "not reported");
    digoo.reset();
    check(decodeAll(digoo, digooRows(row | 0x7F, 2)).empty(), "nexus bad row", "humidity 127 without CRC");
}

void testRs8706w() {
    protocols::Rs8706w p;
    loopback(p, {"rs8706w 12.3", rs(0x42, 12.3f, 7), rs(0x42, 12.3f, 7)});
    loopback(p, {"rs8706w negative", rs(0x01, -4.5f, 0), rs(0x01, -4.5f, 0)});
}

void testPt2262() {
    using protocols::Pt2262;
    Pt2262 p;
    for (uint32_t code : {0xABCDE2u, 0x000001u, 0xFFFFFEu, 0x155554u}) {
        for (uint16_t pulseUs : {250, 350, 500}) {
            const Message sent = Pt2262::message(code, pulseUs);
            loopback(p, {"pt2262", sent, sent});
            p.reset();
            const std::vector<Message> got = decodeAll(p, withNoise(distort(encode(p, sent), 110)));
            check(!got.empty() && got[0].pulseUs == pulseUs && Pt2262::codeFor(got[0]) == code, "pt2262",
                  "code and pulse length measured");
        }
    }

    // One row is not enough (no checksum), two different rows neither
    Message once = Pt2262::message(0xABCDE2);
    once.repeat = 1;
    Message other = Pt2262::message(0xABCDE4);
    other.repeat = 1;
    std::vector<Pulse> v;
    push(v, false, 20000);
    for (const Message &m : {once, other, once}) {
        const std::vector<Pulse> row = encode(p, m);
        v.insert(v.end(), row.begin(), row.end());
    }
    p.reset();
    check(decodeAll(p, v).empty(), "pt2262 single rows", "not reported");

    Message bad = Pt2262::message(0xABCDE2, 50);
    check(p.validate(bad) == kInvalidParameters, "pt2262 validate", "pulse too short");
    bad = Pt2262::message(0xABCDE2);
    bad.address = 0x100000;
    check(p.validate(bad) == kInvalidParameters, "pt2262 validate", "address");
}

Message arc(char house, uint8_t unit, bool on) {
    Message m = protocols::Arc::message(house, unit, on);
    m.rawCommand = on ? 1 : 0;
    return m;
}

void testArc() {
    protocols::Arc p;
    loopback(p, {"arc A1 on", protocols::Arc::message('A', 1, true), arc('A', 1, true)});
    loopback(p, {"arc P16 off", protocols::Arc::message('P', 16, false), arc('P', 16, false)});
    loopback(p, {"arc C6 on", protocols::Arc::message('C', 6, true), arc('C', 6, true)});

    // Remote captured in the RFXCOM user guide (RFX User Guide 1.17, RAW data)
    const uint16_t capture[] = {264, 1138, 306, 1127, 308, 1127, 1044, 443,  304, 1140, 305, 1128, 305,
                                1134, 305, 1133, 305, 1136, 307,  1136, 301,  1131, 307, 1132, 304, 1138,
                                306, 1134, 305, 1129, 306, 1130,  307,  1133, 312, 1132, 304, 1130, 1044,
                                441, 305,  1137, 1047, 439, 307, 1130, 307, 1135, 302, 11000};
    std::vector<Pulse> v;
    push(v, false, 11000);
    for (int row = 0; row < 2; ++row) {
        for (size_t i = 0; i < sizeof(capture) / sizeof(capture[0]); ++i) {
            push(v, i % 2 == 0, capture[i]);
        }
    }
    p.reset();
    std::vector<Message> got = decodeAll(p, v);
    check(got.size() == 1 && sameContent(got[0], arc('C', 1, false)), "arc capture", "C1 off");
    protocols::Pt2262 generic;
    got = decodeAll(generic, v);
    check(got.size() == 1 && protocols::Pt2262::codeFor(got[0]) == 0x100014 && within(got[0].pulseUs, 355, 365),
          "arc capture", "as a PT2262 code");

    // Any other PT2262 code is not ARC
    p.reset();
    check(decodeAll(p, withNoise(encode(generic, protocols::Pt2262::message(0xABCDE2)))).empty(), "arc",
          "other code ignored");
    check(p.validate(arc('Q', 1, true)) == kInvalidParameters && p.validate(arc('A', 0, true)) == kInvalidParameters &&
              p.validate(arc('A', 17, true)) == kInvalidParameters,
          "arc validate", "house and unit range");
}

// Oregon transmitter written from the protocol description: `message` is the list of nibbles in the
// order they are sent, checksum included (or not: added by withChecksum).
std::vector<Pulse> oregon(int version, const std::string &message, char sync = 'A') {
    const bool v2 = version == 2;
    std::vector<bool> bits(v2 ? 16 : 24, true);
    for (char c : sync + message + "00") {  // Sync, message, two unknown nibbles
        const int nibble = c <= '9' ? c - '0' : c - 'A' + 10;
        for (int i = 0; i < 4; ++i) {
            bits.push_back((nibble >> i) & 1);
        }
    }
    RecordingSink sink;
    for (int copy = 0; copy < (v2 ? 2 : 1); ++copy) {
        for (bool bit : bits) {
            if (v2) {
                sink.pulse(!bit, 488);
                sink.pulse(bit, 488);
            }
            sink.pulse(bit, 488);
            sink.pulse(!bit, 488);
        }
        sink.pulse(false, 10000);
    }
    return distort(sink.pulses, v2 ? -93 : -138);  // The sensors cut the end of the pulses
}

std::string withChecksum(const std::string &message, size_t first = 0) {
    int sum = 0;
    for (size_t i = first; i < message.size(); ++i) {
        const char c = message[i];
        sum += c <= '9' ? c - '0' : c - 'A' + 10;
    }
    const char *digits = "0123456789ABCDEF";
    return message + digits[sum & 0xF] + digits[(sum >> 4) & 0xF];
}

Message oregonReading(uint32_t address, uint8_t channel, bool batteryLow) {
    Message m;
    m.protocol = ProtocolId::Oregon;
    m.address = address;
    m.unit = channel;
    m.setBatteryLow(batteryLow);
    return m;
}

void testOregon() {
    protocols::Oregon p;
    const auto expect = [&p](const char *label, int version, const std::string &message, const Message &expected,
                             char sync = 'A') {
        for (int skew : {0, 110, -110}) {
            p.reset();
            const std::vector<Message> got = decodeAll(p, withNoise(distort(oregon(version, message, sync), skew)));
            check(got.size() == (version == 2 ? 2u : 1u), label, "every copy decoded");
            for (const Message &m : got) {
                check(sameContent(m, expected), label, "content");
            }
        }
    };

    // Received from real sensors: the THGR122NX examples of the protocol description, and the WGR800
    // message of the rtl_433 source
    Message m = oregonReading(0x1D2085, 4, true);
    m.setTemperature(-8.4f);
    m.setHumidity(28);
    expect("oregon THGR122NX -8.4", 2, "1D20485C480882835", m);
    m = oregonReading(0x1D206B, 1, false);
    m.setTemperature(19.0f);
    m.setHumidity(37);
    expect("oregon THGR122NX 19.0", 2, "1D2016B1091073A14", m);
    m = oregonReading(0x19840E, 0, false);
    m.setWind(0, 0, 0);
    expect("oregon WGR800 no wind", 3, "198400E000C00000003", m);

    // One of each data format
    m = oregonReading(0xF0241A, 2, false);
    m.setTemperature(21.7f);
    m.setHumidity(54);
    expect("oregon THGR810", 3, withChecksum("F82421A07120450"), m);
    m = oregonReading(0xEC4073, 2, true);
    m.setTemperature(-12.3f);
    expect("oregon THN132N", 2, withChecksum("EC4027343218"), m);
    m = oregonReading(0xEC4173, 1, false);
    m.setTemperature(123.4f);
    expect("oregon AWR129", 2, withChecksum("EC4117304321"), m);
    m = oregonReading(0x198424, 1, false);
    m.setWind(4.5f, 12.3f, 270);
    expect("oregon WGR800", 3, withChecksum("19841240C00321540"), m);
    m = oregonReading(0x3D0024, 1, false);
    m.setWind(4.5f, 12.3f, 305);
    expect("oregon WGR968", 2, withChecksum("3D001240503321540"), m);
    m = oregonReading(0x291424, 0, false);
    m.setRain(123456 * 0.0254f);  // 123.456 inches
    expect("oregon PCR800", 3, withChecksum("291402401000654321"), m);
    m = oregonReading(0x2D1024, 0, false);
    m.setRain(1234.5f);
    expect("oregon RGR968", 2, withChecksum("2D10024000054321"), m);

    // Pressure: the BTHR918 and BTHR968 readings of the rtl_433 test captures (same values)
    m = oregonReading(0x5D5041, 0, false);
    m.setTemperature(22.2f);
    m.setHumidity(58);
    m.setPressure(1009);
    expect("oregon BTHR918", 2, withChecksum("5D50041022208506D00"), m);
    m = oregonReading(0x5D6072, 0, false);
    m.setTemperature(20.9f);
    m.setHumidity(45);
    m.setPressure(1005);
    expect("oregon BTHR968", 2, withChecksum("5D60072090205405900"), m);
    m = oregonReading(0x5D5312, 3, false);
    m.setTemperature(-1.5f);
    m.setHumidity(80);
    m.setPressure(0xA4 * 2 + 1 + 600);
    expect("oregon BTHGN129", 2, withChecksum("5D53312051080804A10"), m);
    // UV index (the UVR128 of the rtl_433 test captures: id 150, UV 6)
    m = oregonReading(0xEC7069, 0, false);
    m.setUv(6);
    expect("oregon UVR128", 2, withChecksum("EC7006906000"), m);
    m = oregonReading(0xD87423, 1, true);
    m.setUv(7);
    expect("oregon UVN800", 3, withChecksum("D874123470000"), m);

    // OWL energy monitors (rtl_433 field positions): 100 x 0.07 A at 230 V, total 3600000 x 0.07 A.s
    m = Message();
    m.protocol = ProtocolId::Oregon;
    m.address = 0xC16005;
    m.setPower(100 * 0.07f * 230.0f);
    m.setEnergy(3600000 * 0.07f * 230.0f / 3600000.0f * 1.12f);
    expect("oregon CM160", 3, withChecksum("2005004600008EE6300000", 1), m);
    // CM180: sync 2, power 0x0A0 x 16 x 1.00625 W, total 7200000 Ws = 2 kWh in the frames of sequence 0
    m.address = 0xC1801230;
    m.fields = 0;
    m.setBatteryLow(false);
    m.setPower(0xA0 * 16 * 1.00625f);
    m.setEnergy(2.0f);
    expect("oregon CM180 with total", 3, withChecksum("6032100A000DDD60000000"), m, '2');
    m.fields = 0;
    m.setBatteryLow(true);
    m.setPower(0xA0 * 16 * 1.00625f);
    expect("oregon CM180 power only", 3, withChecksum("6132110A000DDD60000000"), m, '2');
    p.reset();
    check(decodeAll(p, oregon(3, withChecksum("6032100A000DDD60000000"))).empty(), "oregon CM180",
          "only after its own sync nibble");

    // Rejected: wrong checksum, not a BCD digit, unknown sensor
    for (const std::string &message :
         {std::string("1D2016B1091073A24"), withChecksum("1D2016B1A91073A"), withChecksum("123416B1091073A")}) {
        p.reset();
        check(decodeAll(p, withNoise(oregon(2, message))).empty(), "oregon bad message", message.c_str());
    }
    check(p.validate(m) == kNotSupported, "oregon validate", "receive only");
}

Message sensor(ProtocolId protocol, uint8_t id, uint8_t unit);

// Oregon v1 transmission of 32 data bits (first bit in bit 0), the sensor timings of rtl_433:
// pulses stretched to 1748 / 3216 us, gaps shortened to 1176 / 2640 us.
std::vector<Pulse> oregonV1Bits(uint32_t bits) {
    std::vector<Pulse> halves;
    for (int i = 0; i < 32; ++i) {
        const bool bit = (bits >> i) & 1u;
        halves.push_back({bit, 1465});
        halves.push_back({!bit, 1465});
    }
    std::vector<Pulse> v;
    push(v, false, 15000);
    for (int copy = 0; copy < 2; ++copy) {
        for (int i = 0; i < 12; ++i) {
            push(v, true, 1748);
            push(v, false, i == 11 ? 4200 : 1176);
        }
        push(v, true, 5780);
        push(v, false, 5200);
        for (size_t i = 0; i < halves.size();) {  // Merge the halves of the same level
            size_t n = 1;
            while (i + n < halves.size() && halves[i + n].level == halves[i].level) {
                ++n;
            }
            const bool level = halves[i].level;
            if (i == 0 && !level) {
                v.back().durationUs += 1176;  // The low first half of a 0 is in the sync gap
            } else {
                push(v, level, level ? (n == 1 ? 1748 : 3216) : (n == 1 ? 1176 : 2640));
            }
            i += n;
        }
        push(v, false, 15000);
    }
    return v;
}

void testOregonV1() {
    protocols::OregonV1 p;
    Message m = sensor(ProtocolId::OregonV1, 0x0A, 2);
    m.setTemperature(21.7f);
    m.setBatteryLow(false);
    loopback(p, {"oregon v1 21.7", m, m}, 300);
    m = sensor(ProtocolId::OregonV1, 0x03, 3);
    m.setTemperature(-12.4f);
    m.setBatteryLow(true);
    loopback(p, {"oregon v1 -12.4", m, m}, 300);

    // A frame built from the rtl_433 layout with the distorted timings of real sensors:
    // id 5, channel 1, 23.6 C (nibbles 6 3 2), checksum with the carry of the sum
    uint32_t bits = 0x00023605;
    uint32_t sum = (bits & 0xFF) + ((bits >> 8) & 0xFF) + ((bits >> 16) & 0xFF);
    bits |= static_cast<uint32_t>(((sum & 0xFF) + (sum >> 8)) & 0xFF) << 24;
    p.reset();
    std::vector<Message> got = decodeAll(p, oregonV1Bits(bits));
    Message expected = sensor(ProtocolId::OregonV1, 5, 1);
    expected.setTemperature(23.6f);
    expected.setBatteryLow(false);
    check(got.size() == 2 && sameContent(got[0], expected) && sameContent(got[1], expected), "oregon v1 timings",
          "stretched pulses, both copies");
    // Negative, battery low, channel 3, first bit 1
    bits = 0x00A99889;
    sum = (bits & 0xFF) + ((bits >> 8) & 0xFF) + ((bits >> 16) & 0xFF);
    bits |= static_cast<uint32_t>(((sum & 0xFF) + (sum >> 8)) & 0xFF) << 24;
    p.reset();
    got = decodeAll(p, oregonV1Bits(bits));
    expected = sensor(ProtocolId::OregonV1, 9, 3);
    expected.setTemperature(-99.8f);
    expected.setBatteryLow(true);
    check(!got.empty() && sameContent(got[0], expected), "oregon v1 timings", "-99.8 C, battery low, channel 3");
    // Checksum of the protocol description: sum 0x1B9 gives 0xBA (bytes 01 FF B9). Valid checksum,
    // but the temperature nibbles are not BCD: rejected
    p.reset();
    check(decodeAll(p, oregonV1Bits(0xBAB9FF01)).empty(), "oregon v1", "not BCD rejected");
    // Bad checksum
    p.reset();
    check(decodeAll(p, oregonV1Bits(0x11023605)).empty(), "oregon v1", "bad checksum rejected");
    check(p.validate(sensor(ProtocolId::OregonV1, 16, 1)) == kInvalidParameters, "oregon v1 validate", "id");
}

Message sensor(ProtocolId protocol, uint8_t id, uint8_t unit) {
    Message m;
    m.protocol = protocol;
    m.address = id;
    m.unit = unit;
    return m;
}

Message lacrosseTemperature(uint8_t id, float temperature) {
    Message m = sensor(ProtocolId::LaCrosseTx, id, 0);
    m.setTemperature(temperature);
    return m;
}

Message lacrosseHumidity(uint8_t id, float humidity) {
    Message m = sensor(ProtocolId::LaCrosseTx, id, 0);
    m.setHumidity(humidity);
    return m;
}

Message fineOffset(uint8_t id, float temperature, int humidity) {
    Message m = sensor(ProtocolId::FineOffsetWh2, id, 0);
    m.setTemperature(temperature);
    if (humidity >= 0) {
        m.setHumidity(static_cast<float>(humidity));
    }
    return m;
}

void testLaCrosse() {
    protocols::LaCrosseTx p;
    loopback(p, {"lacrosse 21.5", lacrosseTemperature(0x5A, 21.5f), lacrosseTemperature(0x5A, 21.5f)});
    loopback(p, {"lacrosse -7.3", lacrosseTemperature(0x01, -7.3f), lacrosseTemperature(0x01, -7.3f)});
    loopback(p, {"lacrosse humidity", lacrosseHumidity(0x7F, 48), lacrosseHumidity(0x7F, 48)});

    // Row of rtl_433's layout built by hand: id 0x2C, 23.5 C -> value 735 (odd: parity bit 1)
    const uint64_t row = 0x0A0ull << 32 | (0x2Cull << 1 | 1u) << 24 | 0x735ull << 12 | 0x73ull << 4;
    uint64_t sum = 0;
    for (int i = 0; i < 10; ++i) {
        sum += (row >> (4 * (10 - i))) & 0xF;
    }
    std::vector<Pulse> v;
    push(v, false, 30000);
    for (int i = 43; i >= 0; --i) {
        push(v, true, (((row | (sum & 0xF)) >> i) & 1u) ? 550 : 1400);
        push(v, false, i ? 1000 : 30000);
    }
    std::vector<Message> got = decodeAll(p, v);
    check(got.size() == 1 && got[0].address == 0x2C && got[0].temperature > 23.49f && got[0].temperature < 23.51f,
          "lacrosse row", "id and temperature (odd parity bit set)");
    v[2 * (44 - 20) + 1].durationUs = 550 + 1400 - v[2 * (44 - 20) + 1].durationUs;  // Flip one value bit
    p.reset();
    check(decodeAll(p, v).empty(), "lacrosse row", "parity error rejected");

    Message both = lacrosseTemperature(1, 20);
    both.setHumidity(50);
    check(p.validate(both) == kInvalidParameters, "lacrosse validate", "one value per message");
    check(p.validate(lacrosseTemperature(1, 50)) == kInvalidParameters, "lacrosse validate", "temperature range");
}

void testFineOffset() {
    protocols::FineOffsetWh2 p;
    loopback(p, {"fine offset 21.5", fineOffset(0xA7, 21.5f, 48), fineOffset(0xA7, 21.5f, 48)});
    loopback(p, {"fine offset -12.3", fineOffset(0x01, -12.3f, 91), fineOffset(0x01, -12.3f, 91)});
    loopback(p, {"fine offset temperature only", fineOffset(0x3C, 4.0f, -1), fineOffset(0x3C, 4.0f, -1)});

    // CRC-8/NRSC-5 (poly 0x31, init 0xFF, MSB first): check value of "123456789" is 0xF7
    const uint8_t digits[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    check(protocols::crc8(digits, sizeof(digits), 0x31, 0xFF) == 0xF7, "crc8", "poly 0x31, MSB first");
}

void sendHomeEasyFrame(std::vector<Pulse> &v, uint32_t address, uint16_t word) {
    const uint64_t frame = 0x63Cull << 46 | static_cast<uint64_t>(address) << 14 | word;
    for (int i = 56; i >= 0; --i) {
        push(v, true, 275);
        push(v, false, ((frame >> i) & 1u) ? 1375 : 275);
    }
    push(v, true, 275);
    push(v, false, 7150);
}

void testHomeEasyEu() {
    using protocols::HomeEasyEu;
    HomeEasyEu p;
    loopback(p, {"homeeasy on", HomeEasyEu::message(0x79B2A5C3, 11, true), HomeEasyEu::message(0x79B2A5C3, 11, true)});
    loopback(p, {"homeeasy off", HomeEasyEu::message(0x00000001, 0, false), HomeEasyEu::message(0x00000001, 0, false)});
    loopback(p, {"homeeasy group on", HomeEasyEu::message(0xBC7723E3, 7, true, true),
                 HomeEasyEu::message(0xBC7723E3, 7, true, true)});
    loopback(p, {"homeeasy group off", HomeEasyEu::message(0xFFFFFFFF, 63, false, true),
                 HomeEasyEu::message(0xFFFFFFFF, 63, false, true)});

    // Command words of the RFLink Plugin_015 examples (two frames each: no checksum)
    struct Example {
        const char *label;
        uint32_t address;
        uint16_t word;
        Message expected;
    } examples[] = {
        {"HE842 off", 0x7A7322C7, 0x23CB, HomeEasyEu::message(0x7A7322C7, 0x0B, false)},
        {"HE842 on", 0x7A7322C7, 0x25CB, HomeEasyEu::message(0x7A7322C7, 0x0B, true)},
        {"HE844 all on", 0x78F664C7, 0x22C7, HomeEasyEu::message(0x78F664C7, 0x07, true, true)},
        {"HE844 all off", 0x78F664C7, 0x21C7, HomeEasyEu::message(0x78F664C7, 0x07, false, true)},
        {"HE301 group on", 0xBC7723E3, 0x32C7, HomeEasyEu::message(0xBC7723E3, 0x07, true, true)},
        {"HE301 group off", 0xBC7723E3, 0x31C7, HomeEasyEu::message(0xBC7723E3, 0x07, false, true)},
    };
    for (const Example &e : examples) {
        std::vector<Pulse> v;
        push(v, false, 20000);
        sendHomeEasyFrame(v, e.address, e.word);
        sendHomeEasyFrame(v, e.address, e.word);
        p.reset();
        const std::vector<Message> got = decodeAll(p, v);
        check(got.size() == 1 && sameContent(got[0], e.expected), "homeeasy rflink", e.label);
    }

    std::vector<Pulse> once;
    push(once, false, 20000);
    sendHomeEasyFrame(once, 0x7A7322C7, 0x23CB);
    p.reset();
    check(decodeAll(p, once).empty(), "homeeasy single frame", "not reported");
    check(p.validate(HomeEasyEu::message(1, 64, true)) == kInvalidParameters, "homeeasy validate", "channel");
}

void testX10() {
    using protocols::X10;
    X10 p;
    for (char house : {'A', 'C', 'M', 'P'}) {
        for (uint8_t unit : {1, 2, 5, 9, 16}) {
            for (bool on : {true, false}) {
                const Message m = X10::message(house, unit, on);
                loopback(p, {"x10", m, m});
            }
        }
    }
    Message all = X10::message('B', 0, true);
    all.setGroup(true);
    loopback(p, {"x10 all lights on", all, all});
    all.command = Command::Off;
    loopback(p, {"x10 all units off", all, all});
    Message dim = X10::message('D', 0, true);
    dim.command = Command::Raw;
    dim.rawCommand = X10::kDim;
    loopback(p, {"x10 dim", dim, dim});

    // A1 on is 0x609F00FF, A1 off 0x609F20DF (house A = 0110, unit 1 = all unit bits 0)
    std::vector<Pulse> v;
    push(v, false, 40000);
    push(v, true, 9000);
    push(v, false, 4500);
    for (int i = 31; i >= 0; --i) {
        push(v, true, 562);
        push(v, false, ((0x609F20DFu >> i) & 1u) ? 1687 : 562);
    }
    push(v, true, 562);
    push(v, false, 40000);
    const std::vector<Message> got = decodeAll(p, v);
    check(got.size() == 1 && got[0].address == 0 && got[0].unit == 1 && got[0].command == Command::Off, "x10 code",
          "A1 off");
    v[4 + 2 * 20].durationUs = 1687;  // Bit 3 of byte 3 set: no longer the complement of byte 4
    p.reset();
    check(decodeAll(p, v).empty(), "x10 code", "bad complement rejected");
    check(p.validate(X10::message('A', 17, true)) == kInvalidParameters, "x10 validate", "unit");
}

// X10 security transmission: 9 ms / 4.5 ms header, 41 bits (5 bytes then the even parity bit), stop
// pulse, sent 5 times.
std::vector<Pulse> x10Security(uint16_t id, uint8_t event) {
    const uint8_t b0 = static_cast<uint8_t>(id >> 8);
    const uint8_t bytes[5] = {b0, static_cast<uint8_t>(b0 ^ 0x0F), event, static_cast<uint8_t>(~event),
                              static_cast<uint8_t>(id)};
    std::vector<bool> bits;
    int ones = 0;
    for (uint8_t b : bytes) {
        for (int i = 7; i >= 0; --i) {
            bits.push_back((b >> i) & 1);
            ones += (b >> i) & 1;
        }
    }
    bits.push_back(ones & 1);
    std::vector<Pulse> v;
    push(v, false, 40000);
    for (int copy = 0; copy < 5; ++copy) {
        push(v, true, 9000);
        push(v, false, 4500);
        for (bool bit : bits) {
            push(v, true, 562);
            push(v, false, bit ? 1687 : 562);
        }
        push(v, true, 562);
        push(v, false, 40000);
    }
    return v;
}

void testX10Security() {
    protocols::X10Security p;
    const auto expect = [&p](const char *label, uint16_t id, uint8_t event, Command command, bool batteryLow) {
        for (int skew : {0, 120, -120}) {
            p.reset();
            const std::vector<Message> got = decodeAll(p, withNoise(distort(x10Security(id, event), skew)));
            check(got.size() == 5, label, "every copy decoded");
            for (const Message &m : got) {
                check(m.protocol == ProtocolId::X10Security && m.address == id && m.unit == 0 &&
                          m.command == command && m.rawCommand == (event & 0xFE) && m.has(field::kBattery) &&
                          m.batteryLow == batteryLow,
                      label, "content");
            }
        }
    };
    // Events of the rtl_433 test captures: DS10A f58e closed / open, 3133 with the battery low
    expect("x10 security f58e closed", 0xF58E, 0x84, Command::Off, false);
    expect("x10 security f58e open", 0xF58E, 0x04, Command::On, false);
    expect("x10 security 3133 closed, delay", 0x3133, 0x81, Command::Off, true);
    expect("x10 security 3133 open, delay", 0x3133, 0x01, Command::On, true);
    expect("x10 security 3133 closed", 0x3133, 0x85, Command::Off, true);
    expect("x10 security tamper", 0x1234, 0x44, Command::On, false);
    expect("x10 security motion", 0x1234, 0x0C, Command::On, false);
    expect("x10 security no motion", 0x1234, 0xCC, Command::Off, false);
    expect("x10 security arm", 0x1234, 0x06, Command::Raw, false);
    expect("x10 security KR15 panic", 0x1234, 0x88, Command::Raw, false);
    expect("x10 security lights on", 0x1234, 0x42, Command::Raw, false);

    // Bad parity, bad id check, bad event complement
    std::vector<Pulse> v = x10Security(0xF58E, 0x84);
    v[3 + 2 * 40].durationUs = v[3 + 2 * 40].durationUs == 562 ? 1687 : 562;  // Parity bit of the first copy
    p.reset();
    check(decodeAll(p, v).size() == 4, "x10 security", "bad parity rejected");
    v = x10Security(0xF58E, 0x84);
    v[3 + 2 * 4].durationUs = v[3 + 2 * 4].durationUs == 562 ? 1687 : 562;   // Byte 0 bit 3 and
    v[3 + 2 * 12].durationUs = v[3 + 2 * 12].durationUs == 562 ? 1687 : 562;  // byte 1 bit 3: parity kept
    p.reset();
    check(decodeAll(p, v).size() == 4, "x10 security", "id check rejected");
    v = x10Security(0xF58E, 0x84);
    v[3 + 2 * 16].durationUs = v[3 + 2 * 16].durationUs == 562 ? 1687 : 562;  // Event bit 7 and
    v[3 + 2 * 31].durationUs = v[3 + 2 * 31].durationUs == 562 ? 1687 : 562;  // complement bit 0
    p.reset();
    check(decodeAll(p, v).size() == 4, "x10 security", "event complement rejected");

    // X10 lighting does not take security frames, nor the reverse
    protocols::X10 lighting;
    check(decodeAll(lighting, x10Security(0xF58E, 0x84)).empty(), "x10 security", "not X10 lighting");
    p.reset();
    check(decodeAll(p, encode(lighting, protocols::X10::message('A', 1, true))).empty(), "x10 security",
          "X10 lighting ignored");
    check(p.validate(protocols::X10::message('A', 1, true)) == kNotSupported, "x10 security validate",
          "receive only");
}

void testByronSx() {
    using protocols::ByronSx;
    ByronSx p;
    loopback(p, {"byron 0xFF 1", ByronSx::message(0xFF, 1), ByronSx::message(0xFF, 1)});
    loopback(p, {"byron 0x01 1", ByronSx::message(0x01, 1), ByronSx::message(0x01, 1)});
    loopback(p, {"byron 0x5A 13", ByronSx::message(0x5A, 13), ByronSx::message(0x5A, 13)});

    // Capture of the RFLink Plugin_072 comments: 250 / 550 us, 111111110001 -> 0xFF, sound 1
    std::vector<Pulse> v;
    for (int frame = 0; frame < 3; ++frame) {
        push(v, false, 2825);
        push(v, true, 250);
        for (int i = 11; i >= 0; --i) {
            const bool one = (0xFF1 >> i) & 1u;
            push(v, false, one ? 550 : 250);
            push(v, true, one ? 250 : 550);
        }
    }
    push(v, false, 2825);
    const std::vector<Message> got = decodeAll(p, v);
    check(!got.empty() && sameContent(got[0], ByronSx::message(0xFF, 1)), "byron capture", "0xFF sound 1");

    Message once = ByronSx::message(0x12, 3);
    once.repeat = 1;
    p.reset();
    check(decodeAll(p, withNoise(encode(p, once))).empty(), "byron single frame", "not reported");
    check(p.validate(ByronSx::message(0, 0)) == kInvalidParameters, "byron validate", "zero frame");
}

// A frame of one protocol must not decode as another.
// --- PT2262 remote families (RFXCOM Lighting1) ---

// PT2262 code as received from `protocol`'s frames: what a plain PT2262 decoder reads.
uint32_t pt2262Code(const PulseProtocol &protocol, const Message &message) {
    protocols::Pt2262 raw;
    const std::vector<Message> got = decodeAll(raw, withNoise(encode(protocol, message)));
    return got.empty() ? 0xFFFFFFFF : protocols::Pt2262::codeFor(got[0]);
}

std::vector<Pulse> pt2262Frames(uint32_t code, uint32_t pulseUs) {
    std::vector<Pulse> v;
    for (int r = 0; r < 4; ++r) {
        for (int i = 23; i >= 0; --i) {
            const bool bit = (code >> i) & 1u;
            push(v, true, bit ? 3 * pulseUs : pulseUs);
            push(v, false, bit ? pulseUs : 3 * pulseUs);
        }
        push(v, true, pulseUs);
        push(v, false, 31 * pulseUs);
    }
    return v;
}

void testLighting1Family() {
    using protocols::ChaconEmw200;
    using protocols::ElroAb400d;
    using protocols::Energenie5;
    using protocols::Impuls;
    using protocols::RisingSun;
    ElroAb400d elro;
    Impuls impuls;
    ChaconEmw200 emw200;
    RisingSun risingSun;
    Energenie5 energenie;

    loopback(elro, {"elro on", ElroAb400d::message(0x16, 0x10, true), ElroAb400d::message(0x16, 0x10, true)});
    loopback(elro, {"elro off", ElroAb400d::message(0x01, 0x03, false), ElroAb400d::message(0x01, 0x03, false)});
    loopback(impuls, {"impuls on", Impuls::message(0x13, 0x02, true), Impuls::message(0x13, 0x02, true)}, 40);
    loopback(impuls, {"impuls off", Impuls::message(0x01, 0x10, false), Impuls::message(0x01, 0x10, false)}, 40);
    loopback(emw200, {"emw200 B3 on", ChaconEmw200::message('B', 3, true), ChaconEmw200::message('B', 3, true)});
    loopback(emw200, {"emw200 C1 off", ChaconEmw200::message('C', 1, false), ChaconEmw200::message('C', 1, false)});
    loopback(risingSun, {"risingsun on", RisingSun::message(2, 4, true), RisingSun::message(2, 4, true)});
    loopback(risingSun, {"risingsun off", RisingSun::message(0, 1, false), RisingSun::message(0, 1, false)});
    loopback(energenie, {"energenie on", Energenie5::message(21, 3, true), Energenie5::message(21, 3, true)});
    loopback(energenie, {"energenie off", Energenie5::message(0, 5, false), Energenie5::message(0, 5, false)});

    // Symbols as rc-switch sends them ('0' = 00, 'F' = 01, '1' = 11)
    check(pt2262Code(elro, ElroAb400d::message(0x1F, 0x10, true)) == 0x000551, "elro symbols",
          "switchOn(\"11111\", \"10000\") = 000000FFFF0F");
    check(pt2262Code(risingSun, RisingSun::message(0, 1, true)) == 0x151555, "risingsun symbols",
          "type B switchOn(1, 1) = 0FFF0FFFFFFF");
    check(pt2262Code(emw200, ChaconEmw200::message('A', 1, true)) == 0x145557, "emw200 symbols", "0FF0FFFFFFF1");

    // Etekcity remote codes captured by users: 4478259 / 4478268 = F0F0F FFF01 01 / 10
    std::vector<Message> got = decodeAll(energenie, pt2262Frames(4478259, 190));
    check(!got.empty() && sameContent(got[0], Energenie5::message(21, 1, true)), "energenie capture", "on");
    energenie.reset();
    got = decodeAll(energenie, pt2262Frames(4478268, 190));
    check(!got.empty() && sameContent(got[0], Energenie5::message(21, 1, false)), "energenie capture", "off");

    // Energenie ENER002: 20-bit house address, socket 1..4 or all
    using protocols::EnergenieEner002;
    EnergenieEner002 ener002;
    loopback(ener002, {"ener002 1 on", EnergenieEner002::message(0x6C6C6, 1, true),
                       EnergenieEner002::message(0x6C6C6, 1, true)}, 60);
    loopback(ener002, {"ener002 4 off", EnergenieEner002::message(0xA5A5A, 4, false),
                       EnergenieEner002::message(0xA5A5A, 4, false)}, 60);
    loopback(ener002, {"ener002 all on", EnergenieEner002::message(0x00001, 0, true),
                       EnergenieEner002::message(0x00001, 0, true)}, 60);
    // pyenergenie: default house 0x6C6C6, socket 1 on = command bits 1111, socket 2 off = 0110
    check(pt2262Code(ener002, EnergenieEner002::message(0x6C6C6, 1, true)) == 0x6C6C6F &&
              pt2262Code(ener002, EnergenieEner002::message(0x6C6C6, 2, false)) == 0x6C6C66 &&
              pt2262Code(ener002, EnergenieEner002::message(0x6C6C6, 0, false)) == 0x6C6C6C,
          "ener002 codes", "pyenergenie command bits");
    ener002.reset();
    check(decodeAll(ener002, pt2262Frames(0x6C6C6F, 350)).empty(), "ener002", "350 us remote left to Pt2262");
    ener002.reset();
    check(decodeAll(ener002, pt2262Frames(0x6C6C61, 208)).empty(), "ener002", "unknown command bits");
    check(ener002.validate(EnergenieEner002::message(0x100000, 1, true)) == kInvalidParameters &&
              ener002.validate(EnergenieEner002::message(1, 5, true)) == kInvalidParameters,
          "ener002 validate", "address, socket");

    check(impuls.validate(Impuls::message(0, 1, true)) == kInvalidParameters, "impuls validate", "system 0");
    check(emw200.validate(ChaconEmw200::message('D', 1, true)) == kInvalidParameters, "emw200 validate", "channel D");

    // Hub order: the most specific format first, PT2262 (any code) last
    protocols::Arc arc;
    protocols::Pt2262 pt2262;
    PulseProtocol *order[] = {&risingSun, &emw200, &energenie, &ener002, &impuls, &arc, &elro, &pt2262};
    struct Sent {
        const PulseProtocol *by;
        Message message;
    };
    const Sent sent[] = {
        {&risingSun, RisingSun::message(1, 2, false)},
        {&emw200, ChaconEmw200::message('A', 1, false)},
        {&emw200, ChaconEmw200::message('C', 4, true)},
        {&energenie, Energenie5::message(7, 2, false)},
        {&ener002, EnergenieEner002::message(0x6C6C6, 3, true)},
        {&ener002, EnergenieEner002::message(0x12345, 0, false)},
        {&impuls, Impuls::message(0x10, 0x04, true)},
        {&arc, protocols::Arc::message('D', 7, false)},
        {&elro, ElroAb400d::message(0x0A, 0x08, true)},
        {&pt2262, protocols::Pt2262::message(0xABCDE2)},
    };
    for (const Sent &s : sent) {
        const std::vector<Pulse> pulses = withNoise(encode(*s.by, s.message));
        const PulseProtocol *first = nullptr;
        for (PulseProtocol *p : order) {
            p->reset();
            if (!decodeAll(*p, pulses).empty()) {
                first = p;
                break;
            }
        }
        check(first == s.by, s.by->name(), "reported by its own protocol first");
    }
}

// --- Hideki ---

// Pulses of an rtl_433 row ("{bits}hex", raw differential Manchester bits, carrier on first)
std::vector<Pulse> dmcRow(const char *hex, int bits) {
    std::vector<Pulse> v;
    push(v, false, 20000);
    bool level = true;
    for (int i = 0; i < bits; ++i) {
        char digit[2] = {hex[i / 4], 0};
        const bool one = (strtoul(digit, nullptr, 16) >> (3 - i % 4)) & 1u;
        if (one) {
            push(v, level, 488);
            push(v, !level, 488);
        } else {
            push(v, level, 976);
            level = !level;
        }
    }
    if (!level) {
        push(v, true, 100);
    }
    push(v, false, 20000);
    return v;
}

Message hideki(uint8_t id, uint8_t channel, float temperature, bool batteryLow) {
    Message m;
    m.protocol = ProtocolId::Hideki;
    m.address = id;
    m.unit = channel;
    m.setTemperature(temperature);
    m.setBatteryLow(batteryLow);
    return m;
}

void testHideki() {
    protocols::Hideki p;
    Message th = hideki(0x14, 1, 22.3f, false);
    th.setHumidity(73);
    loopback(p, {"hideki 22.3 73", th, th});
    Message cold = hideki(0x03, 5, -4.4f, true);
    cold.setHumidity(38);
    loopback(p, {"hideki -4.4", cold, cold});
    loopback(p, {"hideki thermometer", hideki(0x0E, 3, 8.8f, false), hideki(0x0E, 3, 8.8f, false)});

    // rtl_433_tests captures
    struct Row {
        const char *label;
        const char *hex;
        int bits;
        Message expected;
    };
    Message rain;
    rain.protocol = ProtocolId::Hideki;
    rain.unit = 4;
    rain.setRain(663.6f);
    rain.setBatteryLow(false);
    Message wind = hideki(0x02, 4, 17.5f, false);
    wind.setWind(0, 0, 315);
    const Row rows[] = {
        {"hideki capture 22.3", "06e9a310a3b5e0c5a0bc54c0", 90, th},
        {"hideki capture -4.4", "069da310addfeb8cc1915a40", 90, [] {
             Message m = hideki(0x03, 1, -4.4f, false);
             m.setHumidity(38);
             return m;
         }()},
        {"hideki capture thermometer", "06c4ab20beefe4c905", 72, hideki(0x0E, 3, 8.8f, false)},
        {"hideki capture rain", "06ff3331bd29fe6668ed80", 81, rain},
        {"hideki capture wind", "06df6519a513e144f8fffffffe7ebb54", 126, wind},
    };
    for (const Row &row : rows) {
        p.reset();
        const std::vector<Message> got = decodeAll(p, dmcRow(row.hex, row.bits));
        check(got.size() == 1 && sameContent(got[0], row.expected), row.label, "decoded");
    }

    // Cresta example (channel 2, id 0, 28.0 C, 51 %): first packet = rtl_433 row 06fea310afe5e1d401c3b540
    Message cresta = hideki(0, 2, 28.0f, false);
    cresta.setHumidity(51);
    cresta.repeat = 1;
    std::vector<Pulse> expected = dmcRow("06fea310afe5e1d401c3b540", 90);
    expected.erase(expected.begin());
    expected.pop_back();
    const std::vector<Pulse> sent = encode(p, cresta);
    bool same = sent.size() >= expected.size();
    for (size_t i = 0; same && i < expected.size(); ++i) {
        same = sent[i].level == expected[i].level && sent[i].durationUs == expected[i].durationUs;
    }
    check(same, "hideki encode", "same bits as the Cresta example");
}

// --- La Crosse TX141 ---

// Packets of logical bits with the given timings: sync pulse / gap, short / long pulse, bit period
std::vector<Pulse> tx141Packets(const uint8_t *bytes, int bits, int packets, uint32_t syncHigh, uint32_t syncLow,
                                uint32_t shortUs, uint32_t longUs, uint32_t periodUs, uint32_t lastGapUs) {
    std::vector<Pulse> v;
    push(v, false, 20000);
    for (int p = 0; p < packets; ++p) {
        for (int s = 0; s < 4; ++s) {
            push(v, true, syncHigh);
            push(v, false, syncLow);
        }
        for (int i = 0; i < bits; ++i) {
            const bool one = (bytes[i / 8] >> (7 - i % 8)) & 1u;
            const uint32_t high = one ? longUs : shortUs;
            push(v, true, high);
            push(v, false, i == bits - 1 ? lastGapUs : periodUs - high);
        }
    }
    push(v, false, 20000);
    return v;
}

void testLaCrosseTx141() {
    protocols::LaCrosseTx141 p;
    Message th = sensor(ProtocolId::LaCrosseTx141, 67, 0);
    th.setTemperature(9.3f);
    th.setHumidity(73);
    th.setBatteryLow(false);
    loopback(p, {"tx141th 9.3", th, th}, 60);
    Message w = sensor(ProtocolId::LaCrosseTx141, 0, 2);
    w.address = 0x15641;
    w.setTemperature(-6.7f);
    w.setHumidity(81);
    w.setBatteryLow(true);
    loopback(p, {"tx141w", w, w}, 60);

    // rtl_433_tests captures, with their measured timings
    const uint8_t thBytes[] = {0x43, 0x02, 0x51, 0x49, 0xD8};
    p.reset();
    std::vector<Message> got = decodeAll(p, tx141Packets(thBytes, 40, 12, 745, 930, 145, 360, 700, 600));
    check(!got.empty() && sameContent(got[0], th), "tx141th capture", "id 67, 9.3 C, 73 %");

    const uint8_t bv2[] = {0x75, 0x92, 0xBD, 0x1C, 0xC0};
    Message bv2Expected = sensor(ProtocolId::LaCrosseTx141, 117, 1);
    bv2Expected.setTemperature(20.1f);
    bv2Expected.setBatteryLow(false);
    p.reset();
    got = decodeAll(p, tx141Packets(bv2, 37, 3, 968, 980, 224, 468, 732, 1228));
    check(!got.empty() && sameContent(got[0], bv2Expected), "tx141-bv2 capture", "id 117, 20.1 C");
    p.reset();
    check(decodeAll(p, tx141Packets(bv2, 37, 1, 968, 980, 224, 468, 732, 1228)).empty(), "tx141-bv2 single",
          "not reported");

    const uint8_t w1[] = {0x09, 0x56, 0x41, 0x01, 0x23, 0x70, 0x51, 0x48, 0x00};
    Message w1Expected = sensor(ProtocolId::LaCrosseTx141, 0, 0);
    w1Expected.address = 0x15641;
    w1Expected.setTemperature(6.7f);
    w1Expected.setHumidity(81);
    w1Expected.setBatteryLow(false);
    p.reset();
    got = decodeAll(p, tx141Packets(w1, 65, 4, 736, 728, 244, 488, 732, 530));
    check(!got.empty() && sameContent(got[0], w1Expected), "tx141w capture", "6.7 C, 81 %");

    const uint8_t w2[] = {0x09, 0x56, 0x41, 0x02, 0x02, 0x90, 0x00, 0xD2, 0x00};
    p.reset();
    got = decodeAll(p, tx141Packets(w2, 65, 4, 736, 728, 244, 488, 732, 530));
    check(!got.empty() && got[0].has(field::kWind) && got[0].windSpeed > 1.13f && got[0].windSpeed < 1.15f &&
              got[0].windDirection == 0,
          "tx141w wind capture", "4.1 km/h");
}

// --- Ambient Weather F007TH ---

// Three repeats as measured on the rtl_433_tests captures: high halves 450 us, low halves 520 us
std::vector<Pulse> f007thBurst(const uint8_t *bytes) {
    std::vector<bool> halves;
    auto bit = [&halves](bool one) {
        halves.push_back(one);
        halves.push_back(!one);
    };
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 11; ++i) {
            bit(true);
        }
        bit(false);
        bit(true);
        for (int i = 0; i < 48; ++i) {
            bit((bytes[i / 8] >> (7 - i % 8)) & 1u);
        }
        for (int i = 0; i < 4; ++i) {
            bit(false);
        }
    }
    std::vector<Pulse> v;
    push(v, false, 20000);
    for (size_t i = 0; i < halves.size();) {
        size_t n = 1;
        while (i + n < halves.size() && halves[i + n] == halves[i]) {
            ++n;
        }
        push(v, halves[i], static_cast<uint32_t>(n * (halves[i] ? 450 : 520)));
        i += n;
    }
    push(v, false, 20000);
    return v;
}

Message f007th(uint8_t id, uint8_t channel, float temperature, float humidity, bool batteryLow) {
    Message m = sensor(ProtocolId::AmbientF007th, id, channel);
    m.setTemperature(temperature);
    m.setHumidity(humidity);
    m.setBatteryLow(batteryLow);
    return m;
}

void testAmbientF007th() {
    protocols::AmbientF007th p;
    loopback(p, {"f007th 21.5", f007th(0x25, 5, 21.5f, 35, true), f007th(0x25, 5, 21.5f, 35, true)});
    loopback(p, {"f007th -20.3", f007th(0xA9, 1, -20.3f, 19, false), f007th(0xA9, 1, -20.3f, 19, false)});

    const uint8_t a[] = {0x45, 0x25, 0xC4, 0x36, 0x23, 0xC4};  // 67.8 F
    std::vector<Message> got = decodeAll(p, f007thBurst(a));
    check(!got.empty() && sameContent(got[0], f007th(37, 5, 19.9f, 35, true)), "f007th capture", "67.8 F");
    const uint8_t b[] = {0x45, 0xA9, 0x01, 0x62, 0x13, 0x7A};  // -4.6 F
    p.reset();
    got = decodeAll(p, f007thBurst(b));
    check(!got.empty() && sameContent(got[0], f007th(169, 1, -20.3f, 19, false)), "f007th capture", "-4.6 F");
    uint8_t bad[6];
    memcpy(bad, b, sizeof(bad));
    bad[4] ^= 0x01;
    p.reset();
    check(decodeAll(p, f007thBurst(bad)).empty(), "f007th digest", "bad digest rejected");
}

// --- Livolo, SelectPlus ---

void testLivolo() {
    using protocols::Livolo;
    Livolo p;
    loopback(p, {"livolo button 1", Livolo::message(6400, 1), Livolo::message(6400, 1)}, 40);
    loopback(p, {"livolo button 10", Livolo::message(19303, 10), Livolo::message(19303, 10)}, 40);
    Message off = Livolo::message(6400, 1);
    off.command = Command::Off;
    off.unit = 0;
    off.rawCommand = Livolo::kAllOff;
    loopback(p, {"livolo all off", off, off}, 40);
    Message mini = Livolo::message(15417, 0);
    mini.command = Command::Raw;
    mini.rawCommand = 8;
    loopback(p, {"livolo mini A", mini, mini}, 40);
    Message even = Livolo::message(15417, 1);  // Even number of 1 bits: the frame ends high
    loopback(p, {"livolo even parity", even, even}, 40);

    Message once = Livolo::message(6400, 2);
    once.repeat = 1;
    p.reset();
    check(decodeAll(p, withNoise(encode(p, once))).empty(), "livolo single frame", "not reported");
    check(p.validate(Livolo::message(6400, 11)) == kInvalidParameters, "livolo validate", "button 11");
}

void testSelectPlus() {
    using protocols::SelectPlus;
    SelectPlus p;
    loopback(p, {"selectplus 0x1C33", SelectPlus::message(0x1C33), SelectPlus::message(0x1C33)});
    loopback(p, {"selectplus 0x0001", SelectPlus::message(0x0001), SelectPlus::message(0x0001)});

    // RFLink Plugin_070 capture "B" (black button): sync, then 17 gap / pulse pairs -> 1C33
    const uint32_t capture[] = {1000, 1000, 225, 1000, 225, 1000, 225, 300, 900, 300, 900, 300, 900, 300, 900, 1000,
                                225,  1000, 225, 300,  925, 300,  900, 1000, 225, 1000, 225, 275, 900, 300, 900, 300,
                                900,  300,  900};
    std::vector<Pulse> v;
    for (int frame = 0; frame < 3; ++frame) {
        push(v, false, 5824);
        for (size_t i = 0; i < sizeof(capture) / sizeof(capture[0]); ++i) {
            push(v, i % 2 == 0, capture[i]);
        }
    }
    push(v, false, 5824);
    const std::vector<Message> got = decodeAll(p, v);
    check(!got.empty() && sameContent(got[0], SelectPlus::message(0x1C33)), "selectplus capture", "1C33");
    check(p.validate(SelectPlus::message(0x2000)) == kInvalidParameters, "selectplus validate", "14-bit address");
}

// --- WT450 ---

Message wt450(uint8_t house, uint8_t channel, float temperature, float humidity, bool batteryLow) {
    Message m = sensor(ProtocolId::Wt450, house, channel);
    m.setTemperature(temperature);
    m.setHumidity(humidity);
    m.setBatteryLow(batteryLow);
    return m;
}

// Differential Manchester transmission of 36-bit frames given as bit strings, first bit first.
std::vector<Pulse> wt450Bits(const std::vector<std::string> &frames) {
    std::vector<Pulse> v;
    push(v, false, 20000);
    for (const std::string &frame : frames) {
        bool level = true;
        for (char bit : frame) {
            if (bit == '1') {
                push(v, level, 976);
                push(v, !level, 976);
            } else {
                push(v, level, 1952);
                level = !level;
            }
        }
        push(v, false, 20000);
    }
    return v;
}

void testWt450() {
    protocols::Wt450 p;
    // Values of the rtl_433 test captures
    loopback(p, {"wt450 13 ch1 25.5 14", wt450(13, 1, 25.5f, 14, false), wt450(13, 1, 25.5f, 14, false)});
    loopback(p, {"wt450 2 ch3 25.875 14", wt450(2, 3, 25.875f, 14, false), wt450(2, 3, 25.875f, 14, false)});
    loopback(p, {"wt450 1 ch2 21.125 0", wt450(1, 2, 21.125f, 0, false), wt450(1, 2, 21.125f, 0, false)});
    loopback(p, {"wt450 1 ch3 20.938 57 battery low", wt450(1, 3, 20.9375f, 57, true),
                 wt450(1, 3, 20.9375f, 57, true)});
    loopback(p, {"wt450 15 ch4 -12.25 100", wt450(15, 4, -12.25f, 100, false), wt450(15, 4, -12.25f, 100, false)});

    // Example frame of the protocol description: house 1, channel 1, 59 %, 23.5625 C (twice: the
    // sequence differs, the reading is the same)
    const std::vector<Pulse> doc =
        wt450Bits({"110000010011001110110100100110011000", "110000010011001110110100100110011000"});
    p.reset();
    std::vector<Message> got = decodeAll(p, doc);
    check(got.size() == 1 && sameContent(got[0], wt450(1, 1, 23.5625f, 59, false)), "wt450 document example",
          "house 1, 59 %, 23.5625 C");
    // The header of rtl_433's description, sequence 0 then 1 (parity bits follow)
    got = decodeAll(p, wt450Bits({"110000010011001110000011101100110001", "110000010011001110000011101100110100"}));
    check(got.size() == 1 && sameContent(got[0], wt450(1, 1, 9.1875f, 56, false)), "wt450 header example",
          "two copies, sequence ignored");
    // A single copy, a bad parity, a bad preamble: nothing
    p.reset();
    check(decodeAll(p, wt450Bits({"110000010011001110110100100110011000"})).empty(), "wt450", "one copy not reported");
    check(decodeAll(p, wt450Bits({"110000010011001110110100100110011001", "110000010011001110110100100110011001"}))
              .empty(),
          "wt450", "bad parity");
    check(decodeAll(p, wt450Bits({"100000010011001110110100100110010100", "100000010011001110110100100110010100"}))
              .empty(),
          "wt450", "bad preamble");
    check(p.validate(wt450(16, 1, 20, 50, false)) == kInvalidParameters &&
              p.validate(wt450(1, 5, 20, 50, false)) == kInvalidParameters &&
              p.validate(wt450(1, 1, 80, 50, false)) == kInvalidParameters,
          "wt450 validate", "house, channel, temperature range");
}

// --- Maverick ET-73x ---

Message maverick(uint16_t session, float probe1, float probe2) {
    Message m = sensor(ProtocolId::MaverickEt73x, 0, 0);
    m.address = session;
    m.rawCommand = 2;
    m.setTemperature(probe1);
    m.setTemperature2(probe2);
    return m;
}

void testMaverick() {
    protocols::MaverickEt73x p;
    loopback(p, {"maverick 21 / 22", maverick(0x1234, 21, 22), maverick(0x1234, 21, 22)}, 90);
    loopback(p, {"maverick 75 / 230", maverick(0xBEEF, 75, 230), maverick(0xBEEF, 75, 230)}, 90);
    loopback(p, {"maverick cold", maverick(0x0001, -5, 0), maverick(0x0001, -5, 0)}, 90);

    // The raw preamble of rtl_433 (0x55 0x66 0x6A) on air: halves of 250 us, a 1 high then low
    RecordingSink sink;
    p.encode(maverick(0x1234, 21, 22), sink);
    std::vector<bool> halves;
    size_t i = 16;  // After the carrier pulses
    for (; halves.size() < 49; ++i) {
        for (uint32_t t = 0; t < sink.pulses[i].durationUs && halves.size() < 49; t += 250) {
            halves.push_back(sink.pulses[i].level);
        }
    }
    // 24 raw bits: the first half of each. The sink merges the low first half into the carrier gap:
    // halves[] starts at the second half of bit 0.
    uint32_t raw = 0;
    for (int b = 0; b < 24; ++b) {
        raw = raw << 1 | (b == 0 ? 0u : (halves[2 * b - 1] ? 1u : 0u));
    }
    check(raw == 0x55666A, "maverick", "raw preamble 0x55666A");

    // Session id: the same whatever the probes, two messages needed, bad preamble ignored
    p.reset();
    std::vector<Message> got = decodeAll(p, encode(p, maverick(0x4321, 180, 95)));
    check(got.size() == 2 && got[0].address == 0x4321 && got[1].address == 0x4321, "maverick", "session id kept");
    Message once = maverick(0x4321, 180, 95);
    once.repeat = 1;
    p.reset();
    check(decodeAll(p, encode(p, once)).empty(), "maverick", "one message not reported");
    check(p.validate(maverick(0x4321, 600, 20)) == kInvalidParameters, "maverick validate", "probe range");
}

// --- LightwaveRF ---

void testLightwaveRf() {
    using protocols::LightwaveRf;
    LightwaveRf p;
    loopback(p, {"lightwave on", LightwaveRf::message(0x6F4A21, 1, true), LightwaveRf::message(0x6F4A21, 1, true)});
    loopback(p, {"lightwave off", LightwaveRf::message(0x6F4A21, 16, false), LightwaveRf::message(0x6F4A21, 16, false)});
    Message all = LightwaveRf::message(0x123456, 0, false);
    all.setGroup(true);
    loopback(p, {"lightwave all off", all, all});
    loopback(p, {"lightwave level 17", LightwaveRf::level(0x123456, 3, 17), LightwaveRf::level(0x123456, 3, 17)});
    Message dim = LightwaveRf::message(0x123456, 3, true);
    dim.command = Command::Raw;
    dim.rawCommand = LightwaveRf::kDimDown;
    loopback(p, {"lightwave dim down", dim, dim});
    Message mood = LightwaveRf::message(0x123456, 16, true);
    mood.command = Command::Raw;
    mood.rawCommand = LightwaveRf::kMood + 2;
    loopback(p, {"lightwave mood 2", mood, mood});

    // On air: 72 pulses per message (every 1), message 61 ms long as in the protocol notes
    const std::vector<Pulse> v = encode(p, LightwaveRf::message(0x6F4A21, 1, true));
    size_t highs = 0;
    uint32_t firstUs = 0;
    for (size_t i = 1; i < v.size() && v[i].durationUs < 5000; ++i) {
        highs += v[i].level ? 1 : 0;
        firstUs += v[i].durationUs;
    }
    check(highs == 72 && within(firstUs + 280, 59000, 62000), "lightwave", "72 pulses, about 61 ms");

    // Parameters sent by other controllers: on with level 32..127, off 0..127, set all levels ignored
    // (built here from the nibbles: parameter, device, command, id)
    const auto frame = [](uint8_t parameter, uint8_t device, uint8_t command) {
        static const uint8_t table[16] = {0xF6, 0xEE, 0xED, 0xEB, 0xDE, 0xDD, 0xDB, 0xBE,
                                          0xBD, 0xBB, 0xB7, 0x7E, 0x7D, 0x7B, 0x77, 0x6F};
        const uint8_t nibbles[10] = {static_cast<uint8_t>(parameter >> 4), static_cast<uint8_t>(parameter & 15), device,
                                     command, 1, 2, 3, 4, 5, 6};
        std::vector<bool> bits = {true};
        for (uint8_t n : nibbles) {
            bits.push_back(true);
            for (int i = 7; i >= 0; --i) {
                bits.push_back((table[n] >> i) & 1);
            }
        }
        bits.push_back(true);
        std::vector<Pulse> out;
        push(out, false, 10000);
        for (int copy = 0; copy < 2; ++copy) {
            for (size_t i = 0; i < bits.size(); ++i) {
                if (!bits[i]) {
                    continue;
                }
                push(out, true, 280);
                push(out, false, i + 1 == bits.size() ? 10000 : (bits[i + 1] ? 280 : 1270));
            }
        }
        return out;
    };
    p.reset();
    std::vector<Message> got = decodeAll(p, frame(64 + 9, 4, 1));
    check(got.size() == 1 && sameContent(got[0], LightwaveRf::level(0x123456, 5, 9)), "lightwave", "on, parameter 73 = level 9");
    got = decodeAll(p, frame(100, 4, 0));
    check(got.size() == 1 && sameContent(got[0], LightwaveRf::message(0x123456, 5, false)), "lightwave", "off, parameter 100");
    check(decodeAll(p, frame(200, 4, 1)).empty(), "lightwave", "set all levels not reported");
    check(decodeAll(p, frame(3, 15, 2)).empty(), "lightwave", "mood definition not reported");
    Message once = LightwaveRf::message(0x6F4A21, 1, true);
    once.repeat = 1;
    p.reset();
    check(decodeAll(p, encode(p, once)).empty(), "lightwave", "one copy not reported");
    check(p.validate(LightwaveRf::message(0x1000000, 1, true)) == kInvalidParameters &&
              p.validate(LightwaveRf::message(1, 17, true)) == kInvalidParameters &&
              p.validate(LightwaveRf::level(1, 0, 3)) == kInvalidParameters,
          "lightwave validate", "address, unit");
}

// --- Kambrook ---

// 48 bits sent twice with the timings of the raw RFLink32 capture: ~210 us / 600 us pulses,
// ~180 us gaps, ~7 ms between copies.
std::vector<Pulse> kambrookFrames(uint64_t bits) {
    std::vector<Pulse> v;
    push(v, false, 9000);
    for (int copy = 0; copy < 2; ++copy) {
        for (int i = 47; i >= 0; --i) {
            push(v, true, (bits >> i) & 1u ? 600 : 210);
            push(v, false, i == 0 ? 6990 : 180);
        }
    }
    return v;
}

void testKambrook() {
    using protocols::Kambrook;
    Kambrook p;
    loopback(p, {"kambrook A1 on", Kambrook::message(0x0050325, 1, true), Kambrook::message(0x0050325, 1, true)});
    loopback(p, {"kambrook D5 off", Kambrook::message(0x3FFFFFF, 5, false), Kambrook::message(0x3FFFFFF, 5, false)});
    // The raw capture of RFLink32: 55 000001 01 FF = address 000001, A1 on
    std::vector<Message> got = decodeAll(p, kambrookFrames(0x55000001'01FFull));
    check(got.size() == 1 && sameContent(got[0], Kambrook::message(0x000001, 1, true)), "kambrook capture",
          "RFLink32 raw pulses: A1 on");
    // Command byte table of the BeyondLogic write-up: A5 off = 10, B1 on = 17, D1 on = 49
    p.reset();
    got = decodeAll(p, kambrookFrames(0x55ABCDEF'0AFFull));
    check(got.size() == 1 && sameContent(got[0], Kambrook::message(0xABCDEF, 5, false)), "kambrook", "A5 off");
    p.reset();
    got = decodeAll(p, kambrookFrames(0x55ABCDEF'11FFull));
    check(got.size() == 1 && sameContent(got[0], Kambrook::message(0x1ABCDEF, 1, true)), "kambrook", "B1 on");
    p.reset();
    got = decodeAll(p, kambrookFrames(0x55ABCDEF'31FFull));
    check(got.size() == 1 && sameContent(got[0], Kambrook::message(0x3ABCDEF, 1, true)), "kambrook", "D1 on");
    p.reset();
    check(decodeAll(p, kambrookFrames(0x54000001'01FFull)).empty() &&
              decodeAll(p, kambrookFrames(0x55000001'01FEull)).empty() &&
              decodeAll(p, kambrookFrames(0x55000001'0BFFull)).empty() &&
              decodeAll(p, kambrookFrames(0x55000001'41FFull)).empty(),
          "kambrook", "bad preamble, trailer, button, house rejected");
    Message group = Kambrook::message(1, 1, true);
    group.setGroup(true);
    check(p.validate(Kambrook::message(0x4000000, 1, true)) == kInvalidParameters &&
              p.validate(Kambrook::message(1, 6, true)) == kInvalidParameters &&
              p.validate(group) == kInvalidParameters,
          "kambrook validate", "address, unit, group");
}

// --- Dooya ---

// Copies of 40-bit frames with the timings measured on a DC1602 (rtl_433 issue 1545): sync
// 4920 / 1586 us, pulses 350 / 722 us, gaps 410 / 778 us, 8900 us between copies.
std::vector<Pulse> dooyaFrames(std::initializer_list<uint64_t> frames) {
    std::vector<Pulse> v;
    push(v, false, 9000);
    for (uint64_t bits : frames) {
        push(v, true, 4920);
        push(v, false, 1586);
        for (int i = 39; i >= 0; --i) {
            const bool one = (bits >> i) & 1u;
            push(v, true, one ? 722 : 350);
            push(v, false, i == 0 ? 8900 : (one ? 410 : 778));
        }
    }
    return v;
}

void testDooya() {
    using protocols::Dooya;
    Dooya p;
    loopback(p, {"dooya up", Dooya::message(0x5638010, 1, Command::Up), Dooya::message(0x5638010, 1, Command::Up)});
    loopback(p, {"dooya all down", Dooya::message(0xFFFFFFF, 0, Command::Down), Dooya::message(0xFFFFFFF, 0, Command::Down)});
    loopback(p, {"dooya prog", Dooya::message(0x1234567, 15, Command::Prog), Dooya::message(0x1234567, 15, Command::Prog)});
    Message light = Dooya::message(0x1234567, 3, Command::Raw);
    light.rawCommand = Dooya::kLight;
    loopback(p, {"dooya light", light, light});

    // DC1602 open on channel 1, as captured: 3 x 0x11 then 6 x 0x1E (id 563801, channel byte 01)
    p.reset();
    std::vector<Message> got = decodeAll(p, dooyaFrames({0x5638010111ull, 0x5638010111ull, 0x5638010111ull,
                                                         0x563801011Eull, 0x563801011Eull, 0x563801011Eull,
                                                         0x563801011Eull, 0x563801011Eull, 0x563801011Eull}));
    bool allUp = !got.empty();
    for (const Message &m : got) {
        allUp = allUp && sameContent(m, Dooya::message(0x5638010, 1, Command::Up));
    }
    check(allUp, "dooya capture", "DC1602 channel 1 open burst");
    p.reset();
    got = decodeAll(p, dooyaFrames({0x563801093Cull, 0x563801093Cull}));
    check(got.size() == 1 && sameContent(got[0], Dooya::message(0x5638010, 9, Command::Down)), "dooya capture",
          "DC1602 channel 9 close (release code)");
    p.reset();
    got = decodeAll(p, dooyaFrames({0x5638010055ull, 0x5638010055ull}));
    check(got.size() == 1 && sameContent(got[0], Dooya::message(0x5638010, 0, Command::Stop)), "dooya capture",
          "DC1602 all channels stop");
    // ESPHome issue: id 0x45061A, channel byte 0x51, button 5, check 5
    p.reset();
    got = decodeAll(p, dooyaFrames({0x45061A5155ull, 0x45061A5155ull}));
    check(got.size() == 1 && sameContent(got[0], Dooya::message(0x45061A5, 1, Command::Stop)), "dooya capture",
          "ESPHome example: channel byte 0x51 stop");
    p.reset();
    check(decodeAll(p, dooyaFrames({0x5638010112ull, 0x5638010112ull})).empty(), "dooya", "bad check rejected");
    p.reset();
    check(decodeAll(p, dooyaFrames({0x5638010111ull})).empty(), "dooya", "single copy not reported");
    Message badRaw = Dooya::message(1, 1, Command::Raw);
    badRaw.rawCommand = 0x12;
    check(p.validate(Dooya::message(0x10000000, 1, Command::Up)) == kInvalidParameters &&
              p.validate(Dooya::message(1, 16, Command::Up)) == kInvalidParameters &&
              p.validate(Dooya::message(1, 1, Command::On)) == kInvalidParameters &&
              p.validate(badRaw) == kInvalidParameters,
          "dooya validate", "address, unit, command, check");
}

// --- Blyss ---

Message blyss(uint32_t address, uint8_t unit, bool on, uint16_t rollingCode) {
    Message m = protocols::Blyss::message(address, unit, on);
    m.setRollingCode(rollingCode);
    return m;
}

// Frames given as 13 hex digits (52 bits), sent twice: header, then a gap and a pulse per bit.
std::vector<Pulse> blyssFrames(const char *hex) {
    std::vector<Pulse> v;
    push(v, false, 24000);
    for (int copy = 0; copy < 2; ++copy) {
        push(v, true, 2400);
        for (int i = 0; i < 52; ++i) {
            const char digit[2] = {hex[i / 4], 0};
            const bool one = (strtoul(digit, nullptr, 16) >> (3 - i % 4)) & 1u;
            push(v, false, one ? 400 : 800);
            push(v, true, one ? 800 : 400);
        }
        push(v, false, 24000);
    }
    return v;
}

void testBlyss() {
    using protocols::Blyss;
    Blyss p;
    loopback(p, {"blyss 1 on", blyss(0x795F7, 1, true, 0x987D), blyss(0x795F7, 1, true, 0x987D)});
    loopback(p, {"blyss 5 off", blyss(0x0FF98, 5, false, 0x67C1), blyss(0x0FF98, 5, false, 0x67C1)});
    loopback(p, {"blyss all on", blyss(0xF1234, 0, true, 0x1E05), blyss(0xF1234, 0, true, 0x1E05)});

    // Presses of a real remote captured by SkyWodd (arduino_blyss_hack), the sniffer example of his
    // blog, and the RFLink Plugin_006 example
    const struct {
        const char *hex;
        Message expected;
    } frames[] = {
        {"FE795F781987D", blyss(0x795F7, 1, false, 0x987D)},
        {"FE795F780DA2F", blyss(0x795F7, 1, true, 0xDA2F)},
        {"FE795F7811E99", blyss(0x795F7, 1, false, 0x1E99)},
        {"FE795F780E663", blyss(0x795F7, 1, true, 0xE663)},
        {"FE7909E811EC1", blyss(0x7909E, 1, false, 0x1EC1)},
        {"FE0FF98819805", blyss(0x0FF98, 1, false, 0x9805)},
    };
    for (const auto &f : frames) {
        p.reset();
        const std::vector<Message> got = decodeAll(p, withNoise(blyssFrames(f.hex)));
        check(got.size() == 1 && sameContent(got[0], f.expected), "blyss capture", f.hex);
    }
    // The RFLink raw capture: pulses distorted by the receiver, decoded from the gaps
    const uint16_t raw[] = {2160, 450, 570, 420, 600, 420, 600, 450, 570, 420, 600, 420, 600, 450, 570, 810, 210, 870,
                            150,  840, 180, 840, 180, 840, 180, 420, 600, 420, 600, 420, 600, 450, 570, 420, 600, 420,
                            600,  420, 600, 420, 600, 420, 600, 840, 180, 840, 210, 450, 570, 450, 600, 810, 180, 840,
                            180,  840, 180, 420, 600, 810, 210, 840, 180, 810, 210, 810, 210, 870, 180, 810, 210, 450,
                            570,  450, 570, 840, 180, 840, 210, 450, 570, 420, 600, 840, 180, 810, 210, 840, 180, 840,
                            210,  840, 180, 840, 180, 810, 210, 840, 210, 420, 600, 810, 210, 420, 600, 6990};
    std::vector<Pulse> v;
    push(v, false, 24000);
    for (int copy = 0; copy < 2; ++copy) {
        for (size_t i = 0; i < sizeof(raw) / sizeof(raw[0]); ++i) {
            push(v, i % 2 == 0, raw[i]);
        }
    }
    p.reset();
    std::vector<Message> got = decodeAll(p, v);
    check(got.size() == 1 && sameContent(got[0], blyss(0x0FF98, 1, false, 0x9805)), "blyss capture", "RFLink raw pulses");

    // Rejected: other footprint, unknown rolling code, unknown channel; a single copy
    for (const char *hex : {"FD795F781987D", "FE795F781997D", "FE795F751987D", "FE795F784987D"}) {
        p.reset();
        check(decodeAll(p, blyssFrames(hex)).empty(), "blyss bad frame", hex);
    }
    // Sending: the rolling code list in turn, the token 10 higher each press
    Message press = Blyss::message(0x795F7, 2, true);
    uint16_t codes[6];
    for (uint16_t &code : codes) {
        Message m = press;
        p.prepare(m);
        code = m.rollingCode;
    }
    check(codes[0] == 0x987D && codes[1] == 0xDA87 && codes[2] == 0x1E91 && codes[3] == 0xE69B && codes[4] == 0x67A5 &&
              codes[5] == 0x98AF,
          "blyss prepare", "98 DA 1E E6 67, token + 10");
    check(p.validate(Blyss::message(0x100000, 1, true)) == kInvalidParameters &&
              p.validate(Blyss::message(1, 6, true)) == kInvalidParameters &&
              p.validate(blyss(1, 1, true, 0x1234)) == kInvalidParameters,
          "blyss validate", "address, channel, rolling code");
}

void testCrossTalk() {
    protocols::ChaconDio dioP;
    protocols::SomfyRts somfyP;
    protocols::Seamaid seamaidP;
    protocols::Nexus nexusP;
    protocols::Rs8706w rsP;
    protocols::Pt2262 pt2262P;
    protocols::Oregon oregonP;
    protocols::LaCrosseTx lacrosseP;
    protocols::FineOffsetWh2 fineOffsetP;
    protocols::HomeEasyEu homeEasyP;
    protocols::X10 x10P;
    protocols::ByronSx byronP;
    protocols::Hideki hidekiP;
    protocols::LaCrosseTx141 tx141P;
    protocols::AmbientF007th f007thP;
    protocols::Livolo livoloP;
    protocols::SelectPlus selectPlusP;
    protocols::Wt450 wt450P;
    protocols::MaverickEt73x maverickP;
    protocols::LightwaveRf lightwaveP;
    protocols::Blyss blyssP;
    protocols::OregonV1 oregonV1P;
    protocols::Kambrook kambrookP;
    protocols::Dooya dooyaP;
    PulseProtocol *all[] = {&dioP,      &somfyP,      &seamaidP,    &nexusP,    &rsP,    &pt2262P,
                            &oregonP,   &lacrosseP,   &fineOffsetP, &homeEasyP, &x10P,   &byronP,
                            &hidekiP,   &tx141P,      &f007thP,     &livoloP,   &selectPlusP, &wt450P, &maverickP, &lightwaveP, &blyssP, &oregonV1P, &kambrookP, &dooyaP};
    constexpr size_t kCount = sizeof(all) / sizeof(all[0]);
    const std::vector<Pulse> frames[kCount] = {
        encode(dioP, dio(0xC33C12, 2, true, false)),
        encode(somfyP, somfy(0x1A2B3C, Command::Up, 0, 42)),
        encode(seamaidP, seamaid(0x800E, Command::On, 0)),
        encode(nexusP, nexus(0x5A, 1, 21.5f, 48, false)),
        encode(rsP, rs(0x42, 12.3f, 7)),
        encode(pt2262P, protocols::Pt2262::message(0xABCDE2)),
        oregon(2, "1D20485C480882835"),
        encode(lacrosseP, lacrosseTemperature(0x5A, 21.5f)),
        encode(fineOffsetP, fineOffset(0xA7, 21.5f, 48)),
        encode(homeEasyP, protocols::HomeEasyEu::message(0x79B2A5C3, 11, true)),
        encode(x10P, protocols::X10::message('C', 3, true)),
        encode(byronP, protocols::ByronSx::message(0x5A, 13)),
        encode(hidekiP, [] {
            Message m = hideki(0x14, 1, 22.3f, false);
            m.setHumidity(73);
            return m;
        }()),
        encode(tx141P, [] {
            Message m = sensor(ProtocolId::LaCrosseTx141, 67, 0);
            m.setTemperature(9.3f);
            m.setHumidity(73);
            return m;
        }()),
        encode(f007thP, f007th(0x25, 5, 21.5f, 35, true)),
        encode(livoloP, protocols::Livolo::message(6400, 1)),
        encode(selectPlusP, protocols::SelectPlus::message(0x1C33)),
        encode(wt450P, wt450(13, 1, 25.5f, 14, false)),
        encode(maverickP, maverick(0x1234, 21, 22)),
        encode(lightwaveP, protocols::LightwaveRf::message(0x6F4A21, 1, true)),
        encode(blyssP, blyss(0x795F7, 1, true, 0x987D)),
        encode(oregonV1P, [] {
            Message m = sensor(ProtocolId::OregonV1, 0x0A, 2);
            m.setTemperature(21.7f);
            return m;
        }()),
        encode(kambrookP, protocols::Kambrook::message(0x0050325, 1, true)),
        encode(dooyaP, protocols::Dooya::message(0x5638010, 1, Command::Up)),
    };
    for (size_t i = 0; i < kCount; ++i) {
        const std::vector<Pulse> pulses = withNoise(frames[i]);
        for (size_t j = 0; j < kCount; ++j) {
            all[j]->reset();
            const size_t count = decodeAll(*all[j], pulses).size();
            if (i == j) {
                check(count > 0, all[j]->name(), "own frame decoded");
            } else {
                char label[64];
                snprintf(label, sizeof(label), "%s vs %s", all[j]->name(), all[i]->name());
                check(count == 0, label, "no cross-talk");
            }
        }
    }
}

}  // namespace

void runProtocolTests() {
    testChaconDio();
    testSomfy();
    testSeamaid();
    testNexus();
    testRs8706w();
    testPt2262();
    testArc();
    testOregon();
    testOregonV1();
    testLaCrosse();
    testFineOffset();
    testHomeEasyEu();
    testX10();
    testX10Security();
    testByronSx();
    testLighting1Family();
    testHideki();
    testLaCrosseTx141();
    testAmbientF007th();
    testWt450();
    testMaverick();
    testLightwaveRf();
    testBlyss();
    testKambrook();
    testDooya();
    testLivolo();
    testSelectPlus();
    testCrossTalk();

    char json[256];
    const size_t n = toJson(somfy(0x1A2B3C, Command::Up, 2, 42), json, sizeof(json));
    check(n > 0 && strcmp(json, "{\"protocol\":\"somfy_rts\",\"address\":\"0x1A2B3C\",\"unit\":0,\"command\":\"up\","
                                "\"raw\":2,\"rolling_code\":42}") == 0,
          "json", json);
    Message sensor;
    sensor.protocol = ProtocolId::Nexus;
    sensor.address = 0x5A;
    sensor.unit = 1;
    sensor.setTemperature(-0.4f);
    sensor.setHumidity(55.4f);
    sensor.setRain(12.35f);
    toJson(sensor, json, sizeof(json));
    check(strcmp(json, "{\"protocol\":\"nexus\",\"address\":\"0x5A\",\"unit\":1,\"temperature\":-0.4,"
                       "\"humidity\":55,\"rain_mm\":12.4}") == 0,
          "json numbers", json);
    sensor.setTemperature(-12.0f);
    toJson(sensor, json, sizeof(json));
    check(strstr(json, "\"temperature\":-12.0,") != nullptr, "json numbers", json);

    Message wind;
    wind.protocol = ProtocolId::Oregon;
    wind.address = 0x198442;
    wind.setWind(4.5f, 12.3f, 270);
    toJson(wind, json, sizeof(json));
    check(strcmp(json, "{\"protocol\":\"oregon\",\"address\":\"0x198442\",\"unit\":0,\"wind_speed\":4.5,"
                       "\"wind_gust\":12.3,\"wind_direction\":270}") == 0,
          "json wind", json);

    char tiny[8];
    check(toJson(somfy(1, Command::Up, 2, 1), tiny, sizeof(tiny)) == 7 && tiny[7] == '\0', "json truncated",
          "terminated");
}

}  // namespace test
