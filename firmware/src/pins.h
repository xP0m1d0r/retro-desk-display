// The wiring, and the only place where pins are defined.
// WHY: one place for all pins, see AI.md "DON'T write pin numbers anywhere but pins.h"
//
// Board:   Waveshare ESP32-C3-Zero
// Display: Waveshare 4.2inch e-Paper Module, Rev 2.2, V2 panel (SSD1683)
// Power:   display VCC goes to 3V3, never to 5V. Display GND goes to GND.
#pragma once
#include <stdint.h>

namespace pins {

constexpr int8_t DISPLAY_DIN  = 0;
constexpr int8_t DISPLAY_CLK  = 1;
constexpr int8_t DISPLAY_CS   = 2;
constexpr int8_t DISPLAY_DC   = 3;
constexpr int8_t DISPLAY_RST  = 4;
constexpr int8_t DISPLAY_BUSY = 5;

constexpr int8_t BOOT_BUTTON = 9;
constexpr int8_t RGB_LED     = 10;

// GPIO12 to GPIO17 belong to the flash chip. Never use them.

}  // namespace pins
