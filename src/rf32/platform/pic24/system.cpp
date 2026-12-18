#include "rf32/platform/pic24/system.h"

#if defined(__XC16__)

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <xc.h>

#include "rf32/platform/system.h"

namespace rf32 {

namespace pic24 {

namespace {

constexpr uint32_t kTicksPerUs = kInstructionHz / 8000000UL;  // Timer2/3 prescaler 1:8
static_assert(kInstructionHz % 8000000UL == 0, "Fcy must be a multiple of 8 MHz");

volatile uint32_t g_overflows = 0;
LogOutput g_logOutput = nullptr;
volatile uint16_t g_savedIpl = 0;

// Raises the CPU priority to 7 (no interrupt) and returns the previous one.
inline uint16_t maskInterrupts() {
    const uint16_t ipl = SRbits.IPL;
    SRbits.IPL = 7;
    return ipl;
}
inline void restoreInterrupts(uint16_t ipl) { SRbits.IPL = ipl; }

// 64-bit tick count. Safe from interrupts and from the main loop.
uint64_t ticks() {
    const uint16_t ipl = maskInterrupts();
    const uint16_t low = TMR2;  // Reading TMR2 latches TMR3 into TMR3HLD
    const uint16_t high = TMR3HLD;
    uint32_t overflows = g_overflows;
    if (IFS0bits.T3IF && high < 0x8000) {
        ++overflows;  // Wrapped, interrupt not served yet
    }
    restoreInterrupts(ipl);
    return (static_cast<uint64_t>(overflows) << 32) | (static_cast<uint32_t>(high) << 16) | low;
}

}  // namespace

void systemBegin() {
    T2CON = 0;
    T3CON = 0;
    TMR3 = 0;
    TMR2 = 0;
    PR2 = 0xFFFF;
    PR3 = 0xFFFF;
    T2CONbits.T32 = 1;    // Timer2/3 as one 32-bit timer
    T2CONbits.TCKPS = 1;  // 1:8
    IPC2bits.T3IP = 6;    // Above the edge capture: the clock never stalls
    IFS0bits.T3IF = 0;
    IEC0bits.T3IE = 1;
    T2CONbits.TON = 1;
}

void setLogOutput(LogOutput output) { g_logOutput = output; }

}  // namespace pic24

uint32_t time_now_us() { return static_cast<uint32_t>(pic24::ticks() / pic24::kTicksPerUs); }
uint32_t time_now_ms() { return static_cast<uint32_t>(pic24::ticks() / (pic24::kTicksPerUs * 1000UL)); }

void time_delay_us(uint32_t us) {
    const uint32_t start = time_now_us();
    while (time_now_us() - start < us) {
    }
}

void time_delay_ms(uint32_t ms) {
    const uint32_t start = time_now_ms();
    while (time_now_ms() - start < ms) {
    }
}

// Logs on the console: "[rf32][E] ...\r\n"
void log_write(LogLevel level, const char *format, ...) {
    if (!pic24::g_logOutput) {
        return;
    }
    char line[128];
    const char tag = level == LogLevel::kError     ? 'E'
                     : level == LogLevel::kWarning ? 'W'
                     : level == LogLevel::kInfo    ? 'I'
                                                   : 'D';
    int length = snprintf(line, sizeof(line), "[rf32][%c] ", tag);
    va_list args;
    va_start(args, format);
    vsnprintf(line + length, sizeof(line) - static_cast<size_t>(length), format, args);
    va_end(args);
    pic24::g_logOutput(line, strlen(line));
    pic24::g_logOutput("\r\n", 2);
}

void log_buffer(const uint8_t *buffer, size_t size) {
    if (!pic24::g_logOutput || size == 0) {
        return;
    }
    pic24::g_logOutput("[rf32][B]", 9);
    for (size_t i = 0; i < size; ++i) {
        char hex[4];
        snprintf(hex, sizeof(hex), " %02X", buffer[i]);
        pic24::g_logOutput(hex, 3);
    }
    pic24::g_logOutput("\r\n", 2);
}

void critical_enter() {
    const uint16_t ipl = pic24::maskInterrupts();
    pic24::g_savedIpl = ipl;
}

void critical_exit() { pic24::restoreInterrupts(pic24::g_savedIpl); }

}  // namespace rf32

extern "C" void __attribute__((__interrupt__, __no_auto_psv__)) _T3Interrupt(void) {
    rf32::pic24::g_overflows = rf32::pic24::g_overflows + 1;
    IFS0bits.T3IF = 0;
}

#endif
