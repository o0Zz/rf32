#include "rf32/protocols/seamaid.h"

// Timings from ozHardware drv_light_seamaid (tested with the pool light):
//   header  high 2900, low 9400
//   bit 1   high 1250, low 250
//   bit 0   high 250,  low 1250      24 bits MSB first: address (16) then command (8)
//   end     high 1250, low 1250, then 2 ms low before the next copy

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kHeaderHigh = 2900;
constexpr uint32_t kHeaderLow = 9400;
constexpr uint32_t kLong = 1250;
constexpr uint32_t kShort = 250;
constexpr uint32_t kCopyGap = 2000;
constexpr uint8_t kBits = 24;

bool isHeaderHigh(uint32_t us) { return within(us, 2200, 3600); }
bool isHeaderLow(uint32_t us) { return within(us, 7500, 11500); }
bool isBitPart(uint32_t us) { return within(us, 80, 1800); }
bool isBitPeriod(uint32_t us) { return within(us, 1150, 2100); }  // high + low, nominal 1500

}  // namespace

constexpr uint16_t Seamaid::kDefaultAddress;
constexpr uint8_t Seamaid::kDefaultRepeat;

uint8_t Seamaid::codeFor(const Message &message) {
    switch (message.command) {
        case Command::On:  return static_cast<uint8_t>(SeamaidCode::On);
        case Command::Off: return static_cast<uint8_t>(SeamaidCode::Off);
        case Command::Raw: return message.rawCommand;
        default:           return 0;
    }
}

void Seamaid::reset() {
    state_ = State::WaitHeader;
    count_ = 0;
    bits_ = 0;
}

bool Seamaid::decode(const Pulse &pulse, Message &message) {
    const uint32_t us = pulse.durationUs;

    if (pulse.level && isHeaderHigh(us) && state_ != State::BitLow) {
        reset();
        state_ = State::HeaderLow;
        return false;
    }

    switch (state_) {
        case State::WaitHeader:
            return false;

        case State::HeaderLow:
            if (!pulse.level && isHeaderLow(us)) {
                state_ = State::BitHigh;
            } else {
                reset();
            }
            return false;

        case State::BitHigh:
            if (pulse.level && isBitPart(us)) {
                highUs_ = us;
                state_ = State::BitLow;
            } else {
                reset();
            }
            return false;

        case State::BitLow: {
            const bool lastBit = count_ == kBits - 1;
            // The low of the last bit may merge with the end pulse gap: only check the high part then.
            if (pulse.level || (!lastBit && !isBitPeriod(highUs_ + us)) || us < 80) {
                reset();
                if (pulse.level && isHeaderHigh(us)) {
                    state_ = State::HeaderLow;
                }
                return false;
            }
            const bool bit = lastBit ? highUs_ > 750 : highUs_ > us;
            bits_ = (bits_ << 1) | (bit ? 1u : 0u);
            ++count_;
            state_ = State::BitHigh;
            if (count_ < kBits) {
                return false;
            }
            message = Message();
            message.protocol = ProtocolId::Seamaid;
            message.address = (bits_ >> 8) & 0xFFFF;
            message.rawCommand = bits_ & 0xFF;
            if (message.rawCommand == static_cast<uint8_t>(SeamaidCode::On)) {
                message.command = Command::On;
            } else if (message.rawCommand == static_cast<uint8_t>(SeamaidCode::Off)) {
                message.command = Command::Off;
            } else {
                message.command = Command::Raw;
            }
            reset();
            return true;
        }
    }
    return false;
}

Result Seamaid::validate(const Message &message) const {
    if (message.address > 0xFFFF || codeFor(message) == 0) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void Seamaid::encode(const Message &message, PulseSink &sink) const {
    const uint8_t code = codeFor(message);
    const uint32_t bits = ((message.address & 0xFFFF) << 8) | code;
    const uint8_t repeat = message.repeat ? message.repeat : kDefaultRepeat;

    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kHeaderHigh);
        sink.pulse(false, kHeaderLow);
        for (int i = kBits - 1; i >= 0; --i) {
            const bool bit = (bits >> i) & 1u;
            sink.pulse(true, bit ? kLong : kShort);
            sink.pulse(false, bit ? kShort : kLong);
        }
        sink.pulse(true, kLong);
        sink.pulse(false, kLong + kCopyGap);
    }
}

}  // namespace protocols
}  // namespace rf32
