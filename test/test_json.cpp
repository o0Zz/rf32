// fromJson: MQTT commands into Message, and toJson -> fromJson round trips.

#include <string.h>

#include "rf32/core/message.h"
#include "rf32/protocols/pt2262.h"
#include "test_common.h"

using namespace rf32;

namespace test {

namespace {

void roundTrip(const char *name, const Message &original) {
    char json[256];
    toJson(original, json, sizeof(json));
    Message parsed;
    const Result ret = fromJson(json, parsed);
    parsed.fields &= ~field::kRssi;  // Not part of a command
    Message expected = original;
    expected.fields &= ~field::kRssi;
    check(ret == kSuccess && sameContent(parsed, expected), name, json);
}

}  // namespace

void runJsonTests() {
    Message m;
    check(fromJson("{\"protocol\":\"somfy_rts\",\"address\":\"0x1A2B3C\",\"command\":\"toggle\"}", m) == kSuccess &&
              m.protocol == ProtocolId::SomfyRts && m.address == 0x1A2B3C && m.command == Command::Toggle &&
              m.rollingCode == 0,
          "json in", "somfy toggle");
    check(fromJson(" { \"protocol\" : \"chacon_dio\", \"address\": 12794898, \"unit\": 3, \"command\": \"on\" } ", m) ==
                  kSuccess &&
              m.protocol == ProtocolId::ChaconDio && m.address == 0xC33C12 && m.unit == 3 && m.command == Command::On,
          "json in", "dio, decimal address, spaces");
    check(fromJson("{\"protocol\":\"sauter\",\"address\":\"0x5AB507\",\"mode\":\"comfort\",\"setpoint\":21.5}", m) ==
                  kSuccess &&
              m.command == Command::SetHeater && m.heaterMode == HeaterMode::Comfort && m.has(field::kSetpoint) &&
              m.setpoint == 21.5f,
          "json in", "sauter mode implies set_heater");
    check(fromJson("{\"protocol\":\"seamaid\",\"raw\":33,\"repeat\":2,\"extra\":[1]}", m) == kInvalidData,
          "json in", "arrays are not supported");
    check(fromJson("{\"protocol\":\"seamaid\",\"raw\":33,\"repeat\":2,\"note\":\"x\"}", m) == kSuccess &&
              m.command == Command::Raw && m.rawCommand == 33 && m.repeat == 2,
          "json in", "raw implies Raw, unknown key ignored");

    check(fromJson("{\"address\":\"0x1\"}", m) == kInvalidData, "json in", "protocol required");
    check(fromJson("{\"protocol\":\"nexa\"}", m) == kInvalidData, "json in", "unknown protocol");
    check(fromJson("{\"protocol\":\"somfy_rts\",\"command\":\"jump\"}", m) == kInvalidData, "json in",
          "unknown command");
    check(fromJson("{\"protocol\":\"somfy_rts\",\"unit\":300}", m) == kInvalidData, "json in", "unit out of range");
    check(fromJson("{\"protocol\":\"somfy_rts\",\"address\":\"zz\"}", m) == kInvalidData, "json in", "bad address");
    check(fromJson("{\"protocol\":\"somfy_rts\"", m) == kInvalidData, "json in", "truncated");
    check(fromJson("{\"protocol\":\"somfy_rts\"} x", m) == kInvalidData, "json in", "trailing text");
    check(fromJson("", m) == kInvalidData, "json in", "empty");

    Message somfy;
    somfy.protocol = ProtocolId::SomfyRts;
    somfy.address = 0x1A2B3C;
    somfy.command = Command::Up;
    somfy.rawCommand = 2;
    somfy.setRollingCode(42);
    roundTrip("json round trip somfy", somfy);

    Message dio;
    dio.protocol = ProtocolId::ChaconDio;
    dio.address = 0x3FFFFFF;
    dio.unit = 15;
    dio.command = Command::Off;
    dio.setGroup(true);
    roundTrip("json round trip dio", dio);

    Message sauter;
    sauter.protocol = ProtocolId::Sauter;
    sauter.address = 0x5AB507;
    sauter.command = Command::SetHeater;
    sauter.heaterMode = HeaterMode::Eco;
    sauter.setSetpoint(17.5f);
    sauter.setTemperature(-3.5f);
    sauter.setRssi(-70);
    roundTrip("json round trip sauter", sauter);

    Message sensor;
    sensor.protocol = ProtocolId::DigooR8h;
    sensor.address = 0x5A;
    sensor.unit = 2;
    sensor.setTemperature(21.4f);
    sensor.setHumidity(55.0f);
    sensor.setBatteryLow(true);
    roundTrip("json round trip digoo", sensor);

    const Message code = protocols::Pt2262::message(0xABCDE2, 420);
    roundTrip("json round trip pt2262", code);
    char json[256];
    toJson(code, json, sizeof(json));
    check(fromJson(json, m) == kSuccess && m.has(field::kPulse) && m.pulseUs == 420, "json pt2262", json);
}

}  // namespace test
