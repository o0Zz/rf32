#pragma once

#include <stddef.h>
#include <stdint.h>

#include "rf32/core/message.h"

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

// Sauter heaters, 868.25 MHz 2-FSK packets.
extern const Cc1101Config kCc1101Sauter868;

// Packet configuration of a protocol on the CC1101 (Cc1101PacketRadio), nullptr when unknown.
const Cc1101Config *cc1101ConfigFor(ProtocolId id);

}  // namespace radio
}  // namespace rf32
