// Hub: registration, send -> radio, radio -> listeners, repeat filter, message helpers.

#include <deque>
#include <functional>
#include <thread>

#include "rf32/hub.h"
#include "rf32/platform/system.h"
#include "rf32/protocols/arc.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/nexus.h"
#include "rf32/protocols/pt2262.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/somfy_rts.h"
#include "ram_flash.h"
#include "test_common.h"

using namespace rf32;

namespace test {

namespace {

// Pulse radio that hears its own transmissions.
class LoopbackPulseRadio : public radio::PulseRadio {
public:
    Result init() override {
        running = true;
        return kSuccess;
    }
    void uninit() override { running = false; }
    Result transmit(const protocols::PulseProtocol &protocol, const Message &message) override {
        RecordingSink sink;
        protocol.encode(message, sink);
        lastFrequency = protocol.frequencyHz();
        ++transmissions;
        queue.insert(queue.end(), sink.pulses.begin(), sink.pulses.end());
        Pulse idle;
        idle.level = false;
        idle.durationUs = 60000;
        queue.push_back(idle);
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
    bool running{false};
    int transmissions{0};
    uint32_t lastFrequency{0};
};

// Packet radio that hears its own transmissions.
class LoopbackPacketRadio : public radio::PacketRadio {
public:
    bool running{false};

    Result init(const protocols::PacketProtocol &protocol) override {
        running = protocol.id() != ProtocolId::Unknown;
        return running ? kSuccess : kNotSupported;
    }
    void uninit() override { running = false; }
    Result send(const uint8_t *data, size_t size) override {
        ++sent;
        push(data, size);
        if (answer) {
            answer(data, size, *this);
        }
        return kSuccess;
    }
    void push(const uint8_t *data, size_t size) {
        radio::Packet p;
        for (size_t i = 0; i < size; ++i) {
            p.data[i] = data[i];
        }
        p.length = static_cast<uint8_t>(size);
        p.rssiDbm = -60;
        packets.push_back(p);
    }
    Result receive(radio::Packet &packet) override {
        if (packets.empty()) {
            return kNoData;
        }
        packet = packets.front();
        packets.pop_front();
        return kSuccess;
    }
    std::deque<radio::Packet> packets;
    size_t sent{0};
    // Simulated device: answers each packet sent, after its echo
    std::function<void(const uint8_t *, size_t, LoopbackPacketRadio &)> answer;
};

struct Collector : public Listener {
    void onMessage(const Message &message) override { messages.push_back(message); }
    std::vector<Message> messages;
};

}  // namespace

void runHubTests() {
    LoopbackPulseRadio ook;
    LoopbackPacketRadio fsk;
    protocols::ChaconDio dio;
    protocols::SomfyRts somfy;
    protocols::Nexus nexus;
    RamFlash sauterFlash;
    FlashSettings sauterSettings(sauterFlash);
    sauterSettings.load();
    protocols::Sauter sauter(&sauterSettings);
    sauter.addRemote(0x5AB507, protocols::Sauter::kDefaultHeater);
    sauter.addRemote(0x123456, 0x0E16);

    Hub hub;
    check(hub.add(dio, ook) == kSuccess, "hub add", "dio");
    check(hub.add(somfy, ook) == kSuccess, "hub add", "somfy");
    check(hub.add(nexus, ook) == kSuccess, "hub add", "nexus");
    check(hub.add(sauter, fsk) == kSuccess, "hub add", "sauter");
    check(hub.add(dio, ook) == kInvalidParameters, "hub add", "duplicate rejected");
    protocols::Sauter other;
    check(hub.add(other, fsk) == kInvalidParameters, "hub add", "one packet protocol per radio");

    Collector collector;
    hub.addListener(collector);
    check(hub.init() == kSuccess && ook.running && fsk.running, "hub init", "radios started");
    check(hub.ready(ProtocolId::Sauter) && hub.ready(ProtocolId::ChaconDio) && !hub.ready(ProtocolId::Arc), "hub init",
          "ready per protocol");
    hub.uninit();
    check(!ook.running && !fsk.running, "hub uninit", "radios stopped");
    check(!hub.ready(ProtocolId::Sauter) && !hub.ready(ProtocolId::ChaconDio), "hub uninit", "not ready");
    check(hub.init() == kSuccess && ook.running && fsk.running, "hub init", "started again after uninit");

    // DIO: 4 copies on air, one message reported
    using protocols::ChaconDio;
    check(hub.send(ChaconDio::message(0xC33C12, 3, true)) == kSuccess, "hub dio", "send");
    check(ook.transmissions == 1 && ook.lastFrequency == 433920000, "hub dio", "one transmission at 433.92");
    check(hub.poll() == 1 && collector.messages.size() == 1, "hub dio", "repeats filtered");
    check(hub.send(ChaconDio::message(0xC33C12, 16, true)) == kInvalidParameters && ook.transmissions == 1, "hub dio", "invalid unit not sent");
    if (!collector.messages.empty()) {
        const Message &m = collector.messages.back();
        check(m.protocol == ProtocolId::ChaconDio && m.address == 0xC33C12 && m.unit == 3 && m.command == Command::On,
              "hub dio", "content");
    }

    // Same message again: filtered within the window, reported after it
    hub.send(ChaconDio::message(0xC33C12, 3, true));
    check(hub.poll() == 0, "hub dio", "same press within 600 ms filtered");
    time_delay_ms(Hub::kDefaultRepeatFilterMs + 1);
    hub.send(ChaconDio::message(0xC33C12, 3, true));
    check(hub.poll() == 1, "hub dio", "same press later reported");

    // Pulse callback: every captured pulse, decoding unchanged
    struct PulseCount {
        const radio::PulseRadio *radio{nullptr};
        size_t pulses{0};
        uint32_t lastUs{0};
    } count;
    hub.setPulseCallback(
        [](const radio::PulseRadio &radio, const Pulse &pulse, void *context) {
            PulseCount &c = *static_cast<PulseCount *>(context);
            c.radio = &radio;
            ++c.pulses;
            c.lastUs = pulse.durationUs;
        },
        &count);
    time_delay_ms(Hub::kDefaultRepeatFilterMs + 1);
    hub.send(ChaconDio::message(0xC33C12, 3, true));
    const size_t onAir = ook.queue.size();
    check(hub.poll() == 1, "hub pulse callback", "message still decoded");
    check(count.radio == &ook && count.pulses == onAir && count.lastUs == 60000, "hub pulse callback",
          "every pulse seen");
    hub.setPulseCallback(nullptr);
    time_delay_ms(Hub::kDefaultRepeatFilterMs + 1);
    hub.send(ChaconDio::message(0xC33C12, 3, true));
    check(hub.poll() == 1 && count.pulses == onAir, "hub pulse callback", "removed");

    collector.messages.clear();
    check(hub.send(ChaconDio::groupMessage(0xC33C12, false)) == kSuccess && hub.poll() == 1 &&
              collector.messages[0].group && collector.messages[0].command == Command::Off,
          "hub dio", "group off");

    // Queue: sent by the next poll()
    Message queued;
    queued.protocol = ProtocolId::ChaconDio;
    queued.address = 0x111111;
    queued.unit = 1;
    queued.command = Command::Off;
    const int before = ook.transmissions;
    check(hub.queue(queued) == kSuccess && ook.transmissions == before, "hub queue", "not sent yet");
    for (size_t i = 1; i < Hub::kTxQueueSize; ++i) {
        queued.unit = static_cast<uint8_t>(i + 1);
        hub.queue(queued);
    }
    check(hub.queue(queued) == kFull, "hub queue", "full");
    Message unsupported;
    unsupported.protocol = ProtocolId::Seamaid;
    check(hub.queue(unsupported) == kNotSupported, "hub queue", "unregistered protocol");
    collector.messages.clear();
    check(hub.poll() == Hub::kTxQueueSize && ook.transmissions == before + static_cast<int>(Hub::kTxQueueSize),
          "hub queue", "sent in order by poll");
    check(collector.messages.size() == Hub::kTxQueueSize && collector.messages[0].unit == 1 &&
              collector.messages.back().unit == Hub::kTxQueueSize,
          "hub queue", "order");
    check(hub.queue(queued) == kSuccess, "hub queue", "room again");
    hub.poll();

    // Another task queues while the loop polls
    const int start = ook.transmissions;
    std::thread producer([&hub]() {
        Message m;
        m.protocol = ProtocolId::ChaconDio;
        m.address = 0x222222;
        m.command = Command::On;
        for (int i = 0; i < 200; ++i) {
            m.unit = static_cast<uint8_t>(i % 16);
            while (hub.queue(m) == kFull) {
                std::this_thread::yield();
            }
        }
    });
    while (ook.transmissions - start < 200) {
        hub.poll();
    }
    producer.join();
    while (!ook.queue.empty()) {
        hub.poll();  // Drain the pulses heard back
    }
    check(ook.transmissions - start == 200, "hub queue", "200 messages from another thread");

    // Somfy: rolling code increments and is saved
    RamFlash flash;
    FlashSettings settings(flash);
    check(settings.load() == kSuccess, "hub somfy", "settings");
    using protocols::SomfyButton;
    const auto press = [&hub](SomfyButton button) { return hub.send(protocols::SomfyRts::message(0x1A2B3C, button)); };
    const int sentBefore = ook.transmissions;
    check(press(SomfyButton::Up) == kInvalidState && ook.transmissions == sentBefore, "hub somfy", "no settings: not sent");
    somfy.setSettings(settings);
    check(somfy.setNextRollingCode(0x1A2B3C, 100) == kSuccess, "hub somfy", "take over a remote");
    check(press(SomfyButton::Up) == kSuccess && press(SomfyButton::Down) == kSuccess, "hub somfy", "send");
    check(settings.getInt32("rts_1A2B3C") == 102 && somfy.nextRollingCode(0x1A2B3C) == 102, "hub somfy",
          "rolling code saved");
    check(ook.lastFrequency == 433420000, "hub somfy", "433.42 MHz");
    collector.messages.clear();
    check(hub.poll() == 2 && collector.messages.size() == 2, "hub somfy", "two presses reported");
    if (collector.messages.size() == 2) {
        check(collector.messages[0].command == Command::Up && collector.messages[0].rollingCode == 100, "hub somfy",
              "first press");
        check(collector.messages[1].command == Command::Down && collector.messages[1].rollingCode == 101,
              "hub somfy", "second press");
    }

    // Gate: toggle
    check(press(SomfyButton::Toggle) == kSuccess, "hub somfy toggle", "send");
    collector.messages.clear();
    check(hub.poll() == 1 && !collector.messages.empty() && collector.messages[0].command == Command::Toggle &&
              collector.messages[0].rawCommand == 0xC && collector.messages[0].rollingCode == 102,
          "hub somfy toggle", "received as toggle");

    // Raw message (MQTT, console): same rolling code sequence as SomfyRts::message()
    Message raw;
    raw.protocol = ProtocolId::SomfyRts;
    raw.address = 0x1A2B3C;
    raw.command = Command::Toggle;
    collector.messages.clear();
    check(hub.send(raw) == kSuccess && hub.poll() == 1 && !collector.messages.empty() &&
              collector.messages[0].rollingCode == 103 && somfy.nextRollingCode(0x1A2B3C) == 104,
          "hub somfy raw", "rolling code from the protocol");
    raw.rollingCode = 500;
    collector.messages.clear();
    check(hub.send(raw) == kSuccess && hub.poll() == 1 && !collector.messages.empty() &&
              collector.messages[0].rollingCode == 500 && somfy.nextRollingCode(0x1A2B3C) == 501,
          "hub somfy raw", "explicit code sent as is, counter moves past it");

    // Sauter: a simulated heater answers each remote frame with the mode it applies. staleAnswers: answers
    // that still show the previous mode, as the real heater often does first.
    struct Heater {
        bool answers{true};
        int staleAnswers{0};
        HeaterMode mode{HeaterMode::Off};
    } heater;
    fsk.answer = [&heater](const uint8_t *data, size_t size, LoopbackPacketRadio &radio) {
        protocols::Sauter::Frame frame;
        if (!heater.answers || protocols::Sauter::decodeFrame(data, size, frame) != kSuccess) {
            return;
        }
        if (heater.staleAnswers > 0) {
            --heater.staleAnswers;
        } else {
            heater.mode = frame.mode;
        }
        uint8_t ack[protocols::Sauter::kAckFrameSize];
        protocols::Sauter::encodeAckFrame({frame.heater, static_cast<uint16_t>(frame.remoteId >> 8), heater.mode}, ack);
        radio.push(ack, sizeof(ack));
    };

    // Acknowledged at once: one frame, the frame and the acknowledgement reported during the send
    collector.messages.clear();
    fsk.sent = 0;
    check(hub.send(protocols::Sauter::message(0x5AB507, HeaterMode::Comfort, 21.3f)) == kSuccess && fsk.sent == 1,
          "hub sauter", "one frame when acknowledged");
    check(hub.poll() == 0 && collector.messages.size() == 2, "hub sauter", "frame and acknowledgement reported");
    if (collector.messages.size() == 2) {
        const Message &m = collector.messages[0];
        check(m.address == 0x5AB507 && m.unit == protocols::Sauter::kUnitRemote && m.heaterMode == HeaterMode::Comfort &&
                  m.setpoint == 21.5f,
              "hub sauter", "target rounded to 0.5");
        const Message &ack = collector.messages[1];
        check(ack.address == 0x5AB507 && ack.unit == protocols::Sauter::kUnitAck && ack.heaterMode == HeaterMode::Comfort,
              "hub sauter", "acknowledgement");
    }

    // First answer with the old mode: sent again
    heater.staleAnswers = 1;
    fsk.sent = 0;
    check(hub.send(protocols::Sauter::message(0x5AB507, HeaterMode::Off)) == kSuccess && fsk.sent == 2 &&
              heater.mode == HeaterMode::Off && !collector.messages.back().has(field::kSetpoint),
          "hub sauter", "sent again until the new mode is acknowledged");

    // No answer: every copy sent, then a timeout
    heater.answers = false;
    fsk.sent = 0;
    const uint32_t sendStart = time_now_ms();
    check(hub.send(protocols::Sauter::message(0x5AB507, HeaterMode::Eco, 17.0f)) == kTimeout && fsk.sent == 3 &&
              time_elapsed_ms(sendStart) >= 3 * protocols::Sauter::kAckTimeoutMs,
          "hub sauter", "timeout without acknowledgement");
    heater.answers = true;
    check(hub.send(protocols::Sauter::message(0x5AB507, HeaterMode::Count)) == kInvalidParameters, "hub sauter",
          "invalid mode not sent");

    Message fromRemote = protocols::Sauter::message(0x5AB507, HeaterMode::Eco, 17.5f);
    fromRemote.setTemperature(20.25f);
    collector.messages.clear();
    check(hub.send(fromRemote) == kSuccess && collector.messages.size() == 2, "hub sauter", "remote frame");
    if (!collector.messages.empty()) {
        check(collector.messages[0].setpoint == 17.5f && collector.messages[0].temperature == 20.25f, "hub sauter",
              "target and room temperature");
    }

    // Packet callback: every received packet, decoded or not, filtered copies included
    struct PacketCount {
        size_t packets{0};
        uint8_t lastLength{0};
        ProtocolId protocol{ProtocolId::Unknown};
    } packets;
    hub.setPacketCallback(
        [](const protocols::PacketProtocol &protocol, const radio::Packet &packet, void *context) {
            PacketCount &c = *static_cast<PacketCount *>(context);
            ++c.packets;
            c.lastLength = packet.length;
            c.protocol = protocol.id();
        },
        &packets);
    radio::Packet junk;
    junk.length = 3;
    fsk.packets.push_back(junk);
    check(hub.poll() == 0 && packets.packets == 1 && packets.lastLength == 3 && packets.protocol == ProtocolId::Sauter,
          "hub packet callback", "undecoded packet seen");
    check(hub.send(protocols::Sauter::message(0x5AB507, HeaterMode::Boost, 25.0f)) == kSuccess && hub.poll() == 0 &&
              packets.packets == 3 && packets.lastLength == protocols::Sauter::kAckFrameSize,
          "hub packet callback", "frame and acknowledgement seen");
    hub.setPacketCallback(nullptr);
    fsk.packets.push_back(junk);
    check(hub.poll() == 0 && packets.packets == 3, "hub packet callback", "removed");

    // A removed listener is not called any more
    Collector removed;
    check(hub.addListener(removed) == kSuccess, "hub listeners", "add");
    hub.removeListener(removed);
    fromRemote.address = 0x123456;
    collector.messages.clear();
    check(hub.send(fromRemote) == kSuccess && collector.messages.size() == 2 && removed.messages.empty(),
          "hub listeners", "removed listener not called");

    // Unknown protocol
    Message seamaid;
    seamaid.protocol = ProtocolId::Seamaid;
    seamaid.command = Command::On;
    check(hub.send(seamaid) == kNotSupported, "hub send", "unregistered protocol");

    // Arc and Pt2262 decode the same frames: the first one added reports them
    protocols::Arc arc;
    protocols::Pt2262 pt2262;
    Hub codes;
    codes.add(arc, ook);
    codes.add(pt2262, ook);
    Collector codeCollector;
    codes.addListener(codeCollector);
    check(codes.init() == kSuccess, "hub arc", "init");
    check(codes.send(protocols::Arc::message('C', 3, true)) == kSuccess && codes.poll() == 1 &&
              codeCollector.messages.back().protocol == ProtocolId::Arc,
          "hub arc", "reported once, as arc");
    check(codes.send(protocols::Pt2262::message(0xABCDE2)) == kSuccess && codes.poll() == 1 &&
              codeCollector.messages.back().protocol == ProtocolId::Pt2262,
          "hub arc", "other codes as pt2262");

    // Receive-only protocol
    Message sensor;
    sensor.protocol = ProtocolId::Rs8706w;
    check(hub.send(sensor) == kNotSupported, "hub send", "rs8706w not registered");
}

}  // namespace test
