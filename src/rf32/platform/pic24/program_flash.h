#pragma once

#include "rf32/platform/flash.h"

#if defined(__XC16__)

// Settings storage (FlashRegion) in the program flash of the PIC24FJ128GA202 (run-time
// self-programming). Four erase blocks of 512 instructions, kept out of the program by the linker:
// 0x14400..0x153FF, just below the last block, which holds the configuration words. Only the low
// 16 bits of each instruction are used: 2 bytes per instruction, so a FlashRegion page (two erase
// blocks) holds 2 KB.
//
// The CPU stalls while the flash is written (milliseconds for an erase block): the UART and the pulse
// capture lose what arrives then. This happens on each settings write (a Somfy press, a save),
// and an erase only when a page is full.
//
// Flashing the firmware with a programmer erases the whole chip: the settings go with it.

#ifndef RF32_PIC24_SETTINGS_ADDRESS
#define RF32_PIC24_SETTINGS_ADDRESS 0x14400
#endif

namespace rf32 {
namespace pic24 {

class ProgramFlash : public rf32::FlashRegion {
public:
    static constexpr size_t kPageSize = 2048;  // Bytes: 1024 instructions, two erase blocks

    size_t pageSize() const override { return kPageSize; }
    Result read(size_t address, void *data, size_t size) const override;
    Result write(size_t address, const void *data, size_t size) override;
    Result erasePage(uint8_t page) override;
};

}  // namespace pic24
}  // namespace rf32

#endif
