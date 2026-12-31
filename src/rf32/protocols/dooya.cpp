#include "rf32/protocols/dooya.h"

// Written from ESPHome remote_base dooya_protocol (timings, layout, bit polarity since its fix),
// the rtl_433 dooya_curtain.conf decoder and the DC1602 captures of rtl_433 issue 1545 (channel 0 =
// all, 0x11 / 0x1E, 0x33 / 0x3C, 0x55), RFLink Plugin_083 (program 0xCC).

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kSyncUs = 4900;
constexpr uint32_t kSyncGapUs = 1500;
constexpr uint32_t kShortUs = 360;
constexpr uint32_t kLongUs = 740;
constexpr uint32_t kGapUs = 9000;

constexpr uint8_t kUp = 0x11;
constexpr uint8_t kUpRelease = 0x1E;
constexpr uint8_t kDown = 0x33;
constexpr uint8_t kDownRelease = 0x3C;
constexpr uint8_t kStop = 0x55;
constexpr uint8_t kProgram = 0xCC;

bool checkValid(uint8_t code) {
    const uint8_t button = code >> 4;
    const uint8_t check = code & 0x0F;
    return check == button || check == (~button & 0x0F);
}

}  // namespace

Message Dooya::message(uint32_t address, uint8_t unit, Command command) {
    Message message;
    message.protocol = ProtocolId::Dooya;
    message.address = address;
    message.unit = unit;
    message.command = command;
    if (unit == 0) {
        message.setGroup(true);
    }
    return message;
}

void Dooya::reset() {
    sync_ = false;
    active_ = false;
    count_ = 0;
    bits_ = 0;
}

bool Dooya::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        if (within(us, 4000, 5800)) {
            reset();
            sync_ = true;
            return false;
        }
        if (!active_) {
            sync_ = false;
            return false;
        }
        if (within(us, 150, 539)) {
            bits_ <<= 1;
        } else if (within(us, 540, 1000)) {
            bits_ = bits_ << 1 | 1u;
        } else {
            reset();
            return false;
        }
        if (++count_ < kBits) {
            return false;
        }
        const bool reported = finish(message);  // No pulse after the last bit
        reset();
        return reported;
    }
    if (sync_) {
        sync_ = false;
        active_ = within(us, 1200, 2000);
        return false;
    }
    if (active_ && !within(us, 200, 1100)) {
        reset();
    }
    return false;
}

bool Dooya::finish(Message &message) {
    const uint64_t v = bits_;
    const uint8_t code = static_cast<uint8_t>(v);
    if (!checkValid(code)) {
        return false;
    }
    if (!havePrevious_ || previous_ != v) {
        previous_ = v;
        havePrevious_ = true;
        return false;
    }
    havePrevious_ = false;  // The next copy starts a new pair
    Command command = Command::Raw;
    switch (code) {
        case kUp:
        case kUpRelease:
            command = Command::Up;
            break;
        case kDown:
        case kDownRelease:
            command = Command::Down;
            break;
        case kStop:
            command = Command::Stop;
            break;
        case kProgram:
            command = Command::Prog;
            break;
        default:
            break;
    }
    message = Dooya::message(static_cast<uint32_t>(v >> 12) & 0xFFFFFFF, static_cast<uint8_t>((v >> 8) & 0x0F),
                             command);
    if (command == Command::Raw) {
        message.rawCommand = code;
    }
    return true;
}

Result Dooya::validate(const Message &message) const {
    const bool group = message.has(field::kGroup) && message.group;
    const bool known = message.command == Command::Up || message.command == Command::Down ||
                       message.command == Command::Stop || message.command == Command::Prog;
    if (message.address > 0xFFFFFFF || (!known && message.command != Command::Raw) ||
        (message.command == Command::Raw && !checkValid(message.rawCommand)) ||
        (!group && (message.unit < 1 || message.unit > 15)) || (group && message.unit != 0)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Dooya::encode(const Message &message, PulseSink &sink) const {
    uint8_t code = message.rawCommand;
    switch (message.command) {
        case Command::Up:
            code = kUp;
            break;
        case Command::Down:
            code = kDown;
            break;
        case Command::Stop:
            code = kStop;
            break;
        case Command::Prog:
            code = kProgram;
            break;
        default:
            break;
    }
    const uint64_t v = static_cast<uint64_t>(message.address & 0xFFFFFFF) << 12 |
                       static_cast<uint64_t>(message.unit & 0x0F) << 8 | code;
    const uint8_t repeat = repeatCount(message);
    sink.pulse(false, kGapUs);
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kSyncUs);
        sink.pulse(false, kSyncGapUs);
        for (int i = kBits - 1; i >= 0; --i) {
            const bool bit = (v >> i) & 1u;
            sink.pulse(true, bit ? kLongUs : kShortUs);
            sink.pulse(false, i == 0 ? kGapUs : (bit ? kShortUs + 20 : kLongUs + 20));
        }
    }
}

}  // namespace protocols
}  // namespace rf32
