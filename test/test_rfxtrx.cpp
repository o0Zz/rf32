// RFXtrx bridge: packet codec and a host session (reset, status, start, command, received message).

#include <deque>
#include <vector>

#include "rf32/bridge/rfxtrx.h"
#include "rf32/hub.h"
#include "rf32/protocols/arc.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/somfy_rts.h"
#include "test_common.h"

using namespace rf32;
using bridge::Rfxtrx;
using Bytes = std::vector<uint8_t>;

namespace test {

namespace {

// Pulse radio that hears its own transmissions.
class Loopback : public radio::PulseRadio {
public:
    Result begin() override { return kSuccess; }
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override {
        RecordingSink sink;
        protocol.encode(message, sink);
        queue.insert(queue.end(), sink.pulses.begin(), sink.pulses.end());
        Pulse idle;
        idle.level = false;
        idle.durationUs = 60000;
        queue.push_back(idle);
        ++transmissions;
        return kSuccess;
    }
    bool readPulse(Pulse &pulse) override {
        if (queue.empty()) {
            return false;
        }
        pulse = queue.front();
        queue.pop_front();
        return true;
    }
    std::deque<Pulse> queue;
    int transmissions{0};
};

struct HostSide {
    static void write(const uint8_t *data, size_t size, void *context) {
        static_cast<HostSide *>(context)->packets.push_back(Bytes(data, data + size));
    }
    std::vector<Bytes> packets;
};

Bytes encoded(const Message &message, uint8_t sequence = 0) {
    uint8_t packet[Rfxtrx::kMaxPacket];
    const size_t size = Rfxtrx::encode(message, sequence, packet, sizeof(packet));
    return Bytes(packet, packet + size);
}

Result decoded(const Bytes &packet, Message &message) {
    return Rfxtrx::decode(packet.data(), packet.size(), message);
}

void codecTests() {
    Message message;

    // Lighting1 ARC
    check(encoded(protocols::Arc::message('C', 3, true), 5) == Bytes({0x07, 0x10, 0x01, 0x05, 0x43, 0x03, 0x01, 0x00}),
          "rfxtrx arc encode", "Lighting1 C3 on");
    check(decoded({0x07, 0x10, 0x01, 0x00, 0x50, 0x10, 0x00, 0x00}, message) == kSuccess &&
              message.protocol == ProtocolId::Arc && message.address == 15 && message.unit == 16 &&
              message.command == Command::Off,
          "rfxtrx arc decode", "P16 off");
    check(decoded({0x07, 0x10, 0x00, 0x00, 0x41, 0x01, 0x01, 0x00}, message) == kNotSupported, "rfxtrx x10",
          "X10 is not supported");

    // Lighting2 AC: unit 1..16 = rf32 unit + 1
    check(encoded(protocols::ChaconDio::message(0x3C33C12, 2, true)) ==
              Bytes({0x0B, 0x11, 0x00, 0x00, 0x03, 0xC3, 0x3C, 0x12, 0x03, 0x01, 0x00, 0x00}),
          "rfxtrx ac encode", "id 0x3C33C12 unit 3 on");
    check(decoded({0x0B, 0x11, 0x00, 0x07, 0x00, 0xC3, 0x3C, 0x12, 0x01, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.protocol == ProtocolId::ChaconDio && message.address == 0xC33C12 && message.unit == 0 &&
              message.command == Command::Off && !message.group,
          "rfxtrx ac decode", "unit 1 off");
    check(decoded({0x0B, 0x11, 0x00, 0x07, 0x00, 0xC3, 0x3C, 0x12, 0x01, 0x04, 0x00, 0x00}, message) == kSuccess &&
              message.group && message.command == Command::On,
          "rfxtrx ac group", "group on");
    check(encoded(protocols::ChaconDio::groupMessage(0xC33C12, false))[9] == 0x03, "rfxtrx ac group encode",
          "group off");
    check(decoded({0x0B, 0x11, 0x00, 0x07, 0x00, 0xC3, 0x3C, 0x12, 0x01, 0x02, 0x08, 0x00}, message) == kNotSupported,
          "rfxtrx ac dim", "set level is not supported");

    // Lighting4 PT2262
    check(encoded(protocols::Pt2262::message(0xABCDE2, 350)) ==
              Bytes({0x09, 0x13, 0x00, 0x00, 0xAB, 0xCD, 0xE2, 0x01, 0x5E, 0x00}),
          "rfxtrx lighting4 encode", "code + pulse");
    check(decoded({0x09, 0x13, 0x00, 0x00, 0xAB, 0xCD, 0xE2, 0x01, 0x5E, 0x00}, message) == kSuccess &&
              protocols::Pt2262::codeFor(message) == 0xABCDE2 && message.pulseUs == 350,
          "rfxtrx lighting4 decode", "code + pulse");

    // RFY: id 20 bits + unit 4 bits = Somfy address
    check(decoded({0x0C, 0x1A, 0x00, 0x01, 0x01, 0x23, 0x45, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.protocol == ProtocolId::SomfyRts && message.address == 0x123452 &&
              message.command == Command::Up && message.rollingCode == 0,
          "rfxtrx rfy decode", "id 0x12345 unit 2 up");
    check(decoded({0x0C, 0x1A, 0x00, 0x01, 0x01, 0x23, 0x45, 0x02, 0x07, 0x00, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.command == Command::Prog,
          "rfxtrx rfy program", "program");
    check(decoded({0x0C, 0x1A, 0x00, 0x01, 0x01, 0x23, 0x45, 0x02, 0x13, 0x00, 0x00, 0x00, 0x00}, message) == kNotSupported,
          "rfxtrx rfy sun", "sun automation is not supported");
    check(encoded(protocols::SomfyRts::message(0x123452, protocols::SomfyButton::Down)) ==
              Bytes({0x0C, 0x1A, 0x00, 0x00, 0x01, 0x23, 0x45, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00}),
          "rfxtrx rfy encode", "remote 0x123452 down");

    // Sensors
    Message digoo;
    digoo.protocol = ProtocolId::DigooR8h;
    digoo.address = 0x5A;
    digoo.unit = 2;
    digoo.setTemperature(-3.4f);
    digoo.setHumidity(55.0f);
    digoo.setBatteryLow(false);
    check(encoded(digoo) == Bytes({0x0A, 0x52, 0x07, 0x00, 0x5A, 0x02, 0x80, 0x22, 0x37, 0x01, 0x09}),
          "rfxtrx temp hum", "-3.4 C, 55 %, battery ok");
    digoo.setBatteryLow(true);
    check(encoded(digoo)[10] == 0x00, "rfxtrx battery low", "battery level 0");

    Message rain;
    rain.protocol = ProtocolId::Rs8706w;
    rain.address = 0x31;
    rain.setTemperature(21.5f);
    rain.setRain(12.3f);
    check(encoded(rain) == Bytes({0x0A, 0x4F, 0x01, 0x00, 0x31, 0x00, 0x00, 0xD7, 0x00, 0x7B, 0x09}),
          "rfxtrx temp rain", "21.5 C, 12.3 mm");

    Message wind;
    wind.protocol = ProtocolId::Oregon;
    wind.address = 0x19840A;
    wind.unit = 1;
    wind.setWind(3.2f, 5.0f, 270);
    const Bytes windPacket = encoded(wind);
    check(windPacket.size() == 17 && windPacket[1] == 0x56 && windPacket[4] == 0x0A && windPacket[5] == 0x01 &&
              windPacket[6] == 0x01 && windPacket[7] == 0x0E && windPacket[9] == 32 && windPacket[11] == 50,
          "rfxtrx wind", "270 deg, 3.2 m/s, gust 5.0");

    Message temperature;
    temperature.protocol = ProtocolId::Oregon;
    temperature.address = 0xEC4012;
    temperature.unit = 4;
    temperature.setTemperature(18.0f);
    check(encoded(temperature) == Bytes({0x08, 0x50, 0x02, 0x00, 0x12, 0x04, 0x00, 0xB4, 0x09}), "rfxtrx temp",
          "18.0 C");

    Message heater;
    heater.protocol = ProtocolId::Sauter;
    heater.command = Command::SetHeater;
    check(encoded(heater).empty(), "rfxtrx no equivalent", "Sauter is not reported");

    check(decoded({0x07, 0x10, 0x01}, message) == kInvalidData, "rfxtrx short", "truncated packet");
}

void sessionTests() {
    Loopback radio;
    Hub hub;
    protocols::ChaconDio dio;
    protocols::Arc arc;
    protocols::Pt2262 pt2262;
    hub.add(dio, radio);
    hub.add(arc, radio);
    hub.add(pt2262, radio);
    hub.setRepeatFilter(0);
    hub.begin();

    HostSide host;
    Rfxtrx bridge(hub, HostSide::write, &host);
    hub.addListener(bridge);

    auto feed = [&](const Bytes &bytes) { bridge.receive(bytes.data(), bytes.size()); };

    // pyRFXtrx connection: reset, get status, start receiver
    feed({0x0D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    check(host.packets.empty(), "rfxtrx reset", "no answer");

    const Bytes status = {0x0D, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    feed(Bytes(status.begin(), status.begin() + 6));  // Split across two reads
    feed(Bytes(status.begin() + 6, status.end()));
    check(host.packets.size() == 1 && host.packets[0].size() == 21 && host.packets[0][0] == 0x14 &&
              host.packets[0][1] == 0x01 && host.packets[0][3] == 0x01 && host.packets[0][4] == 0x02 &&
              host.packets[0][5] == 0x53,
          "rfxtrx status", "interface answer, 433.92 MHz transceiver");
    check(host.packets.size() == 1 && host.packets[0][7] == 0x08 && host.packets[0][9] == 0x06,
          "rfxtrx status modes", "Lighting4, ARC and AC on");

    // Received before "start receiver": not reported
    host.packets.clear();
    const Bytes arcOn = {0x07, 0x10, 0x01, 0x09, 0x43, 0x03, 0x01, 0x00};
    feed(arcOn);
    check(host.packets.size() == 1 && host.packets[0] == Bytes({0x04, 0x02, 0x01, 0x09, 0x00}) &&
              radio.transmissions == 1,
          "rfxtrx command ack", "transmitted, then ACK with the host sequence number");
    hub.poll();
    check(host.packets.size() == 1, "rfxtrx not started", "nothing reported before start receiver");

    feed({0x0D, 0x00, 0x00, 0x03, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    check(host.packets.size() == 2 && host.packets[1].size() == 21 && host.packets[1][2] == 0x07 &&
              Bytes(host.packets[1].begin() + 5, host.packets[1].end()) ==
                  Bytes({'C', 'o', 'p', 'y', 'r', 'i', 'g', 'h', 't', ' ', 'R', 'F', 'X', 'C', 'O', 'M'}),
          "rfxtrx start", "Copyright RFXCOM");

    // Command, then the radio hears it back: reported as Lighting1 (once per repeat: no repeat filter here)
    host.packets.clear();
    feed(arcOn);
    hub.poll();
    check(host.packets.size() >= 2 && host.packets[1].size() == 8 && host.packets[1][1] == 0x10 &&
              host.packets[1][4] == 0x43 && host.packets[1][5] == 0x03 && host.packets[1][6] == 0x01,
          "rfxtrx report", "ARC C3 on reported");

    // Set mode without ARC: ARC frames are no longer reported (PT2262 neither, its bit is off too)
    host.packets.clear();
    feed({0x0D, 0x00, 0x00, 0x04, 0x03, 0x53, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00});
    check(host.packets.size() == 1 && host.packets[0][4] == 0x03 && host.packets[0][7] == 0x00 &&
              host.packets[0][9] == 0x04,
          "rfxtrx set mode", "status with AC only");
    feed(arcOn);
    hub.poll();
    check(host.packets.size() == 2, "rfxtrx mode off", "ARC not reported");

    // Unsupported command: NAK, nothing transmitted
    host.packets.clear();
    const int before = radio.transmissions;
    feed({0x0B, 0x11, 0x00, 0x0A, 0x00, 0xC3, 0x3C, 0x12, 0x01, 0x02, 0x08, 0x00});
    check(host.packets.size() == 1 && host.packets[0] == Bytes({0x04, 0x02, 0x01, 0x0A, 0x02}) &&
              radio.transmissions == before,
          "rfxtrx nak", "dim command refused");

    // Unknown interface command
    host.packets.clear();
    feed({0x0D, 0x00, 0x00, 0x0B, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    check(host.packets.size() == 1 && host.packets[0][1] == 0x01 && host.packets[0][2] == 0xFF,
          "rfxtrx wrong command", "answered as wrong command");

    hub.removeListener(bridge);
}

}  // namespace

void runRfxtrxTests() {
    codecTests();
    sessionTests();
}

}  // namespace test
