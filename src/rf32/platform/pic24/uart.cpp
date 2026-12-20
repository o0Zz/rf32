#include "rf32/platform/pic24/uart.h"

#if defined(__XC16__)

#include <xc.h>

#include "rf32/platform/pic24/system.h"

namespace rf32 {
namespace pic24 {

namespace {

constexpr uint16_t kRxSize = 128;  // Power of two
volatile uint8_t g_rx[kRxSize];
volatile uint16_t g_rxHead = 0;
volatile uint16_t g_rxTail = 0;
bool g_started = false;

void unlockPps() { __builtin_write_OSCCONL(OSCCON & 0xBF); }
void lockPps() { __builtin_write_OSCCONL(OSCCON | 0x40); }

// RPORn holds two outputs: even RP in bits 0-5, odd RP in bits 8-13.
void mapOutput(int8_t rp, uint16_t function) {
    volatile uint16_t *rpor = &RPOR0 + rp / 2;
    const uint16_t shift = (rp & 1) ? 8 : 0;
    *rpor = static_cast<uint16_t>((*rpor & ~(0x3Fu << shift)) | (function << shift));
}

constexpr uint16_t kFunctionU1Tx = 3;  // Data sheet table 11-4

}  // namespace

Result Uart::init() {
    const int8_t txRp = remappablePin(tx_);
    const int8_t rxRp = remappablePin(rx_);
    if (g_started || txRp < 0 || rxRp < 0) {
        return kInvalidParameters;
    }
    Pin(tx_).init(true);  // Idle high
    Pin(rx_, Pull::Up).init();

    unlockPps();
    RPINR18bits.U1RXR = static_cast<uint16_t>(rxRp);
    mapOutput(txRp, kFunctionU1Tx);
    lockPps();

    U1MODE = 0;
    U1STA = 0;
    U1MODEbits.BRGH = 1;  // 4 clocks per bit: BRG = Fcy / (4 * baud) - 1
    U1BRG = static_cast<uint16_t>((kInstructionHz + 2 * baud_) / (4 * baud_) - 1);
    IFS0bits.U1RXIF = 0;
    IPC2bits.U1RXIP = 3;
    IEC0bits.U1RXIE = 1;
    U1MODEbits.UARTEN = 1;
    U1STAbits.UTXEN = 1;
    g_started = true;
    return kSuccess;
}

void Uart::uninit() {
    if (!g_started) {
        return;
    }
    while (!U1STAbits.TRMT) {  // Last byte out
    }
    IEC0bits.U1RXIE = 0;
    U1MODEbits.UARTEN = 0;
    unlockPps();
    mapOutput(remappablePin(tx_), 0);  // Back to the port latch
    lockPps();
    Pin(tx_).uninit();
    Pin(rx_).uninit();
    g_rxHead = 0;
    g_rxTail = 0;
    g_started = false;
}

void Uart::write(const uint8_t *data, size_t size) {
    if (!g_started) {
        return;
    }
    for (size_t i = 0; i < size; ++i) {
        while (U1STAbits.UTXBF) {
        }
        U1TXREG = data[i];
    }
}

size_t Uart::read(uint8_t *data, size_t size) {
    size_t count = 0;
    uint16_t tail = g_rxTail;
    while (count < size && tail != g_rxHead) {
        data[count++] = g_rx[tail];
        tail = static_cast<uint16_t>((tail + 1) & (kRxSize - 1));
    }
    g_rxTail = tail;
    return count;
}

}  // namespace pic24
}  // namespace rf32

extern "C" void __attribute__((__interrupt__, __no_auto_psv__)) _U1RXInterrupt(void) {
    using namespace rf32::pic24;
    while (U1STAbits.URXDA) {
        const uint8_t byte = static_cast<uint8_t>(U1RXREG);
        const uint16_t head = g_rxHead;
        const uint16_t next = static_cast<uint16_t>((head + 1) & (kRxSize - 1));
        if (next != g_rxTail) {
            g_rx[head] = byte;
            g_rxHead = next;
        }
    }
    if (U1STAbits.OERR) {
        U1STAbits.OERR = 0;
    }
    IFS0bits.U1RXIF = 0;
}

#endif
