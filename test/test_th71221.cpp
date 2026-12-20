// TH71221: PLL dividers, control words, and the 3-wire bus against a fake chip.

#include <vector>

#include "rf32/radio/th71221.h"
#include "test_common.h"

using namespace rf32;
using radio::Th71221;
using radio::Th71221Divider;

namespace test {

namespace {

// Shift register of the chip: samples SDTA on SCLK rising edges, latches on SDEN rising edges.
struct FakeBus {
    bool sdta{false};
    uint32_t shift{0};
    std::vector<uint32_t> latched;
    bool locked{true};
    int released{0};
};

class FakeSden : public OutputPin {
public:
    explicit FakeSden(FakeBus &bus) : bus_(bus) {}
    Result init(bool level) override { level_ = level; return kSuccess; }
    void uninit() override { ++bus_.released; }
    void write(bool level) override {
        if (level && !level_) {
            bus_.latched.push_back(bus_.shift & 0xFFFFFF);
        }
        level_ = level;
    }

private:
    FakeBus &bus_;
    bool level_{false};
};

class FakeSclk : public OutputPin {
public:
    explicit FakeSclk(FakeBus &bus) : bus_(bus) {}
    Result init(bool level) override { level_ = level; return kSuccess; }
    void uninit() override { ++bus_.released; }
    void write(bool level) override {
        if (level && !level_) {
            bus_.shift = (bus_.shift << 1) | (bus_.sdta ? 1 : 0);
        }
        level_ = level;
    }

private:
    FakeBus &bus_;
    bool level_{false};
};

class FakeSdta : public OutputPin {
public:
    explicit FakeSdta(FakeBus &bus) : bus_(bus) {}
    Result init(bool level) override { bus_.sdta = level; return kSuccess; }
    void uninit() override { ++bus_.released; }
    void write(bool level) override { bus_.sdta = level; }

private:
    FakeBus &bus_;
};

class FakeLock : public InputPin {
public:
    explicit FakeLock(FakeBus &bus) : bus_(bus) {}
    Result init() override { return kSuccess; }
    void uninit() override { ++bus_.released; }
    bool read() const override { return bus_.locked; }

private:
    FakeBus &bus_;
};

void testDividers() {
    Th71221Divider d;

    // Datasheet ASK settings, 8 MHz crystal, 434.00 MHz (section 7.4): RR 80, NR 4233, RT 8, NT 434.
    check(radio::th71221Divider(8000000, 434000000 - Th71221::kIntermediateHz, 100000, 10000, d) == kSuccess &&
              d.r == 80 && d.n == 4233,
          "th71221 rx 434", "RR 80 NR 4233");
    check(radio::th71221Divider(8000000, 434000000, 1000000, 10000, d) == kSuccess && d.r == 8 && d.n == 434,
          "th71221 tx 434", "RT 8 NT 434");

    // Default 433.92 MHz settings with the 7.1505 MHz crystal (section 5.1.1): R 32, NR 1894, NT 1942
    // (the transmit one is 26 kHz off).
    const uint32_t step = 7150500 / 32;
    check(radio::th71221Divider(7150500, 433920000 - Th71221::kIntermediateHz, step, 10000, d) == kSuccess &&
              d.r == 32 && d.n == 1894,
          "th71221 rx default", "R 32 N 1894");
    check(radio::th71221Divider(7150500, 433920000, step, 30000, d) == kSuccess && d.r == 32 && d.n == 1942,
          "th71221 tx default", "R 32 N 1942");

    // 433.92 MHz with the 8 MHz crystal: 1 MHz steps cannot reach it, the exact setting is kept.
    check(radio::th71221Divider(8000000, 433920000, 1000000, 10000, d) == kSuccess && d.frequencyHz == 433920000,
          "th71221 tx 433.92", "exact frequency");
    check(radio::th71221Divider(8000000, 433920000 - Th71221::kIntermediateHz, 100000, 10000, d) == kSuccess &&
              d.frequencyHz >= 423210000 && d.frequencyHz <= 423230000 && d.r >= 70 && d.r <= 90,
          "th71221 rx 433.92", "within 10 kHz, step near 100 kHz");

    check(radio::th71221Divider(8000000, 0, 100000, 10000, d) != kSuccess, "th71221 divider", "rejects 0 Hz");
}

void testWords() {
    Th71221::Words w;
    check(Th71221::words(Th71221::Mode::Receive, 8000000, 434000000, w) == kSuccess, "th71221 words", "rx");
    check(w.a == 0x00F450, "th71221 word A rx", "OPMODE receive, RR 80, P4, high LNA gain");
    check(w.b == 0x5CE808, "th71221 word B", "defaults, RT 8");
    check(w.c == 0x801089, "th71221 word C rx", "VCO 300 uA, band < 500 MHz, NR 4233");
    check(w.d == 0xC801B2, "th71221 word D", "LDTM 16 clocks, NT 434");

    check(Th71221::words(Th71221::Mode::Transmit, 8000000, 434000000, w) == kSuccess, "th71221 words", "tx");
    check(w.a == 0x04F850, "th71221 word A tx", "OPMODE transmit, charge pump 1300 uA");
    check(w.c == 0x8C1089, "th71221 word C tx", "VCO 900 uA");

    check(Th71221::words(Th71221::Mode::Receive, 8000000, 868300000, w) == kSuccess && ((w.c >> 17) & 1) == 1,
          "th71221 word C 868", "band > 500 MHz");
}

void testBus() {
    FakeBus bus;
    FakeSden sden(bus);
    FakeSclk sclk(bus);
    FakeSdta sdta(bus);
    FakeLock lock(bus);
    Th71221 chip(sden, sclk, sdta, &lock);

    check(chip.init() == kSuccess && bus.latched.size() == 4, "th71221 init", "four words written");
    check(bus.latched.size() == 4 && (bus.latched[3] >> 22) == 0 && ((bus.latched[3] >> 10) & 3) == 0,
          "th71221 init", "word A last, standby");

    bus.latched.clear();
    check(chip.receive(434000000) == kSuccess, "th71221 receive", "locked");
    Th71221::Words w;
    Th71221::words(Th71221::Mode::Receive, 8000000, 434000000, w);
    check(bus.latched == std::vector<uint32_t>({w.b, w.c, w.d, w.a}), "th71221 receive", "B, C, D, then A");

    bus.locked = false;
    check(chip.transmit(434000000) == kTimeout, "th71221 transmit", "timeout without PLL lock");

    bus.latched.clear();
    chip.uninit();
    check(bus.latched.size() == 4 && (bus.latched[3] >> 22) == 0 && ((bus.latched[3] >> 10) & 3) == 0,
          "th71221 uninit", "standby written");
    check(bus.released == 4, "th71221 uninit", "four pins released");
}

}  // namespace

void runTh71221Tests() {
    testDividers();
    testWords();
    testBus();
}

}  // namespace test
