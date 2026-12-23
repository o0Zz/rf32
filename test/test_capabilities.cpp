// Capabilities: every command a protocol lists passes its own validation at the range limits,
// and an address past the range fails.

#include "RF32.h"
#include "test_common.h"

using namespace rf32;
using namespace rf32::protocols;

namespace test {

namespace {

Message sample(const Protocol &protocol, uint32_t address, uint8_t unit, Command command) {
    const Capabilities caps = protocol.capabilities();
    Message message;
    message.protocol = protocol.id();
    message.address = address;
    message.unit = unit;
    message.command = command;
    message.rawCommand = 1;
    message.heaterMode = HeaterMode::Comfort;
    if (caps.values & field::kTemperature) {
        message.setTemperature(20.5f);
    }
    if (caps.values & field::kHumidity) {
        message.setHumidity(50.0f);
    }
    if (caps.values & field::kSetpoint) {
        message.setSetpoint(20.0f);
    }
    return message;
}

Result valid(const PulseProtocol &protocol, const Message &message) {
    return protocol.validate(message);
}

Result valid(const PacketProtocol &protocol, const Message &message) {
    uint8_t buffer[radio::kMaxPacketSize];
    size_t size = 0;
    return protocol.encode(message, buffer, sizeof(buffer), size);
}

template <typename P>
void checkProtocol(const P &protocol) {
    const Capabilities caps = protocol.capabilities();
    const char *name = protocol.name();
    for (uint8_t c = 0; c <= static_cast<uint8_t>(Command::SetHeater); ++c) {
        const Command command = static_cast<Command>(c);
        // Raw codes are protocol specific (X10: bright / dim only): not checked here
        if (!(caps.commands & commandBit(command)) || command == Command::Raw) {
            continue;
        }
        check(valid(protocol, sample(protocol, caps.minAddress, caps.minUnit, command)) == kSuccess, name,
              commandName(command));
        check(valid(protocol, sample(protocol, caps.maxAddress, caps.maxUnit, command)) == kSuccess, name,
              commandName(command));
        if (caps.maxAddress < 0xFFFFFFFF) {
            check(valid(protocol, sample(protocol, caps.maxAddress + 1, caps.maxUnit, command)) != kSuccess, name,
                  "address past the range");
        }
    }
}

}  // namespace

void runCapabilityTests() {
    checkProtocol(Sauter());
    checkProtocol(SomfyRts());
    checkProtocol(ChaconDio());
    checkProtocol(Seamaid());
    checkProtocol(Nexus());
    checkProtocol(Rs8706w());
    checkProtocol(Pt2262());
    checkProtocol(Arc());
    checkProtocol(LaCrosseTx());
    checkProtocol(FineOffsetWh2());
    checkProtocol(HomeEasyEu());
    checkProtocol(X10());
    checkProtocol(ByronSx());
    checkProtocol(ElroAb400d());
    checkProtocol(Impuls());
    checkProtocol(ChaconEmw200());
    checkProtocol(RisingSun());
    checkProtocol(Energenie5());
    checkProtocol(Hideki());
    checkProtocol(LaCrosseTx141());
    checkProtocol(AmbientF007th());
    checkProtocol(Livolo());
    checkProtocol(SelectPlus());
    check(Oregon().capabilities().commands == 0, "oregon", "receive only");
}

}  // namespace test
