// Screens of the OLED + button hardware test, drawn with the U8g2 C API only
// so they can also be rendered off-device (see tools/oled-preview).
#pragma once

#include <clib/u8g2.h>
#include <stdint.h>

namespace test_screens {

// Start screen: border on the outermost pixels, title, prompt and which
// controller / I2C address the test is driving.
void drawStart(u8g2_t *g, const char *controller, uint8_t address);
// Button is down; `heldMs` fills a bar that is full at `longPressMs`.
void drawHeld(u8g2_t *g, uint32_t heldMs, uint32_t longPressMs);
// After a short press. Every other press is drawn inverted, so consecutive
// presses always look different.
void drawShortPress(u8g2_t *g, uint32_t count);
// After a long press: checkerboard to spot dead pixels.
void drawLongPress(u8g2_t *g, uint32_t count);

}  // namespace test_screens
