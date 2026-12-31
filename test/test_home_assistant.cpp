#include <deque>
#include <string>
#include <vector>

#include "rf32/bridge/home_assistant.h"
#include "rf32/core/settings.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/protocols/nexus.h"
#include "rf32/protocols/sauter.h"
#include "rf32/protocols/x10_security.h"
#include "ram_flash.h"
#include "test_common.h"

using namespace rf32;

namespace test {

namespace {

struct Published {
    std::string topic;
    std::string payload;
    bool retain;
};

struct Broker {
    std::vector<Published> messages;

    static void publish(const char *topic, const char *payload, bool retain, void *context) {
        static_cast<Broker *>(context)->messages.push_back({topic, payload, retain});
    }
    const Published *last(const std::string &topic) const {
        for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
            if (it->topic == topic) {
                return &*it;
            }
        }
        return nullptr;
    }
    bool has(const std::string &topic, const std::string &part) const {
        const Published *p = last(topic);
        return p && p->payload.find(part) != std::string::npos;
    }
};

// Records the pulse transmissions (messages), hears nothing.
class PulseRecorder : public radio::PulseRadio {
public:
    Result init() override { return kSuccess; }
    void uninit() override {}
    Result transmit(const protocols::PulseProtocol &, const Message &message) override {
        sent.push_back(message);
        return kSuccess;
    }
    bool readPulse(Pulse &) override { return false; }
    std::vector<Message> sent;
};

// Heater on the air: acknowledges each Sauter frame with the mode it carries.
class HeaterRadio : public radio::PacketRadio {
public:
    Result init(const protocols::PacketProtocol &) override { return kSuccess; }
    void uninit() override {}
    Result send(const uint8_t *data, size_t size) override {
        protocols::Sauter::Frame frame;
        if (protocols::Sauter::decodeFrame(data, size, frame) == kSuccess) {
            frames.push_back(frame);
            radio::Packet ack;
            protocols::Sauter::encodeAckFrame({frame.heater, static_cast<uint16_t>(frame.remoteId >> 8), frame.mode},
                                              ack.data);
            ack.length = protocols::Sauter::kAckFrameSize;
            ack.rssiDbm = -70;
            answers.push_back(ack);
        }
        return kSuccess;
    }
    Result receive(radio::Packet &packet) override {
        if (answers.empty()) {
            return kNoData;
        }
        packet = answers.front();
        answers.pop_front();
        return kSuccess;
    }
    std::deque<radio::Packet> answers;
    std::vector<protocols::Sauter::Frame> frames;
};

bool nameOf(const Message &device, char *name, size_t size, void *) {
    if (device.protocol == ProtocolId::Sauter && device.address == 0x4AB507) {
        snprintf(name, size, "Living \"room\"");
        return true;
    }
    return false;
}

}  // namespace

void runHomeAssistantTests() {
    RamFlash flash;
    FlashSettings settings(flash);
    settings.load();
    protocols::Sauter sauter(&settings);
    sauter.addRemote(0x4AB507, 0x0E16);
    protocols::ChaconDio dio;
    protocols::Nexus nexus;
    protocols::X10Security x10Security;
    PulseRecorder ook;
    HeaterRadio fsk;
    Hub hub;
    hub.add(sauter, fsk);
    hub.add(dio, ook);
    hub.add(nexus, ook);
    hub.add(x10Security, ook);
    check(hub.init() == kSuccess, "ha", "hub");

    Broker broker;
    bridge::HomeAssistant ha(hub, Broker::publish, &broker);
    ha.setTopics("rf32", "homeassistant");
    ha.setNames(nameOf);
    hub.addListener(ha);
    check(std::string(ha.commandFilter()) == "rf32/+/+/set", "ha", "command filter");

    // Gateway device on connection
    ha.connected();
    check(broker.has("homeassistant/binary_sensor/rf32_gateway/config", "\"state_topic\":\"rf32/status\""), "ha gateway",
          "connectivity entity");

    // Heater: a remote frame announces a climate with the name of the web page, escaped
    Message remote = protocols::Sauter::message(0x4AB507, HeaterMode::Comfort, 21.5f);
    remote.setTemperature(22.25f);
    ha.onMessage(remote);
    const std::string climateConfig = "homeassistant/climate/rf32_sauter_4AB507/config";
    check(broker.has(climateConfig, "\"mode_command_topic\":\"rf32/sauter_4AB507/mode/set\"") &&
              broker.has(climateConfig, "\"name\":\"Living \\\"room\\\"\"") &&
              broker.has(climateConfig, "\"min_temp\":12.0") && broker.has(climateConfig, "\"max_temp\":30.0") &&
              broker.has(climateConfig, "\"via_device\":\"rf32\"") && broker.last(climateConfig)->retain,
          "ha climate", "discovery");
    const std::string climateState = "rf32/sauter_4AB507/state";
    check(broker.has(climateState, "{\"mode\":\"heat\",\"preset\":\"comfort\",\"setpoint\":21.5,\"temperature\":22.3}"),
          "ha climate", "state from the remote");

    // Heater acknowledgement (unit 1): same device, mode confirmed, setpoint kept
    Message ack;
    ack.protocol = ProtocolId::Sauter;
    ack.address = 0x4AB507;
    ack.unit = protocols::Sauter::kUnitAck;
    ack.command = Command::SetHeater;
    ack.heaterMode = HeaterMode::Off;
    const size_t configs = broker.messages.size();
    ha.onMessage(ack);
    check(ha.deviceCount() == 1 && broker.messages.size() == configs + 1, "ha climate", "acknowledgement: state only");
    check(broker.has(climateState, "\"mode\":\"off\",\"preset\":\"none\",\"setpoint\":21.5"), "ha climate",
          "off confirmed");

    // Commands: heat sends the last preset with the setpoint and the room temperature, the heater confirms
    check(ha.command("rf32/sauter_4AB507/mode/set", "heat"), "ha climate", "heat accepted");
    hub.poll();
    check(fsk.frames.size() == 1 && fsk.frames.back().mode == HeaterMode::Comfort &&
              fsk.frames.back().temperature == 21.5f && fsk.frames.back().heater == 0x0E16,
          "ha climate", "heat sent as the remote");
    check(broker.has(climateState, "\"mode\":\"heat\",\"preset\":\"comfort\""), "ha climate", "heat confirmed");
    check(ha.command("rf32/sauter_4AB507/temperature/set", "23") && (hub.poll(), fsk.frames.size() == 2) &&
              fsk.frames.back().temperature == 23.0f && fsk.frames.back().mode == HeaterMode::Comfort,
          "ha climate", "setpoint sent");
    check(ha.command("rf32/sauter_4AB507/preset/set", "boost") && (hub.poll(), fsk.frames.back().mode == HeaterMode::Boost),
          "ha climate", "preset sent");
    check(broker.has(climateState, "\"preset\":\"boost\",\"setpoint\":23.0"), "ha climate", "boost state");
    check(ha.command("rf32/sauter_4AB507/mode/set", "off") && (hub.poll(), fsk.frames.back().mode == HeaterMode::Off),
          "ha climate", "off sent");
    check(ha.command("rf32/sauter_4AB507/temperature/set", "20") && (hub.poll(), fsk.frames.size() == 4) &&
              broker.has(climateState, "\"mode\":\"off\",\"preset\":\"none\",\"setpoint\":20.0"),
          "ha climate", "setpoint while off kept, not sent");
    check(!ha.command("rf32/sauter_4AB507/preset/set", "off") && !ha.command("rf32/sauter_4AB507/mode/set", "cool") &&
              !ha.command("rf32/sauter_999/mode/set", "heat") && !ha.command("other/sauter_4AB507/mode/set", "heat"),
          "ha climate", "invalid commands");

    // Switch: a real DIO remote press announces it, its state follows the remote
    Message press;
    press.protocol = ProtocolId::ChaconDio;
    press.address = 0xC33C12;
    press.unit = 3;
    press.command = Command::On;
    ha.onMessage(press);
    check(broker.has("homeassistant/switch/rf32_chacon_dio_C33C12_3/config",
                     "\"command_topic\":\"rf32/chacon_dio_C33C12_3/power/set\"") &&
              broker.has("homeassistant/switch/rf32_chacon_dio_C33C12_3/config", "\"name\":\"chacon_dio C33C12 3\""),
          "ha switch", "discovery");
    check(broker.last("rf32/chacon_dio_C33C12_3/state")->payload == "ON", "ha switch", "state from the remote");
    press.command = Command::Off;
    ha.onMessage(press);
    check(broker.last("rf32/chacon_dio_C33C12_3/state")->payload == "OFF", "ha switch", "off from the remote");
    check(ha.command("rf32/chacon_dio_C33C12_3/power/set", "ON") && (hub.poll(), ook.sent.size() == 1) &&
              ook.sent.back().command == Command::On && ook.sent.back().unit == 3 &&
              broker.last("rf32/chacon_dio_C33C12_3/state")->payload == "ON",
          "ha switch", "command sent, state assumed");
    press.setGroup(true);
    press.unit = 0;
    const size_t devices = ha.deviceCount();
    ha.onMessage(press);
    check(ha.deviceCount() == devices, "ha switch", "group command not a device");

    // Sensor: one entity per value, added when a value first appears
    Message reading;
    reading.protocol = ProtocolId::Nexus;
    reading.address = 0x5A;
    reading.unit = 1;
    reading.setTemperature(-3.5f);
    reading.setRssi(-80);
    ha.onMessage(reading);
    check(broker.has("homeassistant/sensor/rf32_nexus_5A_1_temperature/config", "\"device_class\":\"temperature\"") &&
              broker.has("homeassistant/sensor/rf32_nexus_5A_1_rssi/config", "\"enabled_by_default\":false") &&
              !broker.last("homeassistant/sensor/rf32_nexus_5A_1_humidity/config"),
          "ha sensor", "temperature and signal");
    check(broker.last("rf32/nexus_5A_1/state")->payload == "{\"rssi\":-80,\"temperature\":-3.5}", "ha sensor", "state");
    reading.setHumidity(61.0f);
    reading.setBatteryLow(true);
    ha.onMessage(reading);
    check(broker.has("homeassistant/sensor/rf32_nexus_5A_1_humidity/config", "\"unit_of_measurement\":\"%\"") &&
              broker.has("homeassistant/binary_sensor/rf32_nexus_5A_1_battery_low/config", "\"device_class\":\"battery\"") &&
              broker.has("rf32/nexus_5A_1/state", "\"humidity\":61,\"battery_low\":true"),
          "ha sensor", "humidity and battery added");
    check(!ha.command("rf32/nexus_5A_1/power/set", "ON"), "ha sensor", "no command");
    // The other values (generic fields, whatever the protocol)
    Message meter;
    meter.protocol = ProtocolId::Nexus;
    meter.address = 0x77;
    meter.setPressure(1009);
    meter.setUv(6);
    meter.setPower(2576);
    meter.setEnergy(12.5f);
    meter.setTemperature2(81.0f);
    ha.onMessage(meter);
    check(broker.has("homeassistant/sensor/rf32_nexus_77_pressure/config", "\"device_class\":\"atmospheric_pressure\"") &&
              broker.has("homeassistant/sensor/rf32_nexus_77_uv/config", "\"name\":\"UV index\"") &&
              broker.has("homeassistant/sensor/rf32_nexus_77_power/config", "\"device_class\":\"power\"") &&
              broker.has("homeassistant/sensor/rf32_nexus_77_energy/config", "\"state_class\":\"total_increasing\"") &&
              broker.has("homeassistant/sensor/rf32_nexus_77_temperature_2/config", "\"name\":\"Temperature 2\"") &&
              broker.has("rf32/nexus_77/state",
                         "\"temperature_2\":81.0,\"pressure\":1009.0,\"uv\":6.0,\"power\":2576.0,\"energy\":12.5"),
          "ha sensor", "pressure, UV, power, energy, second temperature");

    // On / Off of a receive-only protocol (door sensor): a binary sensor, no command
    Message door;
    door.protocol = ProtocolId::X10Security;
    door.address = 0xF58E;
    door.command = Command::On;
    door.rawCommand = 0x04;
    door.setBatteryLow(false);
    ha.onMessage(door);
    check(broker.has("homeassistant/binary_sensor/rf32_x10_security_F58E_0/config", "\"payload_on\":\"ON\"") &&
              !broker.has("homeassistant/binary_sensor/rf32_x10_security_F58E_0/config", "command_topic") &&
              broker.last("rf32/x10_security_F58E_0/state")->payload == "ON",
          "ha binary sensor", "door open");
    door.command = Command::Off;
    ha.onMessage(door);
    check(broker.last("rf32/x10_security_F58E_0/state")->payload == "OFF", "ha binary sensor", "door closed");
    check(!ha.command("rf32/x10_security_F58E_0/power/set", "ON"), "ha binary sensor", "no command");
    door.command = Command::Raw;  // Remote event: no entity
    door.address = 0x1234;
    const size_t withDoor = ha.deviceCount();
    ha.onMessage(door);
    check(ha.deviceCount() == withDoor, "ha binary sensor", "remote event not a device");

    // A heater remote the gateway cannot send as (not learned) is not announced
    const size_t known = ha.deviceCount();
    ha.onMessage(protocols::Sauter::message(0x777777, HeaterMode::Eco, 18.0f));
    check(ha.deviceCount() == known, "ha climate", "remote not learned ignored");

    // Protocols not registered are ignored
    Message other;
    other.protocol = ProtocolId::Oregon;
    other.setTemperature(20.0f);
    const size_t before = ha.deviceCount();
    ha.onMessage(other);
    check(ha.deviceCount() == before, "ha", "protocol not enabled ignored");

    // A learned remote announced before any frame, then forgotten
    sauter.addRemote(0x123456, 0x0E17);
    ha.announce(protocols::Sauter::message(0x123456, HeaterMode::Off));
    check(broker.has("homeassistant/climate/rf32_sauter_123456/config", "\"name\":\"sauter 123456\"") &&
              broker.has("rf32/sauter_123456/state", "\"mode\":\"off\",\"preset\":\"none\",\"setpoint\":19.0"),
          "ha climate", "learned remote announced");
    const size_t count = ha.deviceCount();
    ha.forget(protocols::Sauter::message(0x123456, HeaterMode::Off));
    check(ha.deviceCount() == count - 1 && broker.last("homeassistant/climate/rf32_sauter_123456/config")->payload.empty(),
          "ha climate", "forgotten");

    // Reconnection: every device announced again
    broker.messages.clear();
    ha.connected();
    check(broker.last(climateConfig) && broker.last("homeassistant/switch/rf32_chacon_dio_C33C12_3/config") &&
              broker.last("homeassistant/sensor/rf32_nexus_5A_1_humidity/config") && broker.last(climateState),
          "ha", "announced again on connection");
}

}  // namespace test
