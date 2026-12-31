// Host tests. Build and run:
//   cmake -S test -B build-test && cmake --build build-test && ctest --test-dir build-test -C Debug --output-on-failure

#include "test_common.h"

namespace test {
int failures = 0;
}  // namespace test

int main() {
    test::runSauterTests();
    test::runProtocolTests();
    test::runHubTests();
    test::runSettingsTests();
    test::runCc1101Tests();
    test::runIoTests();
    test::runJsonTests();
    test::runTh71221Tests();
    test::runRfxtrxTests();
    test::runRfm69Tests();
    test::runCapabilityTests();
    test::runHomeAssistantTests();
    printf("%s (%d failure%s)\n", test::failures ? "FAILED" : "OK", test::failures, test::failures == 1 ? "" : "s");
    return test::failures ? 1 : 0;
}
