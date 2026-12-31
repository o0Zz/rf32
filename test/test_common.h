#pragma once

// Minimal test helpers (no framework, runs on a PC).

#include <stdio.h>

#include <vector>

#include "rf32/core/message.h"
#include "rf32/core/pulse.h"
#include "rf32/protocols/protocol.h"

namespace test {

extern int failures;

inline void check(bool ok, const char *label, const char *what) {
    if (!ok) {
        printf("FAIL %-24s %s\n", label, what);
        ++failures;
    }
}

// Records pulses, merging consecutive pulses of the same level (like the radio does).
class RecordingSink : public rf32::PulseSink {
public:
    void pulse(bool level, uint32_t durationUs) override {
        if (!pulses.empty() && pulses.back().level == level) {
            pulses.back().durationUs += durationUs;
            return;
        }
        rf32::Pulse p;
        p.level = level;
        p.durationUs = durationUs;
        pulses.push_back(p);
    }
    std::vector<rf32::Pulse> pulses;
};

// Feeds pulses into a decoder, collects the decoded messages.
inline std::vector<rf32::Message> decodeAll(rf32::protocols::PulseProtocol &protocol,
                                            const std::vector<rf32::Pulse> &pulses) {
    std::vector<rf32::Message> out;
    rf32::Message message;
    for (const rf32::Pulse &p : pulses) {
        if (protocol.decode(p, message)) {
            out.push_back(message);
        }
    }
    return out;
}

// OOK receiver distortion: carrier pulses longer, gaps shorter (or the opposite with a negative skew).
inline std::vector<rf32::Pulse> distort(const std::vector<rf32::Pulse> &pulses, int skewUs) {
    std::vector<rf32::Pulse> out = pulses;
    for (rf32::Pulse &p : out) {
        const int delta = p.level ? skewUs : -skewUs;
        p.durationUs = static_cast<uint32_t>(static_cast<int>(p.durationUs) + delta);
    }
    return out;
}

// Noise before the frame, and a long idle gap after it.
inline std::vector<rf32::Pulse> withNoise(const std::vector<rf32::Pulse> &pulses) {
    std::vector<rf32::Pulse> out;
    const uint32_t noise[] = {130, 480, 210, 95, 1700, 350, 760, 120, 2900, 610};
    bool level = true;
    for (uint32_t us : noise) {
        rf32::Pulse p;
        p.level = level;
        p.durationUs = us;
        out.push_back(p);
        level = !level;
    }
    // Make the levels alternate with the frame start
    if (!out.empty() && !pulses.empty() && out.back().level == pulses.front().level) {
        out.pop_back();
    }
    out.insert(out.end(), pulses.begin(), pulses.end());
    rf32::Pulse idle;
    idle.level = !out.back().level;
    idle.durationUs = 50000;
    out.push_back(idle);
    return out;
}

void runSauterTests();
void runProtocolTests();
void runHubTests();
void runSettingsTests();
void runCc1101Tests();
void runIoTests();
void runJsonTests();
void runTh71221Tests();
void runRfxtrxTests();
void runRfm69Tests();
void runCapabilityTests();
void runHomeAssistantTests();

}  // namespace test
