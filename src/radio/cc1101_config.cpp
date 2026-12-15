#include "rf32/radio/cc1101_config.h"

namespace rf32 {
namespace radio {

// 433 MHz OOK, asynchronous serial mode (see cc1101_config.h).
const Cc1101Config kCc1101Ook433 = {
    {
        0x0D,  // 0x00 IOCFG2   GDO2 = RX serial data output
        0x2E,  // 0x01 IOCFG1   high-Z while CSn is high (shared MISO)
        0x2E,  // 0x02 IOCFG0   high-Z: the MCU drives TX data into GDO0
        0x47,  // 0x03 FIFOTHR
        0xD3,  // 0x04 SYNC1    unused in async mode
        0x91,  // 0x05 SYNC0
        0xFF,  // 0x06 PKTLEN
        0x04,  // 0x07 PKTCTRL1
        0x32,  // 0x08 PKTCTRL0 asynchronous serial mode, infinite length
        0x00,  // 0x09 ADDR
        0x00,  // 0x0A CHANNR
        0x06,  // 0x0B FSCTRL1  IF 152 kHz
        0x00,  // 0x0C FSCTRL0
        0x10,  // 0x0D FREQ2
        0xAD,  // 0x0E FREQ1
        0xFB,  // 0x0F FREQ0    433.67 MHz
        0x07,  // 0x10 MDMCFG4  RX bandwidth 812 kHz
        0x93,  // 0x11 MDMCFG3
        0x30,  // 0x12 MDMCFG2  ASK/OOK, no sync word
        0x22,  // 0x13 MDMCFG1
        0xF8,  // 0x14 MDMCFG0
        0x15,  // 0x15 DEVIATN  unused (OOK)
        0x07,  // 0x16 MCSM2
        0x30,  // 0x17 MCSM1    IDLE after RX and TX
        0x18,  // 0x18 MCSM0    auto calibrate IDLE -> RX/TX
        0x16,  // 0x19 FOCCFG
        0x6C,  // 0x1A BSCFG
        0x03,  // 0x1B AGCCTRL2 OOK settings from TI DN022
        0x00,  // 0x1C AGCCTRL1
        0x91,  // 0x1D AGCCTRL0
        0x87,  // 0x1E WOREVT1
        0x6B,  // 0x1F WOREVT0
        0xFB,  // 0x20 WORCTRL
        0xB6,  // 0x21 FREND1   RX bandwidth > 101 kHz
        0x11,  // 0x22 FREND0   OOK: PATABLE[0] for "0", PATABLE[1] for "1"
        0xE9,  // 0x23 FSCAL3
        0x2A,  // 0x24 FSCAL2
        0x00,  // 0x25 FSCAL1
        0x1F,  // 0x26 FSCAL0
        0x41,  // 0x27 RCCTRL1
        0x00,  // 0x28 RCCTRL0
    },
    {0x00, 0xC0},  // Carrier off for "0", +10 dBm at 433 MHz for "1"
    2,
};

}  // namespace radio
}  // namespace rf32
