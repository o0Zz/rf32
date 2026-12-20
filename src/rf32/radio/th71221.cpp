#include "rf32/radio/th71221.h"

#include "rf32/platform/system.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace radio {

namespace {

// Comparison frequencies of the datasheet ASK settings for an 8 MHz crystal (section 7.4:
// RR = 80, RT = 8): the loop filter is wider in transmit, to follow the PA on/off keying.
constexpr uint32_t kRxStepHz = 100000;
constexpr uint32_t kTxStepHz = 1000000;
constexpr uint32_t kToleranceHz = 10000;
constexpr uint32_t kLockTimeoutUs = 5000;  // Start-up from standby: 1.5 ms max in the datasheet

constexpr uint32_t kRMin = 4, kRMax = 1023;
constexpr uint32_t kNMin = 64, kNMax = 131071;

uint32_t distance(uint32_t a, uint32_t b) { return a > b ? a - b : b - a; }

}  // namespace

Result th71221Divider(uint32_t crystalHz, uint32_t targetHz, uint32_t preferredStepHz, uint32_t toleranceHz,
                      Th71221Divider &divider) {
    if (crystalHz == 0 || targetHz == 0) {
        return kInvalidParameters;
    }
    bool found = false;
    bool bestClose = false;
    uint32_t bestScore = 0;
    for (uint32_t r = kRMin; r <= kRMax; ++r) {
        const uint64_t n = (static_cast<uint64_t>(targetHz) * r + crystalHz / 2) / crystalHz;
        if (n < kNMin || n > kNMax) {
            continue;
        }
        const uint32_t frequency = static_cast<uint32_t>((static_cast<uint64_t>(crystalHz) * n + r / 2) / r);
        const uint32_t error = distance(frequency, targetHz);
        const bool close = error <= toleranceHz;
        const uint32_t score = close ? distance(crystalHz / r, preferredStepHz) : error;
        if (!found || (close && !bestClose) || (close == bestClose && score < bestScore)) {
            found = true;
            bestClose = close;
            bestScore = score;
            divider.r = static_cast<uint16_t>(r);
            divider.n = static_cast<uint32_t>(n);
            divider.frequencyHz = frequency;
        }
    }
    return found ? kSuccess : kInvalidParameters;
}

Result Th71221::words(Mode mode, uint32_t crystalHz, uint32_t frequencyHz, Words &words) {
    if (frequencyHz <= kIntermediateHz) {
        return kInvalidParameters;
    }
    Th71221Divider rx, tx;
    Result ret = th71221Divider(crystalHz, frequencyHz - kIntermediateHz, kRxStepHz, kToleranceHz, rx);
    if (ret == kSuccess) {
        ret = th71221Divider(crystalHz, frequencyHz, kTxStepHz, kToleranceHz, tx);
    }
    if (ret != kSuccess) {
        return ret;
    }

    // Datasheet ASK settings: charge pump 260 uA / VCO 300 uA in receive, 1300 / 900 uA in transmit.
    const bool txMode = mode == Mode::Transmit;
    const uint32_t cpcur = txMode ? 1 : 0;
    const uint32_t vcocur = txMode ? 3 : 0;
    const uint32_t band = frequencyHz > 500000000u ? 1 : 0;

    // A: IDLESEL 0, DTAPOL 0 (IN_DTA high = carrier), MODSEL 0 (ASK), LOCKMODE 0, PACTRL 0 (PA on
    // only when the PLL is locked), TXPOWER 11 (P4, maximum), bit 13 = 1, LNAGAIN 1 (high).
    words.a = (0ul << 22) | (cpcur << 18) | (3ul << 14) | (1ul << 13) | (1ul << 12) |
              (static_cast<uint32_t>(mode) << 10) | rx.r;
    // B: PKDET 0 (data slicer on RSSI), bit 20 = 1, DELPLL 1, LNAHYST 1, AFC 0, OA2 0,
    // ROMAX 525 uA, ROMIN 150 uA (defaults).
    words.b = (1ul << 22) | (1ul << 20) | (1ul << 19) | (1ul << 18) | (7ul << 13) | (2ul << 10) | tx.r;
    // C: LNACTRL 0 (gain from the GAIN_LNA pin), PFDPOL 0 (negative, internal varactor).
    words.c = (2ul << 22) | (vcocur << 18) | (band << 17) | rx.n;
    // D: MODCTRL 0 (modulation from the ASK/FSK pin), LDTM 16 clocks, ERTM 2 clocks.
    words.d = (3ul << 22) | (1ul << 19) | tx.n;
    return kSuccess;
}

Th71221::Th71221(OutputPin &sden, OutputPin &sclk, OutputPin &sdta, InputPin *lockDetect, uint32_t crystalHz)
    : sden_(sden), sclk_(sclk), sdta_(sdta), lockDetect_(lockDetect), crystalHz_(crystalHz) {}

Result Th71221::init() {
    Result ret = sden_.init(false);
    if (ret == kSuccess) {
        ret = sclk_.init(false);
    }
    if (ret == kSuccess) {
        ret = sdta_.init(false);
    }
    if (ret == kSuccess && lockDetect_) {
        ret = lockDetect_->init();
    }
    // The first SDEN edge of the first write switches the chip to the programmable mode.
    return ret == kSuccess ? standby() : ret;
}

void Th71221::uninit() {
    standby();
    sden_.uninit();
    sclk_.uninit();
    sdta_.uninit();
    if (lockDetect_) {
        lockDetect_->uninit();
    }
}

// 24 bits MSB first, sampled on the SCLK rising edge, latched on the SDEN rising edge.
// Timings are > 100 ns: 1 us steps are enough and do not depend on the CPU speed.
void Th71221::write(uint32_t word) {
    for (int8_t bit = 23; bit >= 0; --bit) {
        sdta_.write(((word >> bit) & 1u) != 0);
        time_delay_us(1);
        sclk_.write(true);
        time_delay_us(1);
        sclk_.write(false);
    }
    time_delay_us(1);
    sden_.write(true);
    time_delay_us(1);
    sden_.write(false);
}

Result Th71221::setMode(Mode mode, uint32_t frequencyHz) {
    Words w;
    const Result ret = words(mode, crystalHz_, frequencyHz, w);
    if (ret != kSuccess) {
        return ret;
    }
    frequencyHz_ = frequencyHz;
    write(w.b);
    write(w.c);
    write(w.d);
    write(w.a);  // Last: holds the operation mode

    if (mode != Mode::Receive && mode != Mode::Transmit) {
        return kSuccess;
    }
    if (!lockDetect_) {
        time_delay_us(kLockTimeoutUs);
        return kSuccess;
    }
    const uint32_t start = time_now_us();
    while (!lockDetect_->read()) {
        if (time_now_us() - start > kLockTimeoutUs) {
            return kTimeout;
        }
    }
    return kSuccess;
}

// --- Th71221PulseRadio ---

Result Th71221PulseRadio::init() {
    ready_ = false;
    Result ret = chip_.init();
    if (ret == kSuccess) {
        ret = io_.init();
    }
    if (ret == kSuccess) {
        ret = listen();
    }
    ready_ = ret == kSuccess;
    return ret;
}

void Th71221PulseRadio::uninit() {
    ready_ = false;
    io_.uninit();
    chip_.uninit();
}

Result Th71221PulseRadio::listen() {
    const Result ret = chip_.receive(rxFrequencyHz_);
    startCapture();
    return ret;
}

Result Th71221PulseRadio::transmit(const protocols::PulseProtocol &protocol, const Message &message) {
    if (!ready_) {
        return kInvalidState;
    }
    io_.setCapture(false);
    io_.setTx(false);
    Result ret = chip_.transmit(protocol.frequencyHz());
    if (ret == kSuccess) {
        play(protocol, message);
    } else {
        RF32_LOG_ERROR("%s: TH71221 PLL not locked (%d)", protocol.name(), ret);
    }
    const Result listenRet = listen();
    return ret != kSuccess ? ret : listenRet;
}

}  // namespace radio
}  // namespace rf32
