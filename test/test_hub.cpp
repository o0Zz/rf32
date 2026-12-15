// Hub: registration, send -> radio, radio -> listeners, repeat filter, devices.

#include <deque>
#include <thread>

#include "rf32/devices/devices.h"
#include "rf32/hub.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/digoo_r8h.h"
#include "rf32/protocols/rs8706w.h"
#include "rf32/protocols/somfy_rts.h"
#include "test_common.h"

using namespace rf32;

namespace test {

namespace {

// Pulse radio that hears its own transmissions.
class LoopbackPulseRadio : public radio::PulseRadio {
public:
    Result begin() override {
        begun = true;
        return kSuccess;
    }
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
    bool begun{false};
    int transmissions{0};
    uint32_t lastFrequency{0};
};

// Packet radio that hears its own transmissions.
class LoopbackPacketRadio : public radio::PacketRadio {
public:
    Result begin(const protocols::PacketProtocol &protocol) override {
        return protocol.id() != ProtocolId::Unknown ? kSuccess : kNotSupported;
    }
    Result send(const uint8_t *data, size_t size) override {
        radio::Packet p;
        for (size_t i = 0; i < size; ++i) {
            p.data[i] = data[i];
        }
        p.length = static_cast<uint8_t>(size);
        p.rssiDbm = -60;
        packets.push_back(p);
        return kSuccess;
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
    protocols::DigooR8h digoo;
    protocols::Sauter sauter;

    Hub hub;
    check(hub.add(dio, ook) == kSuccess, "hub add", "dio");
    check(hub.add(somfy, ook) == kSuccess, "hub add", "somfy");
    check(hub.add(digoo, ook) == kSuccess, "hub add", "digoo");
    check(hub.add(sauter, fsk) == kSuccess, "hub add", "sauter");
    check(hub.add(dio, ook) == kInvalidParameters, "hub add", "duplicate rejected");
    protocols::Sauter other;
    check(hub.add(other, fsk) == kInvalidParameters, "hub add", "one packet protocol per radio");

    Collector collector;
    hub.addListener(collector);
    check(hub.begin() == kSuccess && ook.begun, "hub begin", "radios started");

    // DIO: 4 copies on air, one message reported
    devices::ChaconDioRemote remote(hub, 0xC33C12);
    check(remote.on(3) == kSuccess, "hub dio", "send");
    check(ook.transmissions == 1 && ook.lastFrequency == 433920000, "hub dio", "one transmission at 433.92");
    check(hub.poll() == 1 && collector.messages.size() == 1, "hub dio", "repeats filtered");
    check(remote.on(16) == kInvalidParameters && ook.transmissions == 1, "hub dio", "invalid unit not sent");
    if (!collector.messages.empty()) {
        const Message &m = collector.messages.back();
        check(m.protocol == ProtocolId::ChaconDio && m.address == 0xC33C12 && m.unit == 3 && m.command == Command::On,
              "hub dio", "content");
    }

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
    storage::RamFlash flash;
    storage::FlashSettings settings(flash);
    check(settings.load() == kSuccess, "hub somfy", "settings");
    devices::SomfyRemote gate(hub, 0x1A2B3C);
    const int sentBefore = ook.transmissions;
    check(gate.up() == kInvalidState && ook.transmissions == sentBefore, "hub somfy", "no settings: not sent");
    somfy.setSettings(settings);
    check(somfy.setNextRollingCode(0x1A2B3C, 100) == kSuccess, "hub somfy", "take over a remote");
    check(gate.up() == kSuccess && gate.down() == kSuccess, "hub somfy", "send");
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
    check(gate.toggle() == kSuccess, "hub somfy toggle", "send");
    collector.messages.clear();
    check(hub.poll() == 1 && !collector.messages.empty() && collector.messages[0].command == Command::Toggle &&
              collector.messages[0].rawCommand == 0xC && collector.messages[0].rollingCode == 102,
          "hub somfy toggle", "received as toggle");

    // Raw message (MQTT, console): same rolling code sequence as the remote helper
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

    // Sauter: device sends, listener and device state follow the original remote
    devices::SauterHeater heater(hub, 0x5AB507);
    devices::HeaterSettings heaterSettings;
    heaterSettings.mode = HeaterMode::Comfort;
    heaterSettings.temperature = 21.3f;
    check(heater.setState(heaterSettings) == kSuccess, "hub sauter", "send");
    check(fsk.packets.size() == 3, "hub sauter", "3 copies");
    collector.messages.clear();
    check(hub.poll() == 1, "hub sauter", "copies filtered");
    devices::HeaterSettings state;
    heater.getState(state);
    check(state.mode == HeaterMode::Comfort && state.temperature == 21.5f, "hub sauter", "state rounded to 0.5");

    Message fromRemote;
    fromRemote.protocol = ProtocolId::Sauter;
    fromRemote.address = 0x5AB507;
    fromRemote.command = Command::SetHeater;
    fromRemote.heaterMode = HeaterMode::Eco;
    fromRemote.setSetpoint(17.5f);
    fromRemote.setTemperature(20.25f);
    check(hub.send(fromRemote) == kSuccess, "hub sauter", "remote frame");
    hub.poll();
    heater.getState(state);
    float room = 0.0f;
    check(state.mode == HeaterMode::Eco && state.temperature == 17.5f, "hub sauter", "state from remote");
    check(heater.getRoomTemperature(room) == kSuccess && room == 20.25f, "hub sauter", "room temperature");

    // A destroyed device stops listening (no dangling pointer in the hub)
    {
        devices::SauterHeater second(hub, 0x123456);
        check(second.listening(), "hub listeners", "registered");
    }
    Collector removed;
    check(hub.addListener(removed) == kSuccess, "hub listeners", "add");
    hub.removeListener(removed);
    fromRemote.address = 0x123456;
    check(hub.send(fromRemote) == kSuccess && hub.poll() == 1 && removed.messages.empty(), "hub listeners",
          "removed listener not called");

    // Unknown protocol
    Message seamaid;
    seamaid.protocol = ProtocolId::Seamaid;
    seamaid.command = Command::On;
    check(hub.send(seamaid) == kNotSupported, "hub send", "unregistered protocol");

    // Receive-only protocol
    Message sensor;
    sensor.protocol = ProtocolId::Rs8706w;
    check(hub.send(sensor) == kNotSupported, "hub send", "rs8706w not registered");
}

}  // namespace test
