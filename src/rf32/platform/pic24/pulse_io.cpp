#include "rf32/platform/pic24/pulse_io.h"

#if defined(__XC16__)

#include <xc.h>

#include "rf32/platform/system.h"

namespace rf32 {
namespace pic24 {

namespace {

PulseIo *g_instance = nullptr;

void enableChangeNotification(uint8_t cn, bool enabled) {
    volatile uint16_t &reg = cn < 16 ? CNEN1 : CNEN2;
    const uint16_t mask = static_cast<uint16_t>(1u << (cn & 15));
    reg = enabled ? static_cast<uint16_t>(reg | mask) : static_cast<uint16_t>(reg & ~mask);
}

}  // namespace

Result PulseIo::init() {
    if (g_instance && g_instance != this) {
        return kInvalidState;
    }
    g_instance = this;
    tx_.init(false);
    rx_.init();
    IPC4bits.CNIP = 5;
    return kSuccess;
}

void PulseIo::uninit() {
    if (g_instance != this) {
        return;
    }
    setCapture(false);
    tx_.write(false);
    tx_.uninit();
    rx_.uninit();
    g_instance = nullptr;
}

void PulseIo::setCapture(bool enabled) {
    IEC1bits.CNIE = 0;
    enableChangeNotification(changeNotification(rx_.name()), enabled);
    if (enabled) {
        (void) rx_.read();  // A port read resets the mismatch condition
        capture_.start(time_now_us());
        IFS1bits.CNIF = 0;
        IEC1bits.CNIE = 1;
    }
}

void PulseIo::onEdge() { capture_.edge(time_now_us(), rx_.read() != invertRx_); }

}  // namespace pic24
}  // namespace rf32

extern "C" void __attribute__((__interrupt__, __no_auto_psv__)) _CNInterrupt(void) {
    IFS1bits.CNIF = 0;  // Before the port read in onEdge(): an edge after it raises the flag again
    if (rf32::pic24::g_instance) {
        rf32::pic24::g_instance->onEdge();
    }
}

#endif
