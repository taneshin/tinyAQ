// OLED driver wrapper: controller selection, screen rotation, frame flushing.
// The pixels themselves are drawn by screens.cpp.
#pragma once

#include <Wire.h>

#include "screens.h"

class Display {
 public:
  // Returns false if no OLED answers on the bus; all calls are then no-ops.
  bool begin(TwoWire &wire);
  void showBoot();
  void showForgetting();
  // Advance to the next screen (button press).
  void nextScreen(uint32_t now);
  void update(uint32_t now, const DisplayModel &model);

 private:
  void flush();
  uint32_t dwellMs() const;

  bool present_ = false;
  Page page_ = Page::Dashboard;
  uint32_t pageSinceMs_ = 0;
  uint32_t lastRenderMs_ = 0;
  uint32_t lastFrameHash_ = 0;
};
