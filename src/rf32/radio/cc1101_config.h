#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/result.h"
#include "rf32/protocols/protocol.h"

namespace rf32 {
namespace radio {

constexpr size_t kCc1101ConfigRegisterCount = 0x29;  // IOCFG2 (0x00) .. RCCTRL0 (0x28)
constexpr uint32_t kCc1101CrystalHz = 26000000;

struct Cc1101Config {
    uint8_t registers[kCc1101ConfigRegisterCount];
    uint8_t paTable[8];  // Output power. OOK uses PATABLE[0] for "0" and PATABLE[1] for "1".
    uint8_t paTableSize;
};

// 433 MHz ASK/OOK, asynchronous serial mode: the MCU drives the TX data on GDO0 and reads the
// demodulated RX data on GDO2. 812 kHz RX bandwidth: one frequency (433.67 MHz by default) hears both
// 433.42 MHz (Somfy RTS) and 433.92 MHz remotes. +10 dBm.
extern const Cc1101Config kCc1101Ook433;

// Registers of a packet protocol (variable length packets). `paValue`: PATABLE byte, output power.
// kInvalidParameters when the CC1101 cannot do this format or frequency.
Result cc1101PacketConfig(const protocols::PacketFormat &format, uint32_t frequencyHz, uint8_t paValue,
                          Cc1101Config &config);

constexpr bool cc1101FrequencyValid(uint32_t frequencyHz) {
    return frequencyHz >= 300000000u && frequencyHz <= 928000000u;
}

// FREQ2..FREQ0 register value.
constexpr uint32_t cc1101FrequencyWord(uint32_t frequencyHz) {
    return static_cast<uint32_t>((static_cast<uint64_t>(frequencyHz) << 16) / kCc1101CrystalHz);
}

}  // namespace radio
}  // namespace rf32
