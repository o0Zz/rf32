#include "rf32/protocols/lightwave_rf.h"

#include <string.h>

// Bit timings, nibble table, message layout and the meaning of command / parameter from the
// "LightwaveRF 433MHz Protocol Notes" (R. Tidey, after GeekGrandad, Benjie and SoMakeIt).
//   Off  parameter 0..127 off, 128..159 level 0..31, 160..191 dim down, 192..255 all off
//   On   parameter 0..31 on, 128..159 level 0..31 (also 32..127), 160..191 dim up
//   Mood (command 2, device 15) parameter 129 + n starts mood n

namespace rf32 {
namespace protocols {

namespace {

constexpr uint8_t kTable[16] = {0xF6, 0xEE, 0xED, 0xEB, 0xDE, 0xDD, 0xDB, 0xBE,
                                0xBD, 0xBB, 0xB7, 0x7E, 0x7D, 0x7B, 0x77, 0x6F};
constexpr uint32_t kHighUs = 280;
constexpr uint32_t kLowUs = 280;
constexpr uint32_t kZeroUs = 990;
constexpr uint32_t kGapUs = 10250;
constexpr uint32_t kSilenceUs = 4000;

// Parameter and command of a message, false when it cannot be sent
bool encodeCommand(const Message &message, uint8_t &parameter, uint8_t &command, uint8_t &device) {
    const bool group = message.has(field::kGroup) && message.group;
    device = static_cast<uint8_t>(message.unit - 1);
    switch (message.command) {
        case Command::On:
            parameter = 0;
            command = 1;
            return !group;
        case Command::Off:
            parameter = group ? 192 : 64;
            command = 0;
            device = group ? 0 : device;
            return true;
        case Command::Raw:
            if (message.rawCommand >= LightwaveRf::kLevel && message.rawCommand < LightwaveRf::kLevel + 32) {
                parameter = message.rawCommand;  // 128 + level
                command = 1;
            } else if (message.rawCommand == LightwaveRf::kDimDown || message.rawCommand == LightwaveRf::kDimUp) {
                parameter = 160;
                command = message.rawCommand == LightwaveRf::kDimUp ? 1 : 0;
            } else if (message.rawCommand > LightwaveRf::kMood && message.rawCommand <= LightwaveRf::kMood + 62) {
                parameter = static_cast<uint8_t>(129 + message.rawCommand - LightwaveRf::kMood);
                command = 2;
                device = 15;
            } else {
                return false;
            }
            return true;
        default:
            return false;
    }
}

}  // namespace

constexpr uint8_t LightwaveRf::kLevel;
constexpr uint8_t LightwaveRf::kDimDown;
constexpr uint8_t LightwaveRf::kDimUp;
constexpr uint8_t LightwaveRf::kMood;

Message LightwaveRf::message(uint32_t address, uint8_t unit, bool on) {
    Message message;
    message.protocol = ProtocolId::LightwaveRf;
    message.address = address;
    message.unit = unit;
    message.command = on ? Command::On : Command::Off;
    return message;
}

Message LightwaveRf::level(uint32_t address, uint8_t unit, uint8_t value) {
    Message message = LightwaveRf::message(address, unit, true);
    message.command = Command::Raw;
    message.rawCommand = static_cast<uint8_t>(kLevel + (value & 0x1F));
    return message;
}

void LightwaveRf::reset() {
    active_ = false;
    broken_ = false;
    count_ = 0;
    memset(bits_, 0, sizeof(bits_));
}

void LightwaveRf::addBit(bool bit) {
    if (count_ >= kBits) {
        broken_ = true;
        return;
    }
    if (bit) {
        bits_[count_ / 8] = static_cast<uint8_t>(bits_[count_ / 8] | (0x80u >> (count_ % 8)));
    }
    ++count_;
}

bool LightwaveRf::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;
    if (pulse.level) {
        if (within(us, 150, 500)) {
            active_ = true;
        } else {
            reset();
        }
        return false;
    }
    if (!active_ || broken_) {
        return false;
    }
    if (us >= kSilenceUs) {
        addBit(true);  // End bit
        const bool reported = !broken_ && count_ == kBits && finish(message);
        reset();
        return reported;
    }
    if (within(us, 150, 600)) {
        addBit(true);
    } else if (within(us, 900, 1700)) {
        addBit(true);
        addBit(false);
    } else {
        reset();
    }
    return false;
}

bool LightwaveRf::finish(Message &message) {
    const auto bit = [this](uint8_t i) { return (bits_[i / 8] >> (7 - i % 8)) & 1u; };
    if (!bit(0) || !bit(kBits - 1)) {
        return false;
    }
    for (uint8_t n = 0; n < 10; ++n) {
        const uint8_t first = static_cast<uint8_t>(1 + 9 * n);
        if (!bit(first)) {
            return false;
        }
        uint8_t byte = 0;
        for (uint8_t i = 1; i <= 8; ++i) {
            byte = static_cast<uint8_t>(byte << 1 | bit(static_cast<uint8_t>(first + i)));
        }
        uint8_t nibble = 0;
        while (nibble < 16 && kTable[nibble] != byte) {
            ++nibble;
        }
        if (nibble == 16) {
            return false;
        }
        nibbles_[n] = nibble;
    }
    if (!havePrevious_ || memcmp(previous_, nibbles_, sizeof(nibbles_)) != 0) {
        memcpy(previous_, nibbles_, sizeof(nibbles_));
        havePrevious_ = true;
        return false;
    }
    havePrevious_ = false;  // The next copy starts a new pair

    const uint8_t parameter = static_cast<uint8_t>(nibbles_[0] << 4 | nibbles_[1]);
    const uint8_t device = nibbles_[2];
    const uint8_t command = nibbles_[3];
    uint32_t address = 0;
    for (uint8_t n = 4; n < 10; ++n) {
        address = address << 4 | nibbles_[n];
    }
    message = LightwaveRf::message(address, static_cast<uint8_t>(device + 1), command == 1);
    if (command == 2) {
        if (parameter <= 129 || device != 15) {
            return false;  // Mood definition and the rest: not reported
        }
        message.command = Command::Raw;
        message.rawCommand = static_cast<uint8_t>(kMood + parameter - 129);
        return parameter - 129 <= 62;
    }
    if (command > 1) {
        return false;
    }
    const bool on = command == 1;
    if (parameter >= 192) {
        if (on) {
            return false;  // Set all to a level: not reported
        }
        message.unit = 0;
        message.setGroup(true);
    } else if (parameter >= 160) {
        message.command = Command::Raw;
        message.rawCommand = on ? kDimUp : kDimDown;
    } else if (parameter >= 128 || (on && parameter >= 32)) {
        message.command = Command::Raw;
        message.rawCommand = static_cast<uint8_t>(kLevel + (parameter & 0x1F));
    }
    return true;
}

Result LightwaveRf::validate(const Message &message) const {
    uint8_t parameter;
    uint8_t command;
    uint8_t device;
    const bool group = message.has(field::kGroup) && message.group;
    const bool mood = message.command == Command::Raw && message.rawCommand > kMood;
    if (message.address > 0xFFFFFF || (!group && !mood && (message.unit < 1 || message.unit > 16)) ||
        !encodeCommand(message, parameter, command, device)) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void LightwaveRf::encode(const Message &message, PulseSink &sink) const {
    uint8_t parameter = 0;
    uint8_t command = 0;
    uint8_t device = 0;
    encodeCommand(message, parameter, command, device);
    uint8_t nibbles[10] = {static_cast<uint8_t>(parameter >> 4), static_cast<uint8_t>(parameter & 0x0F),
                           static_cast<uint8_t>(device & 0x0F), command};
    for (uint8_t n = 0; n < 6; ++n) {
        nibbles[4 + n] = static_cast<uint8_t>((message.address >> (20 - 4 * n)) & 0x0F);
    }
    const auto one = [&sink](bool zeroFollows) {
        sink.pulse(true, kHighUs);
        sink.pulse(false, zeroFollows ? kLowUs + kZeroUs : kLowUs);
    };
    const uint8_t repeat = repeatCount(message);
    sink.pulse(false, kGapUs);
    for (uint8_t r = 0; r < repeat; ++r) {
        // Bits after the start bit: each nibble's 1 and byte, then the end 1. A 0 is the extra gap
        // of the 1 before it.
        bool bits[kBits];
        uint8_t count = 0;
        bits[count++] = true;
        for (uint8_t n = 0; n < 10; ++n) {
            bits[count++] = true;
            for (int i = 7; i >= 0; --i) {
                bits[count++] = (kTable[nibbles[n]] >> i) & 1u;
            }
        }
        bits[count++] = true;
        for (uint8_t i = 0; i < count; ++i) {
            if (!bits[i]) {
                continue;
            }
            if (i + 1 == count) {
                sink.pulse(true, kHighUs);
                sink.pulse(false, kGapUs);
            } else {
                one(!bits[i + 1]);
            }
        }
    }
}

}  // namespace protocols
}  // namespace rf32
