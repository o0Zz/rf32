#pragma once

#include <stdint.h>

#include "rf32/platform/gpio.h"

#if defined(__XC16__)

// PIC24FJ GA2 family (28 pins: PIC24FJ64GA202, PIC24FJ128GA202): ports A and B.

namespace rf32 {
namespace pic24 {

// High nibble = port (0 = A, 1 = B), low nibble = bit.
enum class PinName : uint8_t {
    RA0 = 0x00, RA1, RA2, RA3, RA4,
    RB0 = 0x10, RB1, RB2, RB3, RB4, RB5, RB6, RB7, RB8, RB9, RB10, RB11, RB12, RB13, RB14, RB15,
};

constexpr bool isPortB(PinName pin) { return (static_cast<uint8_t>(pin) & 0x10) != 0; }
constexpr uint8_t pinBit(PinName pin) { return static_cast<uint8_t>(pin) & 0x0F; }

// Remappable pin number (peripheral pin select): RBn is RPn on this family, port A has none.
// -1 when the pin cannot carry a remappable peripheral.
constexpr int8_t remappablePin(PinName pin) { return isPortB(pin) ? static_cast<int8_t>(pinBit(pin)) : -1; }

// Change notification input number (CNx) of the pin.
uint8_t changeNotification(PinName pin);

enum class Pull : uint8_t { None, Up, Down };

// Digital pin: output, or input with an optional pull resistor. Clears the analog function.
class Pin : public OutputPin, public InputPin {
public:
    explicit Pin(PinName name, Pull pull = Pull::None) : name_(name), pull_(pull) {}

    Result init(bool level) override;  // Output
    Result init() override;            // Input
    void uninit() override;            // Back to input, no pull
    void write(bool level) override;
    bool read() const override;

    PinName name() const { return name_; }

private:
    void setPull(Pull pull);

    PinName name_;
    Pull pull_;
};

}  // namespace pic24
}  // namespace rf32

#endif
