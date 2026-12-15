#include "rf32/protocols/chacon_dio.h"

// Timings from ozHardware drv_chacon_dio (tested with Chacon DIO plugs):
//   latch 1 : high 335, low 10700
//   latch 2 : high 335, low 2700
//   bit 0   : high 335, low 240        each data bit b is sent as b then !b
//   bit 1   : high 335, low 1300
//   end     : high 335, low 335
// Receive ranges are wide: the CC1101 OOK demodulator stretches or shortens pulses by ~100 us.

namespace rf32 {
namespace protocols {

namespace {

constexpr uint32_t kHigh = 335;
constexpr uint32_t kLatch1 = 10700;
constexpr uint32_t kLatch2 = 2700;
constexpr uint32_t kZero = 240;
constexpr uint32_t kOne = 1300;

constexpr uint8_t kPhysicalBits = 64;

bool isHigh(uint32_t us) { return within(us, 120, 650); }
bool isLatch2(uint32_t us) { return within(us, 2100, 3400); }
bool isZero(uint32_t us) { return within(us, 100, 650); }
bool isOne(uint32_t us) { return within(us, 850, 1900); }

void sendPhysical(PulseSink &sink, bool bit) {
    sink.pulse(true, kHigh);
    sink.pulse(false, bit ? kOne : kZero);
}

void sendBit(PulseSink &sink, bool bit) {
    sendPhysical(sink, bit);
    sendPhysical(sink, !bit);
}

}  // namespace

constexpr uint8_t ChaconDio::kDefaultRepeat;

void ChaconDio::reset() {
    state_ = State::WaitLatch;
    count_ = 0;
    bits_[0] = bits_[1] = 0;
}

bool ChaconDio::decode(const Pulse &pulse, Message &message) {
    if (!pulse.level && isLatch2(pulse.durationUs)) {
        reset();
        state_ = State::High;  // Frame starts after the second latch
        return false;
    }

    switch (state_) {
        case State::WaitLatch:
            return false;

        case State::High:
            if (!pulse.level && count_ == kPhysicalBits) {
                return finish(message);  // Any gap after the last bit ends the frame
            }
            if (!pulse.level || !isHigh(pulse.durationUs)) {
                reset();
                return false;
            }
            state_ = State::Low;
            return false;

        case State::Low: {
            if (pulse.level) {
                reset();
                return false;
            }
            bool bit;
            if (isZero(pulse.durationUs)) {
                bit = false;
            } else if (isOne(pulse.durationUs)) {
                bit = true;
            } else if (count_ == kPhysicalBits) {
                return finish(message);  // Inter-frame gap after the end pulse
            } else {
                reset();
                return false;
            }
            if (count_ < kPhysicalBits) {
                if (bit) {
                    bits_[count_ / 32] |= UINT32_C(1) << (31 - (count_ % 32));
                }
                ++count_;
                state_ = State::High;
                return false;
            }
            // 65th physical bit = the end pulse
            return finish(message);
        }
    }
    return false;
}

bool ChaconDio::finish(Message &message) {
    uint32_t value = 0;
    for (uint8_t i = 0; i < 32; ++i) {
        const uint8_t a = 2 * i;
        const uint8_t b = a + 1;
        const bool first = (bits_[a / 32] >> (31 - (a % 32))) & 1u;
        const bool second = (bits_[b / 32] >> (31 - (b % 32))) & 1u;
        if (first == second) {
            reset();
            return false;  // Not a valid Manchester pair (dimmer frames land here)
        }
        value = (value << 1) | (first ? 1u : 0u);
    }
    reset();

    message = Message();
    message.protocol = ProtocolId::ChaconDio;
    message.address = value >> 6;
    message.group = (value >> 5) & 1u;
    const bool on = (value >> 4) & 1u;
    message.command = on ? Command::On : Command::Off;
    message.rawCommand = on ? 1 : 0;
    message.unit = value & 0x0F;
    return true;
}

Result ChaconDio::validate(const Message &message) const {
    if (message.address >= (UINT32_C(1) << 26) || message.unit > 15) {
        return kInvalidParameters;
    }
    if (message.command != Command::On && message.command != Command::Off) {
        return kInvalidParameters;
    }
    return kSuccess;
}

void ChaconDio::encode(const Message &message, PulseSink &sink) const {
    const uint8_t repeat = message.repeat ? message.repeat : kDefaultRepeat;
    for (uint8_t r = 0; r < repeat; ++r) {
        sink.pulse(true, kHigh);
        sink.pulse(false, kLatch1);
        sink.pulse(true, kHigh);
        sink.pulse(false, kLatch2);

        for (int i = 25; i >= 0; --i) {
            sendBit(sink, (message.address >> i) & 1u);
        }
        sendBit(sink, message.group);
        sendBit(sink, message.command == Command::On);
        for (int i = 3; i >= 0; --i) {
            sendBit(sink, (message.unit >> i) & 1u);
        }

        sink.pulse(true, kHigh);
        sink.pulse(false, kHigh);
    }
}

}  // namespace protocols
}  // namespace rf32
