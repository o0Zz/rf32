#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(__XC16__)

// PIC24 system services (rf32/platform/system.h): Timer2/3 as a free-running 32-bit counter at
// Fcy / 8, extended to 64 bits by its overflow interrupt, gives the microsecond clock.

namespace rf32 {
namespace pic24 {

// Instruction clock (Fosc / 2). 16 MHz: 8 MHz FRC with the 4x PLL (config FNOSC = FRCPLL).
#ifndef RF32_PIC24_FCY_HZ
#define RF32_PIC24_FCY_HZ 16000000UL
#endif
constexpr uint32_t kInstructionHz = RF32_PIC24_FCY_HZ;

// Starts the clock. Call first, before any time_*() function.
void systemBegin();

// Where log_write() goes (the console UART). Nothing is logged until it is set.
using LogOutput = void (*)(const char *text, size_t size);
void setLogOutput(LogOutput output);

}  // namespace pic24
}  // namespace rf32

#endif
