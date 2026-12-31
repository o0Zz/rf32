// Capabilities: every command a protocol lists passes its own validation at the range limits,
// and an address past the range fails. Sensors list no command.

#include "RF32.h"
#include "rf32/core/settings.h"
#include "ram_flash.h"
#include "test_common.h"

using namespace rf32;
using namespace rf32::protocols;

namespace test {

namespace {

Message sample(const Protocol &protocol, uint32_t address, uint8_t unit, Command command) {
    Message message;
    message.protocol = protocol.id();
    message.address = address;
    message.unit = unit;
    message.command = command;
    message.rawCommand = 1;
    message.heaterMode = HeaterMode::Comfort;
    message.setSetpoint(20.0f);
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
    // Sauter sends as a learned remote: the extreme addresses are learned first
    RamFlash flash;
    rf32::FlashSettings settings(flash);
    settings.load();
    Sauter sauter(&settings);
    sauter.addRemote(0, Sauter::kDefaultHeater);
    sauter.addRemote(0xFFFFFF, Sauter::kDefaultHeater);
    checkProtocol(sauter);
    checkProtocol(SomfyRts());
    checkProtocol(ChaconDio());
    checkProtocol(Seamaid());
    checkProtocol(Pt2262());
    checkProtocol(Arc());
    checkProtocol(HomeEasyEu());
    checkProtocol(X10());
    checkProtocol(ByronSx());
    checkProtocol(ElroAb400d());
    checkProtocol(Impuls());
    checkProtocol(ChaconEmw200());
    checkProtocol(RisingSun());
    checkProtocol(Energenie5());
    checkProtocol(Livolo());
    checkProtocol(SelectPlus());
    const Oregon oregon;
    const Nexus nexus;
    const Hideki hideki;
    const LaCrosseTx141 tx141;
    const X10Security x10Security;
    const Protocol *const sensors[] = {&oregon, &nexus, &hideki, &tx141, &x10Security};
    for (const Protocol *sensor : sensors) {
        check(sensor->capabilities().commands == 0, sensor->name(), "sensor: no command");
    }
}

}  // namespace test
