#include "rf32/platform/pic24/pins.h"

#if defined(__XC16__)

#include <xc.h>

namespace rf32 {
namespace pic24 {

namespace {

// CN numbers of the 28-pin GA2 package (data sheet DS30010038, pin diagrams).
constexpr uint8_t kCnPortA[5] = {2, 3, 30, 29, 0};
constexpr uint8_t kCnPortB[16] = {4, 5, 6, 7, 1, 27, 24, 23, 22, 21, 16, 15, 14, 13, 12, 11};

volatile uint16_t &tris(PinName pin) { return isPortB(pin) ? TRISB : TRISA; }
volatile uint16_t &lat(PinName pin) { return isPortB(pin) ? LATB : LATA; }
volatile uint16_t &port(PinName pin) { return isPortB(pin) ? PORTB : PORTA; }
volatile uint16_t &ans(PinName pin) { return isPortB(pin) ? ANSB : ANSA; }

void setBit(volatile uint16_t &reg, uint8_t bit, bool value) {
    if (value) {
        reg |= static_cast<uint16_t>(1u << bit);
    } else {
        reg &= static_cast<uint16_t>(~(1u << bit));
    }
}

}  // namespace

uint8_t changeNotification(PinName pin) {
    return isPortB(pin) ? kCnPortB[pinBit(pin)] : kCnPortA[pinBit(pin)];
}

void Pin::setPull(Pull pull) {
    const uint8_t cn = changeNotification(name_);
    volatile uint16_t &up = cn < 16 ? CNPU1 : CNPU2;
    volatile uint16_t &down = cn < 16 ? CNPD1 : CNPD2;
    setBit(up, cn & 15, pull == Pull::Up);
    setBit(down, cn & 15, pull == Pull::Down);
}

Result Pin::begin(bool level) {
    const uint8_t bit = pinBit(name_);
    setBit(ans(name_), bit, false);
    setPull(Pull::None);
    setBit(lat(name_), bit, level);
    setBit(tris(name_), bit, false);
    return kSuccess;
}

Result Pin::begin() {
    const uint8_t bit = pinBit(name_);
    setBit(ans(name_), bit, false);
    setBit(tris(name_), bit, true);
    setPull(pull_);
    return kSuccess;
}

void Pin::write(bool level) { setBit(lat(name_), pinBit(name_), level); }

bool Pin::read() const { return (port(name_) & (1u << pinBit(name_))) != 0; }

void Pin::release() {
    setBit(tris(name_), pinBit(name_), true);
    setPull(Pull::None);
}

}  // namespace pic24
}  // namespace rf32

#endif
