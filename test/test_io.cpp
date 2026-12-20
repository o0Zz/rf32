// EdgeCapture / PulseRing: edges -> pulses, glitch filter, overflow. GpioPulseRadio: TX timing, RX merging.

#include "rf32/platform/edge_capture.h"
#include "rf32/platform/system.h"
#include "rf32/protocols/chacon_dio.h"
#include "rf32/radio/pulse_io_radio.h"
#include "test_common.h"

using namespace rf32;

namespace test {

namespace {

// Pins with TX wired to RX: records what is transmitted as pulses.
class LoopbackPins : public PulseIo {
public:
    Result init() override { return kSuccess; }
    void uninit() override { capturing = false; }
    void setTx(bool level) override {
        const uint32_t now = time_now_us();
        if (level != level_) {
            pulses.push_back(makePulse(level_, now - lastUs_));
            level_ = level;
            lastUs_ = now;
        }
    }
    void setCapture(bool enabled) override { capturing = enabled; }
    bool readPulse(Pulse &pulse) override {
        if (next_ == pulses.size()) {
            return false;
        }
        pulse = pulses[next_++];
        return true;
    }
    static Pulse makePulse(bool level, uint32_t durationUs) {
        Pulse p;
        p.level = level;
        p.durationUs = durationUs;
        return p;
    }

    std::vector<Pulse> pulses;
    bool capturing{false};

private:
    size_t next_{0};
    bool level_{false};
    uint32_t lastUs_{time_now_us()};
};

void testGpioPulseRadio() {
    LoopbackPins pins;
    radio::GpioPulseRadio radio(pins);
    protocols::ChaconDio dio;
    const Message message = protocols::ChaconDio::message(0xC33C12, 3, true);
    check(radio.init() == kSuccess && pins.capturing, "gpio radio", "captures after init");
    check(radio.transmit(dio, message) == kSuccess && pins.capturing, "gpio radio", "captures again after TX");
    radio.uninit();
    check(!pins.capturing, "gpio radio", "uninit stops the capture");
    radio.init();

    // On-air durations: what the protocol asked for, within a few microseconds
    RecordingSink expected;
    dio.encode(message, expected);
    uint32_t asked = 0;
    for (const Pulse &p : expected.pulses) {
        asked += p.durationUs;
    }
    uint32_t sent = 0;
    for (const Pulse &p : pins.pulses) {
        sent += p.durationUs;
    }
    check(sent <= asked + 100 && sent + expected.pulses.back().durationUs + 100 >= asked, "gpio radio",
          "no timing drift");

    int decoded = 0;
    Pulse pulse;
    Message received;
    while (radio.readPulse(pulse)) {
        if (dio.decode(pulse, received)) {
            ++decoded;
        }
    }
    check(decoded >= 1 && received.address == 0xC33C12 && received.unit == 3, "gpio radio", "own frame decoded");

    // Two pulses with the same level (glitch dropped between them) are one
    LoopbackPins split;
    split.pulses = {LoopbackPins::makePulse(true, 200), LoopbackPins::makePulse(true, 300),
                    LoopbackPins::makePulse(false, 400)};
    radio::GpioPulseRadio merging(split);
    check(merging.readPulse(pulse) && pulse.level && pulse.durationUs == 500 && !merging.readPulse(pulse),
          "gpio radio", "same level merged");
}

}  // namespace

void runIoTests() {
    testGpioPulseRadio();

    EdgeCapture<8> capture(80);
    capture.start(1000);
    capture.edge(1500, true);    // Low for 500 us, pin now high
    capture.edge(1530, false);   // Glitch (30 us): ignored, the high pulse continues
    capture.edge(2200, false);   // High for 700 us
    capture.edge(3000, true);    // Low for 800 us

    Pulse p;
    check(capture.pop(p) && !p.level && p.durationUs == 500, "edge capture", "low pulse");
    check(capture.pop(p) && p.level && p.durationUs == 700, "edge capture", "glitch merged into high pulse");
    check(capture.pop(p) && !p.level && p.durationUs == 800, "edge capture", "next pulse");
    check(!capture.pop(p), "edge capture", "empty");

    // Timer wrap-around
    capture.start(0xFFFFFF00u);
    capture.edge(0x00000100u, true);
    check(capture.pop(p) && p.durationUs == 0x200, "edge capture", "timer wrap");

    // Full queue: N - 1 pulses kept, the rest counted as dropped
    capture.start(0);
    for (uint32_t i = 1; i <= 10; ++i) {
        capture.edge(i * 100, (i & 1) != 0);
    }
    int count = 0;
    while (capture.pop(p)) {
        ++count;
    }
    check(count == 7 && capture.dropped() == 3, "edge capture", "overflow");

    capture.start(5000);
    check(!capture.pop(p), "edge capture", "start clears");
}

}  // namespace test
