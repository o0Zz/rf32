// Pulse protocols: encode -> pulses -> decode loopback, with receiver distortion and noise,
// plus decoding with the receive timings of the original ozHardware drivers.

#include <string.h>

#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/seamaid.h"
#include "rf32/protocols/digoo_r8h.h"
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

// A frame of one protocol must not decode as another.
void testCrossTalk() {
    protocols::ChaconDio dioP;
    protocols::SomfyRts somfyP;
    protocols::Seamaid seamaidP;
    protocols::DigooR8h digooP;
    protocols::Rs8706w rsP;
    PulseProtocol *all[] = {&dioP, &somfyP, &seamaidP, &digooP, &rsP};
    const Message messages[] = {
        dio(0xC33C12, 2, true, false),
        somfy(0x1A2B3C, Command::Up, 0, 42),
        seamaid(0x800E, Command::On, 0),
        digoo(0x5A, 1, 21.5f, 48, false),
        rs(0x42, 12.3f, 7),
    };
    for (size_t i = 0; i < 5; ++i) {
        const std::vector<Pulse> pulses = withNoise(encode(*all[i], messages[i]));
        for (size_t j = 0; j < 5; ++j) {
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

    char tiny[8];
    check(toJson(somfy(1, Command::Up, 2, 1), tiny, sizeof(tiny)) == 7 && tiny[7] == '\0', "json truncated",
          "terminated");
}

}  // namespace test
