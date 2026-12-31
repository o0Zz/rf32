// RFXtrx bridge: packet codec, a host session (reset, status, start, command, received message), the
// saved receiving modes and the RFY configuration commands.

#include <deque>
#include <vector>

#include "rf32/bridge/rfxtrx.h"
#include "rf32/core/settings.h"
#include "rf32/hub.h"
#include "rf32/protocols/arc.h"
#include "rf32/protocols/blyss.h"
#include "rf32/protocols/byron_sx.h"
#include "rf32/protocols/homeeasy_eu.h"
#include "rf32/protocols/kambrook.h"
#include "rf32/protocols/dooya.h"
#include "rf32/protocols/x10.h"
#include "rf32/protocols/x10_security.h"
#include "rf32/protocols/chacon_emw200.h"
#include "rf32/protocols/elro_ab400d.h"
#include "rf32/protocols/energenie5.h"
#include "rf32/protocols/energenie_ener002.h"
#include "rf32/protocols/impuls.h"
#include "rf32/protocols/lightwave_rf.h"
#include "rf32/protocols/livolo.h"
#include "rf32/protocols/rising_sun.h"
#include "rf32/protocols/select_plus.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/oregon.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/somfy_rts.h"
#include "ram_flash.h"
#include "test_common.h"

using namespace rf32;
using bridge::Rfxtrx;
using Bytes = std::vector<uint8_t>;

namespace test {

namespace {

// Pulse radio that hears its own transmissions.
class Loopback : public radio::PulseRadio {
public:
    Result init() override { return kSuccess; }
    void uninit() override {}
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
        HostSide &host = *static_cast<HostSide *>(context);
        host.packets.push_back(Bytes(data, data + size));
        host.transmissionsAtWrite.push_back(host.radio ? host.radio->transmissions : 0);
    }
    std::vector<Bytes> packets;
    std::vector<int> transmissionsAtWrite;  // Radio transmissions done when each packet was written
    const Loopback *radio{nullptr};
    void clear() {
        packets.clear();
        transmissionsAtWrite.clear();
    }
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
    // Lighting1 X10
    check(decoded({0x07, 0x10, 0x00, 0x00, 0x41, 0x01, 0x01, 0x00}, message) == kSuccess &&
              message.protocol == ProtocolId::X10 && message.address == 0 && message.unit == 1 &&
              message.command == Command::On,
          "rfxtrx x10 decode", "A1 on");
    check(decoded({0x07, 0x10, 0x00, 0x00, 0x42, 0x00, 0x05, 0x00}, message) == kSuccess &&
              message.protocol == ProtocolId::X10 && message.address == 1 && message.group &&
              message.command == Command::Off,
          "rfxtrx x10 decode", "B all off");
    check(decoded({0x07, 0x10, 0x00, 0x00, 0x43, 0x00, 0x02, 0x00}, message) == kSuccess &&
              message.command == Command::Raw && message.rawCommand == protocols::X10::kDim,
          "rfxtrx x10 decode", "C dim");
    check(encoded(protocols::X10::message('P', 16, false)) == Bytes({0x07, 0x10, 0x00, 0x00, 0x50, 0x10, 0x00, 0x00}),
          "rfxtrx x10 encode", "P16 off");
    check(decoded({0x07, 0x10, 0x00, 0x00, 0x41, 0x01, 0x07, 0x00}, message) == kNotSupported, "rfxtrx x10",
          "chime command is not supported");

    // Lighting2 HomeEasy EU: 32-bit address, channel as sent
    check(encoded(protocols::HomeEasyEu::message(0x79B2A5C3, 11, true, true)) ==
              Bytes({0x0B, 0x11, 0x01, 0x00, 0x79, 0xB2, 0xA5, 0xC3, 0x0B, 0x04, 0x00, 0x00}),
          "rfxtrx homeeasy encode", "group on");
    check(decoded({0x0B, 0x11, 0x01, 0x00, 0x79, 0xB2, 0xA5, 0xC3, 0x0B, 0x00, 0x00, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::HomeEasyEu::message(0x79B2A5C3, 11, false)),
          "rfxtrx homeeasy decode", "channel 11 off");

    // Chime Byron SX
    check(encoded(protocols::ByronSx::message(0x5A, 13)) == Bytes({0x07, 0x16, 0x00, 0x00, 0x00, 0x5A, 0x0D, 0x00}),
          "rfxtrx byron encode", "0x5A sound 13");
    check(decoded({0x07, 0x16, 0x00, 0x00, 0x00, 0xFF, 0x01, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::ByronSx::message(0xFF, 1)),
          "rfxtrx byron decode", "0xFF sound 1");
    check(decoded({0x07, 0x16, 0x01, 0x00, 0x00, 0xFF, 0x01, 0x00}, message) == kNotSupported, "rfxtrx chime",
          "Byron MP001 is not supported");

    // Lighting1 plugs with DIP switches, RFXtrx User Guide examples: N2 = switches 1101 000100 (C on),
    // N11 = 1101 101000 (switch 5 and B on)
    check(encoded(protocols::ElroAb400d::message(0x1A, 0x04, true)) ==
              Bytes({0x07, 0x10, 0x02, 0x00, 'N', 0x02, 0x01, 0x00}),
          "rfxtrx elro encode", "N2 on");
    check(decoded({0x07, 0x10, 0x02, 0x00, 'N', 11, 0x00, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::ElroAb400d::message(0x1B, 0x08, false)),
          "rfxtrx elro decode", "N11 off");
    check(decoded({0x07, 0x10, 0x02, 0x00, 'A', 33, 0x01, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::ElroAb400d::message(0x00, 0x01, true)),
          "rfxtrx elro decode", "A33 = switch E");
    for (uint8_t unit = 1; unit <= 64; ++unit) {
        Message impuls;
        const bool ok = decoded({0x07, 0x10, 0x05, 0x00, 'K', unit, 0x01, 0x00}, impuls) == kSuccess;
        check(ok && encoded(impuls) == Bytes({0x07, 0x10, 0x05, 0x00, 'K', unit, 0x01, 0x00}), "rfxtrx impuls",
              "unit round trip");
    }
    check(encoded(protocols::ChaconEmw200::message('C', 4, false)) ==
              Bytes({0x07, 0x10, 0x04, 0x00, 'C', 0x04, 0x00, 0x00}),
          "rfxtrx emw200 encode", "C4 off");
    check(encoded(protocols::RisingSun::message(3, 2, true)) == Bytes({0x07, 0x10, 0x06, 0x00, 'D', 0x02, 0x01, 0x00}),
          "rfxtrx risingsun encode", "D2 on");
    check(decoded({0x07, 0x10, 0x0A, 0x00, 'B', 0x03, 0x01, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::RisingSun::message(1, 3, true)),
          "rfxtrx gdr2 decode", "same codes as RisingSun");
    check(decoded({0x07, 0x10, 0x03, 0x00, 'B', 0x03, 0x01, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::Arc::message('B', 3, true)),
          "rfxtrx waveman decode", "same codes as ARC");
    // Energenie 5-gang: jumpers 10001 button 1 = I6 (guide example)
    check(decoded({0x07, 0x10, 0x09, 0x00, 'I', 0x06, 0x01, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::Energenie5::message(0x11, 1, true)),
          "rfxtrx energenie decode", "I6");
    check(encoded(protocols::Energenie5::message(0x10, 1, true)) == Bytes({0x07, 0x10, 0x09, 0x00, 'I', 0x01, 0x01, 0x00}),
          "rfxtrx energenie encode", "I1");
    check(decoded({0x07, 0x10, 0x07, 0x00, 'A', 0x01, 0x01, 0x00}, message) == kNotSupported, "rfxtrx philips",
          "not supported");

    // Lighting5 Livolo
    check(encoded(protocols::Livolo::message(0x1234, 8)) ==
              Bytes({0x0A, 0x14, 0x0A, 0x00, 0x00, 0x12, 0x34, 0x08, 0x0A, 0x00, 0x00}),
          "rfxtrx livolo encode", "button 8");
    check(decoded({0x0A, 0x14, 0x0A, 0x00, 0x00, 0x12, 0x34, 0x00, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.protocol == ProtocolId::Livolo && message.address == 0x1234 && message.command == Command::Off,
          "rfxtrx livolo decode", "all off");
    check(decoded({0x0A, 0x14, 0x0A, 0x00, 0x00, 0x12, 0x34, 0x00, 0x10, 0x00, 0x00}, message) == kSuccess &&
              message.command == Command::Raw && message.rawCommand == 114,
          "rfxtrx livolo decode", "scene 2");
    check(decoded({0x0A, 0x14, 0x05, 0x00, 0x00, 0x12, 0x34, 0x00, 0x01, 0x00, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::Livolo::message(0x1234, 1)),
          "rfxtrx livolo decode", "gang 1 toggle");
    check(decoded({0x0A, 0x14, 0x0A, 0x00, 0x00, 0x12, 0x34, 0x00, 0x08, 0x00, 0x00}, message) == kNotSupported,
          "rfxtrx livolo", "dimming is not supported");

    // LightwaveRF: Lighting5 subtype 0x00
    using protocols::LightwaveRf;
    check(encoded(LightwaveRf::message(0x6F4A21, 3, true)) ==
              Bytes({0x0A, 0x14, 0x00, 0x00, 0x6F, 0x4A, 0x21, 0x03, 0x01, 0x00, 0x00}),
          "rfxtrx lightwave encode", "unit 3 on");
    check(encoded(LightwaveRf::level(0x6F4A21, 3, 20)) ==
              Bytes({0x0A, 0x14, 0x00, 0x00, 0x6F, 0x4A, 0x21, 0x03, 0x10, 0x14, 0x00}),
          "rfxtrx lightwave encode", "level 20");
    check(decoded({0x0A, 0x14, 0x00, 0x00, 0x6F, 0x4A, 0x21, 0x02, 0x00, 0x00, 0x00}, message) == kSuccess &&
              sameContent(message, LightwaveRf::message(0x6F4A21, 2, false)),
          "rfxtrx lightwave decode", "unit 2 off");
    check(decoded({0x0A, 0x14, 0x00, 0x00, 0x6F, 0x4A, 0x21, 0x02, 0x10, 0x1F, 0x00}, message) == kSuccess &&
              sameContent(message, LightwaveRf::level(0x6F4A21, 2, 31)),
          "rfxtrx lightwave decode", "level 31");
    check(decoded({0x0A, 0x14, 0x00, 0x00, 0x6F, 0x4A, 0x21, 0x00, 0x02, 0x00, 0x00}, message) == kSuccess &&
              message.command == Command::Off && message.group,
          "rfxtrx lightwave decode", "group off");
    check(decoded({0x0A, 0x14, 0x00, 0x00, 0x6F, 0x4A, 0x21, 0x01, 0x04, 0x00, 0x00}, message) == kSuccess &&
              message.command == Command::Raw && message.rawCommand == LightwaveRf::kMood + 2,
          "rfxtrx lightwave decode", "mood 2");
    check(decoded({0x0A, 0x14, 0x00, 0x00, 0x6F, 0x4A, 0x21, 0x01, 0x0B, 0x00, 0x00}, message) == kNotSupported,
          "rfxtrx lightwave decode", "lock not supported");

    // Dooya: Blinds1 BlindsT6, 28-bit id (id4 in the high nibble of byte 7), unit 0 = all
    using protocols::Dooya;
    check(encoded(Dooya::message(0x5638010, 1, Command::Up)) ==
              Bytes({0x09, 0x19, 0x06, 0x00, 0x56, 0x38, 0x01, 0x01, 0x00, 0x00}),
          "rfxtrx dooya encode", "563801 0 channel 1 open");
    check(decoded({0x09, 0x19, 0x06, 0x00, 0x01, 0x01, 0x01, 0x12, 0x02, 0x00}, message) == kSuccess &&
              sameContent(message, Dooya::message(0x0101011, 2, Command::Stop)),
          "rfxtrx dooya decode", "openHAB example: id 0101011, unit 2, stop");
    check(decoded({0x09, 0x19, 0x06, 0x00, 0x01, 0x01, 0x01, 0x10, 0x03, 0x00}, message) == kSuccess &&
              message.group && message.command == Command::Prog,
          "rfxtrx dooya decode", "all, confirm");
    check(decoded({0x09, 0x19, 0x06, 0x00, 0x01, 0x01, 0x01, 0x12, 0x05, 0x00}, message) == kSuccess &&
              message.command == Command::Raw && message.rawCommand == Dooya::kLight,
          "rfxtrx dooya decode", "light");
    check(decoded({0x09, 0x19, 0x06, 0x00, 0x01, 0x01, 0x01, 0x12, 0x04, 0x00}, message) == kNotSupported &&
              decoded({0x09, 0x19, 0x00, 0x00, 0x01, 0x01, 0x01, 0x12, 0x00, 0x00}, message) == kNotSupported,
          "rfxtrx dooya decode", "intermediate position and RollerTrol not supported");

    // Kambrook: Lighting2 subtype 3, house in id1
    using protocols::Kambrook;
    check(encoded(Kambrook::message(0x0050325, 1, true)) ==
              Bytes({0x0B, 0x11, 0x03, 0x00, 0x00, 0x05, 0x03, 0x25, 0x01, 0x01, 0x0F, 0x00}),
          "rfxtrx kambrook encode", "A 050325 1 on");
    check(decoded({0x0B, 0x11, 0x03, 0x00, 0x02, 0x01, 0x02, 0x03, 0x04, 0x00, 0x00, 0x00}, message) == kSuccess &&
              sameContent(message, Kambrook::message(0x2010203, 4, false)),
          "rfxtrx kambrook decode", "C 010203 4 off");
    check(decoded({0x0B, 0x11, 0x03, 0x00, 0x00, 0x01, 0x02, 0x03, 0x00, 0x03, 0x00, 0x00}, message) == kNotSupported,
          "rfxtrx kambrook decode", "group not supported");

    // Blyss: Lighting6
    Message blyssOn = protocols::Blyss::message(0x795F7, 1, true);
    blyssOn.setRollingCode(0xDA2F);
    check(encoded(blyssOn) == Bytes({0x0B, 0x15, 0x00, 0x00, 0x95, 0xF7, 'H', 0x01, 0x00, 0x01, 0x2F, 0x00}),
          "rfxtrx blyss encode", "H1 on, rolling code DA");
    check(decoded({0x0B, 0x15, 0x00, 0x00, 0xF0, 0x9A, 0x42, 0x01, 0x00, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.protocol == ProtocolId::Blyss && message.address == 0x1F09A && message.unit == 1 &&
              message.command == Command::On && message.rollingCode == 0x9800,
          "rfxtrx blyss decode", "node-rfxcom example: F09A B1 on");
    check(decoded({0x0B, 0x15, 0x00, 0x00, 0xF0, 0x9A, 0x41, 0x00, 0x03, 0x02, 0x00, 0x00}, message) == kSuccess &&
              message.group && message.command == Command::Off && (message.rollingCode >> 8) == 0x1E,
          "rfxtrx blyss decode", "group off, sequence 2");

    // Energenie ENER010: houses A..P at kHouseBase, others as Lighting4
    using protocols::EnergenieEner002;
    check(encoded(EnergenieEner002::message(0x6C6C6, 2, true)) == Bytes({0x07, 0x10, 0x08, 0x00, 'G', 0x02, 0x01, 0x00}),
          "rfxtrx ener010 encode", "G2 on");
    check(encoded(EnergenieEner002::message(0x6C6C0, 0, false)) == Bytes({0x07, 0x10, 0x08, 0x00, 'A', 0x00, 0x05, 0x00}),
          "rfxtrx ener010 encode", "A all off");
    check(encoded(EnergenieEner002::message(0x12345, 1, true)) ==
              Bytes({0x09, 0x13, 0x00, 0x00, 0x12, 0x34, 0x5F, 0x00, 0xD0, 0x00}),
          "rfxtrx ener010 encode", "other house as Lighting4");
    check(decoded({0x07, 0x10, 0x08, 0x00, 'G', 0x03, 0x00, 0x00}, message) == kSuccess &&
              sameContent(message, EnergenieEner002::message(0x6C6C6, 3, false)),
          "rfxtrx ener010 decode", "G3 off");
    check(decoded({0x07, 0x10, 0x08, 0x00, 'P', 0x00, 0x06, 0x00}, message) == kSuccess &&
              sameContent(message, EnergenieEner002::message(0x6C6CF, 0, true)),
          "rfxtrx ener010 decode", "P all on");
    check(decoded({0x07, 0x10, 0x08, 0x00, 'A', 0x05, 0x01, 0x00}, message) == kNotSupported, "rfxtrx ener010 decode",
          "socket 5");

    // Chime SelectPlus
    check(encoded(protocols::SelectPlus::message(0x1C33)) == Bytes({0x07, 0x16, 0x02, 0x00, 0x1C, 0x33, 0x01, 0x00}),
          "rfxtrx selectplus encode", "0x1C33");
    check(decoded({0x07, 0x16, 0x02, 0x00, 0x1C, 0x33, 0x01, 0x00}, message) == kSuccess &&
              sameContent(message, protocols::SelectPlus::message(0x1C33)),
          "rfxtrx selectplus decode", "0x1C33");

    // Hideki thermo-hygrometer: TFA TS34C / Cresta subtype
    Message hideki;
    hideki.protocol = ProtocolId::Hideki;
    hideki.address = 0x14;
    hideki.unit = 1;
    hideki.setTemperature(22.3f);
    hideki.setHumidity(73);
    const Bytes hidekiPacket = encoded(hideki);
    check(hidekiPacket.size() == 11 && hidekiPacket[1] == 0x52 && hidekiPacket[2] == 0x07, "rfxtrx hideki",
          "0x52 subtype 0x07");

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
    check(decoded({0x0C, 0x1A, 0x00, 0x01, 0x01, 0x23, 0x45, 0x02, 0x13, 0x00, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.command == Command::Raw &&
              message.rawCommand == static_cast<uint8_t>(protocols::SomfyButton::SunFlag) && message.repeat == 0,
          "rfxtrx rfy sun", "sun automation on");
    check(decoded({0x0C, 0x1A, 0x00, 0x01, 0x01, 0x23, 0x45, 0x02, 0x09, 0x00, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.command == Command::Prog && message.repeat == protocols::SomfyRts::repeatForHoldMs(7500) &&
              message.repeat >= 45 && message.repeat <= 60,
          "rfxtrx rfy program 7 s", "program held 7.5 s");
    check(decoded({0x0C, 0x1A, 0x00, 0x01, 0x01, 0x23, 0x45, 0x02, 0x0F, 0x00, 0x00, 0x00, 0x00}, message) == kSuccess &&
              message.command == Command::Up && message.repeat == 2,
          "rfxtrx rfy short", "up < 0.5 s: two frames");
    check(decoded({0x0C, 0x1A, 0x00, 0x01, 0x01, 0x23, 0x45, 0x02, 0x06, 0x00, 0x00, 0x00, 0x00}, message) == kNotSupported,
          "rfxtrx rfy list", "list remotes is not a transmission");
    check(encoded(protocols::SomfyRts::message(0x123452, protocols::SomfyButton::MyUp))[8] == 0x02,
          "rfxtrx rfy encode combination", "My + Up = up / stop");
    check(encoded(protocols::SomfyRts::message(0x123452, protocols::SomfyButton::Down)) ==
              Bytes({0x0C, 0x1A, 0x00, 0x00, 0x01, 0x23, 0x45, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00}),
          "rfxtrx rfy encode", "remote 0x123452 down");

    // Sensors
    Message nexus;
    nexus.protocol = ProtocolId::Nexus;
    nexus.address = 0x5A;
    nexus.unit = 2;
    nexus.setTemperature(-3.4f);
    nexus.setHumidity(55.0f);
    nexus.setBatteryLow(false);
    check(encoded(nexus) == Bytes({0x0A, 0x52, 0x0A, 0x00, 0x5A, 0x02, 0x80, 0x22, 0x37, 0x01, 0x09}),
          "rfxtrx temp hum", "-3.4 C, 55 %, battery ok");
    nexus.setBatteryLow(true);
    check(encoded(nexus)[10] == 0x00, "rfxtrx battery low", "battery level 0");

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

    Message humidity;
    humidity.protocol = ProtocolId::LaCrosseTx;
    humidity.address = 0x2C;
    humidity.setHumidity(48);
    check(encoded(humidity) == Bytes({0x08, 0x51, 0x01, 0x00, 0x2C, 0x00, 0x30, 0x01, 0x09}), "rfxtrx humidity",
          "La Crosse 48 %");

    Message rubicson;
    rubicson.protocol = ProtocolId::Nexus;
    rubicson.address = 0x5A;
    rubicson.unit = 2;
    rubicson.setTemperature(-1.5f);
    rubicson.setBatteryLow(true);
    check(encoded(rubicson) == Bytes({0x08, 0x50, 0x09, 0x00, 0x5A, 0x02, 0x80, 0x0F, 0x00}), "rfxtrx temp",
          "Rubicson -1.5 C, battery low");

    Message v1;
    v1.protocol = ProtocolId::OregonV1;
    v1.address = 5;
    v1.unit = 1;
    v1.setTemperature(-2.5f);
    v1.setBatteryLow(false);
    check(encoded(v1) == Bytes({0x08, 0x50, 0x01, 0x00, 0x05, 0x01, 0x80, 0x19, 0x09}), "rfxtrx temp",
          "Oregon v1 as THR128, -2.5 C");

    Message wt450;
    wt450.protocol = ProtocolId::Wt450;
    wt450.address = 13;
    wt450.unit = 1;
    wt450.setTemperature(25.5f);
    wt450.setHumidity(14);
    wt450.setBatteryLow(false);
    check(encoded(wt450) == Bytes({0x0A, 0x52, 0x08, 0x00, 0x0D, 0x01, 0x00, 0xFF, 0x0E, 0x02, 0x09}),
          "rfxtrx temp hum", "WT450 25.5 C, 14 %");

    Message bbq;
    bbq.protocol = ProtocolId::MaverickEt73x;
    bbq.address = 0xBEEF;
    bbq.setTemperature(75);
    bbq.setTemperature2(230);
    check(encoded(bbq) == Bytes({0x0A, 0x4E, 0x01, 0x00, 0xBE, 0xEF, 0x00, 0x4B, 0x00, 0xE6, 0x09}), "rfxtrx bbq",
          "Maverick 75 C / 230 C");

    Message baro;
    baro.protocol = ProtocolId::Oregon;
    baro.address = 0x5D5041;
    baro.setTemperature(22.2f);
    baro.setHumidity(58);
    baro.setPressure(1009);
    check(encoded(baro) == Bytes({0x0D, 0x54, 0x01, 0x00, 0x41, 0x00, 0x00, 0xDE, 0x3A, 0x01, 0x03, 0xF1, 0x00, 0x09}),
          "rfxtrx temp hum baro", "BTHR918 22.2 C, 58 %, 1009 hPa");

    Message uv;
    uv.protocol = ProtocolId::Oregon;
    uv.address = 0xD87423;
    uv.unit = 1;
    uv.setUv(7);
    check(encoded(uv) == Bytes({0x09, 0x57, 0x02, 0x00, 0x23, 0x01, 0x46, 0x00, 0x00, 0x09}), "rfxtrx uv",
          "UVN800 index 7");

    Message owl;
    owl.protocol = ProtocolId::Oregon;
    owl.address = 0xC1801230;
    owl.setPower(2576);
    check(encoded(owl).empty(), "rfxtrx energy", "CM180 power without total not reported");
    owl.setEnergy(2.0f);  // 2000 Wh x 223.666 = 447332 = 0x06D364
    check(encoded(owl) == Bytes({0x11, 0x5A, 0x02, 0x00, 0x12, 0x30, 0x00, 0x00, 0x00, 0x0A, 0x10, 0x00, 0x00, 0x00,
                                 0x06, 0xD3, 0x64, 0x09}),
          "rfxtrx energy", "CM180 2576 W, 2 kWh");

    // X10 security: door (alarm / normal, delayed or not, tamper), motion, remote
    const auto security = [](uint16_t id, uint8_t event, bool batteryLow) {
        Message m;
        m.protocol = ProtocolId::X10Security;
        m.address = id;
        m.rawCommand = event;
        bool motion;
        m.command = protocols::X10Security::isSensorEvent(event, motion) ? (event & 0x80 ? Command::Off : Command::On)
                                                                         : Command::Raw;
        m.setBatteryLow(batteryLow);
        return m;
    };
    check(encoded(security(0xF58E, 0x84, false)) == Bytes({0x08, 0x20, 0x00, 0x00, 0x00, 0xF5, 0x8E, 0x00, 0x09}),
          "rfxtrx x10 security", "door closed");
    check(encoded(security(0x3133, 0x00, true)) == Bytes({0x08, 0x20, 0x00, 0x00, 0x00, 0x31, 0x33, 0x03, 0x00}),
          "rfxtrx x10 security", "door open delayed, battery low");
    check(encoded(security(0x3133, 0x44, false))[7] == 0x82, "rfxtrx x10 security", "door open, tamper");
    check(encoded(security(0x1234, 0x0C, false))[2] == 0x01 && encoded(security(0x1234, 0x0C, false))[7] == 0x04 &&
              encoded(security(0x1234, 0x8C, false))[7] == 0x05,
          "rfxtrx x10 security", "motion, no motion");
    check(encoded(security(0x1234, 0x06, false))[2] == 0x02 && encoded(security(0x1234, 0x06, false))[7] == 0x09 &&
              encoded(security(0x1234, 0x86, false))[7] == 0x0D && encoded(security(0x1234, 0x88, false))[7] == 0x06 &&
              encoded(security(0x1234, 0x46, false))[7] == 0x13,
          "rfxtrx x10 security", "remote arm, disarm, panic, lights");
    check(encoded(security(0x1234, 0x10, false)).empty(), "rfxtrx x10 security", "unknown event not reported");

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
    hub.init();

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
    feed({0x0D, 0x00, 0x00, 0x0B, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    check(host.packets.size() == 1 && host.packets[0][1] == 0x01 && host.packets[0][2] == 0xFF,
          "rfxtrx wrong command", "answered as wrong command");

    // Frequency select: answered with the status
    host.packets.clear();
    feed({0x0D, 0x00, 0x00, 0x0C, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    check(host.packets.size() == 1 && host.packets[0][2] == 0x00 && host.packets[0][4] == 0x53,
          "rfxtrx frequency", "status answer");

    hub.removeListener(bridge);
}

const Bytes kStatus = {0x0D, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

Bytes rfy(uint8_t sequence, uint32_t id, uint8_t unit, uint8_t command) {
    return {0x0C, 0x1A, 0x00, sequence, static_cast<uint8_t>(id >> 16), static_cast<uint8_t>(id >> 8),
            static_cast<uint8_t>(id), unit, command, 0x00, 0x00, 0x00, 0x00};
}

void settingsTests() {
    RamFlash flash;
    FlashSettings settings(flash);
    settings.load();
    Loopback radio;
    Hub hub;
    protocols::SomfyRts somfy(&settings);
    protocols::ChaconDio dio;
    protocols::Arc arc;
    protocols::Oregon oregon;
    hub.add(somfy, radio);
    hub.add(dio, radio);
    hub.add(arc, radio);
    hub.add(oregon, radio);
    hub.init();

    HostSide host;
    host.radio = &radio;
    {
        Rfxtrx bridge(hub, HostSide::write, &host);
        bridge.setSettings(settings);
        bridge.setSomfy(somfy);
        auto feed = [&](const Bytes &bytes) { bridge.receive(bytes.data(), bytes.size()); };

        // Set mode (AC and Oregon only), then save
        feed({0x0D, 0x00, 0x00, 0x01, 0x03, 0x53, 0x00, 0x00, 0x00, 0x24, 0x00, 0x00, 0x00, 0x00});
        feed({0x0D, 0x00, 0x00, 0x02, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
        check(host.packets.size() == 2 && host.packets[1][4] == 0x06 && host.packets[1][9] == 0x24,
              "rfxtrx save", "status answer with the saved modes");

        // RFY: two remotes used, listed, then erased
        host.clear();
        feed(rfy(0x10, 0x12345, 2, 0x01));
        feed(rfy(0x11, 0x00ABC, 0, 0x03));
        check(host.packets.size() == 2 && host.packets[1] == Bytes({0x04, 0x02, 0x01, 0x11, 0x00}) &&
                  somfy.nextRollingCode(0x123452) == 2 && somfy.nextRollingCode(0x00ABC0) == 2,
              "rfxtrx rfy new remotes", "sent without program, rolling codes saved");

        host.clear();
        feed(rfy(0x12, 0, 0, 0x06));
        bool listed = host.packets.size() == 3 && host.packets[2] == Bytes({0x04, 0x02, 0x01, 0x12, 0x00});
        for (size_t i = 0; listed && i < 2; ++i) {
            const Bytes &remote = host.packets[i];
            listed = remote.size() == 21 && remote[1] == 0x01 && remote[2] == 0x03 && remote[3] == 0x12 &&
                     remote[5] == i;
        }
        check(listed && host.packets[0][6] == 0x01 && host.packets[0][7] == 0x23 && host.packets[0][8] == 0x45 &&
                  host.packets[0][9] == 0x02 && host.packets[1][8] == 0xBC && host.packets[1][9] == 0x00,
              "rfxtrx rfy list remotes", "one interface message per remote, then ACK");

        host.clear();
        feed(rfy(0x13, 0x12345, 2, 0x0D));
        check(host.packets.size() == 1 && host.packets[0][4] == 0x00 && somfy.nextRollingCode(0x123452) == 1 &&
                  somfy.forEachRemote(nullptr, nullptr) == 1,
              "rfxtrx rfy erase this", "remote forgotten");
        feed(rfy(0x14, 0, 0, 0x0E));
        check(host.packets.size() == 2 && host.packets[1][4] == 0x00 && somfy.forEachRemote(nullptr, nullptr) == 0,
              "rfxtrx rfy erase all", "no remote left");

        // Long press: ACK before the transmission
        host.clear();
        const int before = radio.transmissions;
        feed(rfy(0x15, 0x12345, 2, 0x08));
        check(host.packets.size() == 1 && host.packets[0] == Bytes({0x04, 0x02, 0x01, 0x15, 0x00}) &&
                  host.transmissionsAtWrite[0] == before && radio.transmissions == before + 1,
              "rfxtrx rfy long press", "ACK first, then the transmission");
    }

    // Started again: the saved modes are back
    host.clear();
    Rfxtrx bridge(hub, HostSide::write, &host);
    bridge.setSettings(settings);
    bridge.receive(kStatus.data(), kStatus.size());
    check(host.packets.size() == 1 && host.packets[0][7] == 0x00 && host.packets[0][9] == 0x24,
          "rfxtrx load", "saved modes applied at start");

    // Without settings and Somfy: RFY configuration refused
    host.clear();
    Rfxtrx bare(hub, HostSide::write, &host);
    const Bytes list = rfy(0x20, 0, 0, 0x06);
    bare.receive(list.data(), list.size());
    check(host.packets.size() == 1 && host.packets[0][4] == 0x02, "rfxtrx rfy no somfy", "NAK");
}

// Host on a SerialPort: what the host sends waits in rx, what the bridge writes lands in tx.
class FakePort : public SerialPort {
public:
    Result init() override {
        ++inits;
        open = true;
        return kSuccess;
    }
    void uninit() override { open = false; }
    void write(const uint8_t *data, size_t size) override { tx.insert(tx.end(), data, data + size); }
    size_t read(uint8_t *data, size_t size) override {
        size_t count = 0;
        while (count < size && !rx.empty()) {
            data[count++] = rx.front();
            rx.pop_front();
        }
        return count;
    }
    std::deque<uint8_t> rx;
    Bytes tx;
    bool open{false};
    int inits{0};
};

void serialPortTests() {
    Loopback radio;
    Hub hub;
    protocols::Arc arc;
    hub.add(arc, radio);
    // Default repeat filter: the radio repeats each frame, the host gets it once
    hub.init();

    FakePort port;
    Rfxtrx bridge(hub, port);
    check(bridge.init() == kSuccess && port.open && port.inits == 1, "rfxtrx port", "init starts the port");

    const Bytes status = {0x0D, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    const Bytes start = {0x0D, 0x00, 0x00, 0x02, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    port.rx.insert(port.rx.end(), status.begin(), status.end());
    port.rx.insert(port.rx.end(), start.begin(), start.end());
    bridge.poll();
    check(port.rx.empty() && port.tx.size() == 42 && port.tx[0] == 0x14 && port.tx[21] == 0x14 && bridge.started(),
          "rfxtrx port", "status and start receiver answered on the port");

    // Received messages reach the host through the port: the bridge is a hub listener
    port.tx.clear();
    hub.send(protocols::Arc::message('C', 3, true));
    hub.poll();
    check(port.tx == encoded(protocols::Arc::message('C', 3, true), 0), "rfxtrx port", "received message on the port");

    check(bridge.init() == kSuccess, "rfxtrx port", "init again");
    port.tx.clear();
    hub.send(protocols::Arc::message('C', 3, false));
    hub.poll();
    check(port.tx.size() == 8, "rfxtrx port", "registered once on the hub");

    bridge.uninit();
    port.tx.clear();
    hub.send(protocols::Arc::message('C', 3, true));
    hub.poll();
    check(!port.open && port.tx.empty() && !bridge.started(), "rfxtrx port", "uninit: port closed, nothing reported");
}

}  // namespace

void runRfxtrxTests() {
    codecTests();
    sessionTests();
    settingsTests();
    serialPortTests();
}

}  // namespace test
