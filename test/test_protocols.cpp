// Pulse protocols: encode -> pulses -> decode loopback, with receiver distortion and noise,
// plus decoding with the receive timings of the original ozHardware drivers.

#include <string.h>

#include <string>

#include "rf32/protocols/arc.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/digoo_r8h.h"
#include "rf32/protocols/oregon.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/somfy_rts.h"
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

void loopback(PulseProtocol &protocol, const Case &c) {
    check(protocol.validate(c.sent) == kSuccess, c.label, "validate");
    const std::vector<Pulse> clean = encode(protocol, c.sent);
    check(!clean.empty(), c.label, "encode produced pulses");

    const int skews[] = {0, 110, -110};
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

Message digoo(uint8_t id, uint8_t channel, float temperature, float humidity, bool batteryLow) {
    Message m;
    m.protocol = ProtocolId::DigooR8h;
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

void testDigoo() {
    protocols::DigooR8h p;
    loopback(p, {"digoo 21.5", digoo(0x5A, 1, 21.5f, 48, false), digoo(0x5A, 1, 21.5f, 48, false)});
    loopback(p, {"digoo negative", digoo(0xC3, 3, -7.3f, 91, true), digoo(0xC3, 3, -7.3f, 91, true)});

    // Old driver timings: 550 / 890 / 1880, a single row is not enough (no checksum)
    protocols::DigooR8h single;
    std::vector<Pulse> v;
    push(v, false, 3900);
    for (int i = 0; i < 36; ++i) {
        push(v, true, 550);
        push(v, false, (i % 3) ? 890 : 1880);
    }
    push(v, true, 550);
    push(v, false, 3900);
    check(decodeAll(single, v).empty(), "digoo single row", "not reported");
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
std::vector<Pulse> oregon(int version, const std::string &message) {
    const bool v2 = version == 2;
    std::vector<bool> bits(v2 ? 16 : 24, true);
    for (char c : "A" + message + "00") {  // Sync, message, two unknown nibbles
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

std::string withChecksum(const std::string &message) {
    int sum = 0;
    for (char c : message) {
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
    const auto expect = [&p](const char *label, int version, const std::string &message, const Message &expected) {
        for (int skew : {0, 110, -110}) {
            p.reset();
            const std::vector<Message> got = decodeAll(p, withNoise(distort(oregon(version, message), skew)));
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

    // Rejected: wrong checksum, not a BCD digit, unknown sensor
    for (const std::string &message :
         {std::string("1D2016B1091073A24"), withChecksum("1D2016B1A91073A"), withChecksum("123416B1091073A")}) {
        p.reset();
        check(decodeAll(p, withNoise(oregon(2, message))).empty(), "oregon bad message", message.c_str());
    }
    check(p.validate(m) == kNotSupported, "oregon validate", "receive only");
}

// A frame of one protocol must not decode as another.
void testCrossTalk() {
    protocols::ChaconDio dioP;
    protocols::SomfyRts somfyP;
    protocols::Seamaid seamaidP;
    protocols::DigooR8h digooP;
    protocols::Rs8706w rsP;
    protocols::Pt2262 pt2262P;
    protocols::Oregon oregonP;
    PulseProtocol *all[] = {&dioP, &somfyP, &seamaidP, &digooP, &rsP, &pt2262P, &oregonP};
    constexpr size_t kCount = sizeof(all) / sizeof(all[0]);
    const std::vector<Pulse> frames[kCount] = {
        encode(dioP, dio(0xC33C12, 2, true, false)),
        encode(somfyP, somfy(0x1A2B3C, Command::Up, 0, 42)),
        encode(seamaidP, seamaid(0x800E, Command::On, 0)),
        encode(digooP, digoo(0x5A, 1, 21.5f, 48, false)),
        encode(rsP, rs(0x42, 12.3f, 7)),
        encode(pt2262P, protocols::Pt2262::message(0xABCDE2)),
        oregon(2, "1D20485C480882835"),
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
    testDigoo();
    testRs8706w();
    testPt2262();
    testArc();
    testOregon();
    testCrossTalk();

    char json[256];
    const size_t n = toJson(somfy(0x1A2B3C, Command::Up, 2, 42), json, sizeof(json));
    check(n > 0 && strcmp(json, "{\"protocol\":\"somfy_rts\",\"address\":\"0x1A2B3C\",\"unit\":0,\"command\":\"up\","
                                "\"raw\":2,\"rolling_code\":42}") == 0,
          "json", json);
    Message sensor;
    sensor.protocol = ProtocolId::DigooR8h;
    sensor.address = 0x5A;
    sensor.unit = 1;
    sensor.setTemperature(-0.4f);
    sensor.setHumidity(55.4f);
    sensor.setRain(12.35f);
    toJson(sensor, json, sizeof(json));
    check(strcmp(json, "{\"protocol\":\"digoo_r8h\",\"address\":\"0x5A\",\"unit\":1,\"temperature\":-0.4,"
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
