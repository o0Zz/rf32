#include "rf32/platform/pic24/program_flash.h"

#if defined(__XC16__)

#include <xc.h>

namespace rf32 {
namespace pic24 {

// Reserves the area: the linker places nothing else there, and the hex file does not fill it.
// Only its address is used (storageBase()), which keeps it in the link.
uint16_t g_settingsStorage[2 * ProgramFlash::kPageSize / 2]
    __attribute__((space(prog), address(RF32_PIC24_SETTINGS_ADDRESS), noload));

namespace {

constexpr uint32_t kBase = RF32_PIC24_SETTINGS_ADDRESS;  // Program address (2 per instruction)
constexpr uint32_t kEraseBlock = 0x400;                   // 512 instructions
static_assert(kBase % kEraseBlock == 0, "The settings must start on an erase block");

// NVMCON: WREN plus the operation (ERASE bit 6, NVMOP bits 0..3)
constexpr uint16_t kWordProgram = 0x4003;
constexpr uint16_t kPageErase = 0x4042;


uint32_t storageBase() { return __builtin_tbladdress(g_settingsStorage); }

// Program address of a data byte.
inline uint32_t programAddress(size_t byte) { return storageBase() + (byte & ~static_cast<size_t>(1)); }

uint16_t readWord(uint32_t address) {
    const uint16_t page = TBLPAG;
    TBLPAG = static_cast<uint16_t>(address >> 16);
    const uint16_t word = __builtin_tblrdl(static_cast<uint16_t>(address));
    TBLPAG = page;
    return word;
}

// Starts the operation loaded in NVMCON and the write latches, waits for its end.
Result runNvm() {
    __builtin_write_NVM();  // Unlock sequence (NVMKEY 0x55, 0xAA) and WR, interrupts disabled
    while (NVMCONbits.WR) {
    }
    const bool failed = NVMCONbits.WRERR;
    NVMCONbits.WREN = 0;
    return failed ? kWriteError : kSuccess;
}

Result programWord(uint32_t address, uint16_t value) {
    const uint16_t page = TBLPAG;
    NVMCON = kWordProgram;
    TBLPAG = static_cast<uint16_t>(address >> 16);
    __builtin_tblwtl(static_cast<uint16_t>(address), value);
    __builtin_tblwth(static_cast<uint16_t>(address), 0xFF);  // Upper byte left erased
    const Result ret = runNvm();
    TBLPAG = page;
    return ret;
}

Result eraseBlock(uint32_t address) {
    const uint16_t page = TBLPAG;
    NVMCON = kPageErase;
    TBLPAG = static_cast<uint16_t>(address >> 16);
    __builtin_tblwtl(static_cast<uint16_t>(address), 0xFFFF);  // Selects the block
    const Result ret = runNvm();
    TBLPAG = page;
    return ret;
}

bool inRange(size_t address, size_t size) {
    return address <= 2 * ProgramFlash::kPageSize && size <= 2 * ProgramFlash::kPageSize - address;
}

}  // namespace

constexpr size_t ProgramFlash::kPageSize;

Result ProgramFlash::read(size_t address, void *data, size_t size) const {
    if (!inRange(address, size)) {
        return kInvalidParameters;
    }
    uint8_t *out = static_cast<uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) {
        const size_t byte = address + i;
        const uint16_t word = readWord(programAddress(byte));
        out[i] = static_cast<uint8_t>((byte & 1) ? word >> 8 : word);
    }
    return kSuccess;
}

// NOR rules: a bit can only go from 1 to 0. Each 16-bit word is programmed once, with the bytes
// of `data` it covers (the others stay as they are).
Result ProgramFlash::write(size_t address, const void *data, size_t size) {
    if (!inRange(address, size)) {
        return kInvalidParameters;
    }
    const uint8_t *in = static_cast<const uint8_t *>(data);
    size_t i = 0;
    while (i < size) {
        const size_t byte = address + i;
        const uint32_t target = programAddress(byte);
        const uint16_t old = readWord(target);
        uint16_t value = 0xFFFF;
        if (byte & 1) {
            value = static_cast<uint16_t>(in[i] << 8 | 0x00FF);
            i += 1;
        } else if (i + 1 < size) {
            value = static_cast<uint16_t>(in[i + 1] << 8 | in[i]);
            i += 2;
        } else {
            value = static_cast<uint16_t>(0xFF00 | in[i]);
            i += 1;
        }
        value &= old;
        if (value == old) {
            continue;
        }
        const Result ret = programWord(target, value);
        if (ret != kSuccess || readWord(target) != value) {
            return kWriteError;
        }
    }
    return kSuccess;
}

Result ProgramFlash::erasePage(uint8_t page) {
    if (page > 1) {
        return kInvalidParameters;
    }
    // A page: 1024 instructions = 0x800 program addresses = kPageSize, two erase blocks
    for (uint32_t block = 0; block < kPageSize / kEraseBlock; ++block) {
        const uint32_t address = storageBase() + page * kPageSize + block * kEraseBlock;
        const Result ret = eraseBlock(address);
        if (ret != kSuccess) {
            return ret;
        }
    }
    return kSuccess;
}

}  // namespace pic24
}  // namespace rf32

#endif
