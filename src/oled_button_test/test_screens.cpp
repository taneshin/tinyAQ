#include "test_screens.h"

#include <stdio.h>

namespace {

constexpr int kWidth = 128;
constexpr int kHeight = 64;

const uint8_t *const kFontSmall = u8g2_font_t0_12_tf;
const uint8_t *const kFontSmallBold = u8g2_font_t0_12b_tf;
const uint8_t *const kFontLarge = u8g2_font_t0_22b_tf;

void textCentered(u8g2_t *g, int y, const char *s) {
  u8g2_DrawUTF8(g, (kWidth - u8g2_GetUTF8Width(g, s)) / 2, y, s);
}

// Fills the screen and switches to drawing dark pixels on it.
void beginInverted(u8g2_t *g) {
  u8g2_SetDrawColor(g, 1);
  u8g2_DrawBox(g, 0, 0, kWidth, kHeight);
  u8g2_SetDrawColor(g, 0);
}

}  // namespace

namespace test_screens {

void drawStart(u8g2_t *g, const char *controller, uint8_t address) {
  u8g2_ClearBuffer(g);
  u8g2_SetDrawColor(g, 1);
  // Outer frame on the very first and last rows and columns: a missing or
  // doubled edge means wrong controller or a shifted image.
  u8g2_DrawFrame(g, 0, 0, kWidth, kHeight);
  // Corner marks: the filled one is top-left, to check orientation.
  u8g2_DrawBox(g, 2, 2, 5, 5);
  u8g2_DrawFrame(g, kWidth - 7, kHeight - 7, 5, 5);

  u8g2_SetFont(g, kFontSmallBold);
  textCentered(g, 16, "tinyAQ OLED test");
  u8g2_DrawHLine(g, 10, 20, kWidth - 20);
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 36, "Press the button");
  char buf[24];
  snprintf(buf, sizeof(buf), "%s @ 0x%02X", controller, address);
  textCentered(g, 56, buf);
}

void drawHeld(u8g2_t *g, uint32_t heldMs, uint32_t longPressMs) {
  u8g2_ClearBuffer(g);
  u8g2_SetDrawColor(g, 1);
  u8g2_SetFont(g, kFontLarge);
  textCentered(g, 26, "Button down");
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 42, "Hold for long press");
  constexpr int kBarX = 14, kBarY = 50, kBarW = kWidth - 28, kBarH = 8;
  u8g2_DrawFrame(g, kBarX, kBarY, kBarW, kBarH);
  uint32_t fill = heldMs >= longPressMs ? kBarW - 4 : (kBarW - 4) * heldMs / longPressMs;
  if (fill > 0) u8g2_DrawBox(g, kBarX + 2, kBarY + 2, fill, kBarH - 4);
}

void drawShortPress(u8g2_t *g, uint32_t count) {
  u8g2_ClearBuffer(g);
  bool inverted = count % 2 == 0;
  if (inverted) {
    beginInverted(g);
  } else {
    u8g2_SetDrawColor(g, 1);
  }
  u8g2_SetFont(g, kFontSmallBold);
  textCentered(g, 14, "Button pressed");
  char buf[16];
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)count);
  u8g2_SetFont(g, kFontLarge);
  textCentered(g, 40, buf);
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 58, inverted ? "Inverted" : "Normal");
  u8g2_SetDrawColor(g, 1);
}

void drawLongPress(u8g2_t *g, uint32_t count) {
  u8g2_ClearBuffer(g);
  u8g2_SetDrawColor(g, 1);
  // 4x4 checkerboard over the whole panel.
  for (int y = 0; y < kHeight; y += 4) {
    for (int x = (y / 4) % 2 * 4; x < kWidth; x += 8) {
      u8g2_DrawBox(g, x, y, 4, 4);
    }
  }
  // Label on a dark plate so it stays readable.
  constexpr int kPlateX = 16, kPlateY = 18, kPlateW = kWidth - 32, kPlateH = 30;
  u8g2_SetDrawColor(g, 0);
  u8g2_DrawBox(g, kPlateX, kPlateY, kPlateW, kPlateH);
  u8g2_SetDrawColor(g, 1);
  u8g2_DrawFrame(g, kPlateX, kPlateY, kPlateW, kPlateH);
  u8g2_SetFont(g, kFontSmallBold);
  textCentered(g, 31, "Long press");
  char buf[16];
  snprintf(buf, sizeof(buf), "#%lu", (unsigned long)count);
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 44, buf);
}

}  // namespace test_screens
