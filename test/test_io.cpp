// EdgeCapture / PulseRing: edges -> pulses, glitch filter, overflow.

#include "rf32/hal/edge_capture.h"
#include "test_common.h"

using namespace rf32;

namespace test {

void runIoTests() {
    hal::EdgeCapture<8> capture(80);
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
