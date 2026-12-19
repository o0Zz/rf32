#include "rf32/protocols/somfy_rts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rf32/platform/system.h"

// Somfy RTS on air (symbol 1280 us, half symbol 640 us):
//   wake-up         high 9415, low 89565               first frame only
//   hardware sync   (high 2560, low 2560) x 2          x 7 in the repeat frames
//   software sync   high 4550, low 640
//   56 data bits    Manchester, MSB first: 1 = low then high, 0 = high then low (640 each)
//   gap             low 30415
//
// Frame (before obfuscation):
//   byte 0  0xA0 | (rolling code & 0x0F)  key
//   byte 1  button << 4 | checksum         checksum = XOR of all 14 nibbles, makes it 0
//   byte 2-3 rolling code, big endian
//   byte 4-6 address, big endian (as ESPSomfy-RTS and Somfy_Remote)
// Obfuscation: byte[i] ^= byte[i - 1] for i = 1..6, in that order.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kHalf = 640;
constexpr uint32_t kWakeUpHigh = 9415;
constexpr uint32_t kWakeUpLow = 89565;
constexpr uint32_t kHwSync = 2560;
constexpr uint32_t kSwSync = 4550;
constexpr uint32_t kGap = 30415;

constexpr uint8_t kBits = SomfyRts::kFrameSize * 8;

bool isHwSync(uint32_t us) { return within(us, 1900, 3200); }
bool isSwSync(uint32_t us) { return within(us, 3800, 5600); }
bool isHalf(uint32_t us) { return within(us, 350, 960); }
bool isFull(uint32_t us) { return within(us, 961, 1700); }

}  // namespace

constexpr uint8_t SomfyRts::kFrameSize;
constexpr uint8_t SomfyRts::kDefaultRepeat;

void SomfyRts::buildFrame(uint8_t button, uint16_t rollingCode, uint32_t address, uint8_t frame[kFrameSize]) {
    frame[0] = static_cast<uint8_t>(0xA0 | (rollingCode & 0x0F));
    frame[1] = static_cast<uint8_t>((button & 0x0F) << 4);
    frame[2] = static_cast<uint8_t>(rollingCode >> 8);
    frame[3] = static_cast<uint8_t>(rollingCode & 0xFF);
    frame[4] = static_cast<uint8_t>((address >> 16) & 0xFF);
    frame[5] = static_cast<uint8_t>((address >> 8) & 0xFF);
    frame[6] = static_cast<uint8_t>(address & 0xFF);

    uint8_t checksum = 0;
    for (uint8_t i = 0; i < kFrameSize; ++i) {
        checksum ^= frame[i] ^ (frame[i] >> 4);
    }
    frame[1] |= checksum & 0x0F;

    for (uint8_t i = 1; i < kFrameSize; ++i) {
        frame[i] ^= frame[i - 1];
    }
}

bool SomfyRts::parseFrame(const uint8_t frame[kFrameSize], uint8_t &button, uint16_t &rollingCode,
                          uint32_t &address) {
    uint8_t clear[kFrameSize];
    clear[0] = frame[0];
    for (uint8_t i = 1; i < kFrameSize; ++i) {
        clear[i] = frame[i] ^ frame[i - 1];
    }

    uint8_t checksum = 0;
    for (uint8_t i = 0; i < kFrameSize; ++i) {
        checksum ^= clear[i] ^ (clear[i] >> 4);
    }
    if ((checksum & 0x0F) != 0 || (clear[0] & 0xF0) != 0xA0) {
        return false;
    }

    button = clear[1] >> 4;
    rollingCode = static_cast<uint16_t>((clear[2] << 8) | clear[3]);
    address = (static_cast<uint32_t>(clear[4]) << 16) | (static_cast<uint32_t>(clear[5]) << 8) | clear[6];
    return true;
}

namespace {
const CommandCode kButtons[] = {
    {Command::Up, static_cast<uint8_t>(SomfyButton::Up)},
    {Command::Down, static_cast<uint8_t>(SomfyButton::Down)},
    {Command::Stop, static_cast<uint8_t>(SomfyButton::My)},
    {Command::Prog, static_cast<uint8_t>(SomfyButton::Prog)},
    {Command::Toggle, static_cast<uint8_t>(SomfyButton::Toggle)},
};
}  // namespace

uint8_t SomfyRts::buttonFor(const Message &message) {
    return codeForCommand(kButtons, message, 0x0F);
}

void SomfyRts::reset() {
    state_ = State::WaitSync;
    syncCount_ = 0;
    skipLow_ = false;
    haveHalf_ = false;
    bitCount_ = 0;
    error_ = false;
    memset(frame_, 0, sizeof(frame_));
}

void SomfyRts::addHalf(bool level) {
    if (!haveHalf_) {
        firstHalf_ = level;
        haveHalf_ = true;
        return;
    }
    haveHalf_ = false;
    if (firstHalf_ == level || bitCount_ >= kBits) {
        error_ = true;
        return;
    }
    if (level) {  // low then high = 1
        frame_[bitCount_ / 8] |= static_cast<uint8_t>(0x80 >> (bitCount_ % 8));
    }
    ++bitCount_;
}

bool SomfyRts::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;

    switch (state_) {
        case State::WaitSync:
            if (pulse.level && isHwSync(us)) {
                state_ = State::SyncHigh;
            } else if (pulse.level && isSwSync(us) && syncCount_ > 0) {
                state_ = State::Data;
                skipLow_ = true;
                haveHalf_ = false;
                bitCount_ = 0;
                error_ = false;
                memset(frame_, 0, sizeof(frame_));
            } else if (!(pulse.level && within(us, 8000, 11000)) && !(!pulse.level && us > 60000)) {
                syncCount_ = 0;  // Anything but a wake-up pulse breaks the sync sequence
            }
            return false;

        case State::SyncHigh:
            if (!pulse.level && isHwSync(us)) {
                ++syncCount_;
                state_ = State::WaitSync;
            } else {
                reset();
            }
            return false;

        case State::Data: {
            uint8_t halves;
            if (isHalf(us)) {
                halves = 1;
            } else if (isFull(us)) {
                halves = 2;
            } else if (!pulse.level && us > 1700) {
                // Inter-frame gap: completes a last bit 0 (high then low)
                if (haveHalf_ && bitCount_ == kBits - 1) {
                    addHalf(false);
                }
                return finish(message);
            } else {
                reset();
                return false;
            }

            if (skipLow_) {
                skipLow_ = false;
                if (pulse.level) {
                    reset();
                    return false;
                }
                --halves;
            }
            while (halves-- > 0) {
                addHalf(pulse.level);
            }
            if (error_) {
                reset();
                return false;
            }
            if (bitCount_ == kBits && !haveHalf_) {
                return finish(message);
            }
            return false;
        }
    }
    return false;
}

bool SomfyRts::finish(Message &message) {
    const bool complete = bitCount_ == kBits && !error_;
    uint8_t frame[kFrameSize];
    memcpy(frame, frame_, sizeof(frame));
    reset();
    if (!complete) {
        return false;
    }

    uint8_t button = 0;
    uint16_t rollingCode = 0;
    uint32_t address = 0;
    if (!parseFrame(frame, button, rollingCode, address)) {
        return false;
    }

    message = Message();
    message.protocol = ProtocolId::SomfyRts;
    message.address = address;
    message.setRollingCode(rollingCode);
    message.rawCommand = button;
    message.command = commandForCode(kButtons, button);
    return true;
}

void SomfyRts::settingsKey(uint32_t address, char (&key)[12]) {
    snprintf(key, sizeof(key), "rts_%06lX", static_cast<unsigned long>(address & 0xFFFFFF));
}

Message SomfyRts::message(uint32_t address, SomfyButton button) {
    Message message;
    message.protocol = ProtocolId::SomfyRts;
    message.address = address & 0xFFFFFF;
    message.command = Command::Raw;
    message.rawCommand = static_cast<uint8_t>(button);
    return message;  // rollingCode 0: prepare() takes the next one
}

uint16_t SomfyRts::nextRollingCode(uint32_t address) const {
    if (!settings_) {
        return 1;
    }
    char key[12];
    settingsKey(address, key);
    return static_cast<uint16_t>(settings_->getInt32(key, 1));
}

Result SomfyRts::setNextRollingCode(uint32_t address, uint16_t code) {
    if (!settings_) {
        return kInvalidState;
    }
    char key[12];
    settingsKey(address, key);
    return settings_->setInt32(key, code);
}

namespace {

constexpr char kKeyPrefix[] = "rts_";
constexpr size_t kKeyPrefixLength = sizeof(kKeyPrefix) - 1;

// Address of a rolling code key ("rts_1A2B3C"), false for the other keys.
bool remoteAddress(const char *key, uint32_t &address) {
    if (strncmp(key, kKeyPrefix, kKeyPrefixLength) != 0 || strlen(key) != kKeyPrefixLength + 6) {
        return false;
    }
    address = 0;
    for (const char *c = key + kKeyPrefixLength; *c; ++c) {
        uint8_t digit;
        if (*c >= '0' && *c <= '9') {
            digit = static_cast<uint8_t>(*c - '0');
        } else if (*c >= 'A' && *c <= 'F') {
            digit = static_cast<uint8_t>(*c - 'A' + 10);
        } else {
            return false;
        }
        address = address << 4 | digit;
    }
    return true;
}

struct RemoteWalk {
    SomfyRts::RemoteVisitor visitor;
    void *context;
    size_t count;
};

// Up to kForgetBatch addresses collected per pass of forgetAll(): the settings are not changed
// while they are visited.
constexpr size_t kForgetBatch = 8;
struct ForgetBatch {
    uint32_t addresses[kForgetBatch];
    size_t count;
};

}  // namespace

size_t SomfyRts::forEachRemote(RemoteVisitor visitor, void *context) const {
    RemoteWalk walk{visitor, context, 0};
    if (settings_) {
        settings_->forEach(
            [](const char *key, const char *value, void *data) {
                RemoteWalk &walk = *static_cast<RemoteWalk *>(data);
                uint32_t address;
                if (remoteAddress(key, address)) {
                    ++walk.count;
                    if (walk.visitor) {
                        walk.visitor(address, static_cast<uint16_t>(strtol(value, nullptr, 10)), walk.context);
                    }
                }
            },
            &walk);
    }
    return walk.count;
}

Result SomfyRts::forget(uint32_t address) {
    if (!settings_) {
        return kInvalidState;
    }
    char key[12];
    settingsKey(address, key);
    const Result ret = settings_->remove(key);
    return ret == kNoData ? kSuccess : ret;
}

Result SomfyRts::forgetAll() {
    if (!settings_) {
        return kInvalidState;
    }
    while (true) {
        ForgetBatch batch{};
        forEachRemote(
            [](uint32_t address, uint16_t, void *data) {
                ForgetBatch &batch = *static_cast<ForgetBatch *>(data);
                if (batch.count < kForgetBatch) {
                    batch.addresses[batch.count++] = address;
                }
            },
            &batch);
        if (batch.count == 0) {
            return kSuccess;
        }
        for (size_t i = 0; i < batch.count; ++i) {
            const Result ret = forget(batch.addresses[i]);
            if (ret != kSuccess) {
                return ret;
            }
        }
    }
}

uint8_t SomfyRts::repeatForHoldMs(uint32_t holdMs) {
    // First frame: wake-up, 2 hardware syncs, software sync, data, gap. Then 7 hardware syncs.
    constexpr uint32_t kDataUs = kSwSync + kHalf + kBits * 2 * kHalf + kGap;
    constexpr uint32_t kFirstUs = kWakeUpHigh + kWakeUpLow + 2 * 2 * kHwSync + kDataUs;
    constexpr uint32_t kRepeatUs = 7 * 2 * kHwSync + kDataUs;
    const uint32_t holdUs = holdMs * 1000;
    uint32_t frames = 1;
    if (holdUs > kFirstUs) {
        frames += (holdUs - kFirstUs + kRepeatUs - 1) / kRepeatUs;
    }
    return static_cast<uint8_t>(frames > 255 ? 255 : frames);
}

Result SomfyRts::prepare(Message &message) {
    if (message.rollingCode != 0) {
        // Explicit code: the motor now expects the codes after it, keep the counter ahead
        if (settings_ && message.rollingCode >= nextRollingCode(message.address)) {
            return setNextRollingCode(message.address, static_cast<uint16_t>(message.rollingCode + 1));
        }
        return kSuccess;
    }
    if (!settings_) {
        RF32_LOG_ERROR("Somfy: no settings for the rolling code, give one to SomfyRts or set Message::rollingCode");
        return kInvalidState;
    }
    const uint16_t code = nextRollingCode(message.address);
    // Saved first: a reboot during the transmission must not reuse the code.
    const Result ret = setNextRollingCode(message.address, static_cast<uint16_t>(code + 1));
    if (ret != kSuccess) {
        RF32_LOG_ERROR("Somfy 0x%06lX: rolling code not saved (%d)", static_cast<unsigned long>(message.address), ret);
        return ret;
    }
    message.rollingCode = code;
    return kSuccess;
}

Result SomfyRts::validate(const Message &message) const {
    if (message.address > 0xFFFFFF || buttonFor(message) == 0) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void SomfyRts::encode(const Message &message, PulseSink &sink) const {
    uint8_t frame[kFrameSize];
    buildFrame(buttonFor(message), message.rollingCode, message.address, frame);

    const uint8_t repeat = repeatCount(message);
    for (uint8_t r = 0; r < repeat; ++r) {
        if (r == 0) {
            sink.pulse(true, kWakeUpHigh);
            sink.pulse(false, kWakeUpLow);
        }
        const uint8_t syncs = r == 0 ? 2 : 7;
        for (uint8_t s = 0; s < syncs; ++s) {
            sink.pulse(true, kHwSync);
            sink.pulse(false, kHwSync);
        }
        sink.pulse(true, kSwSync);
        sink.pulse(false, kHalf);

        for (uint8_t i = 0; i < kBits; ++i) {
            const bool bit = (frame[i / 8] >> (7 - (i % 8))) & 1u;
            sink.pulse(!bit, kHalf);
            sink.pulse(bit, kHalf);
        }
        sink.pulse(false, kGap);
    }
}

}  // namespace protocols
}  // namespace rf32
