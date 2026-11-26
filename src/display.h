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
  // What a redraw shows at once instead of at the next periodic refresh
  // (DISPLAY_REFRESH_MS): the page, the button hold countdown, and changes of
  // sensor, fault or Zigbee state, with the countdowns that go with them.
  struct Feedback {
    Page page = Page::Dashboard;
    uint32_t holdCountdown = 0;  // the number shown + 1, 0 = not shown
    ZigbeeHoldAction holdAction = ZigbeeHoldAction::Pair;
    SensorState sensorState = SensorState::Starting;
    uint8_t faults = 0;  // one bit per SensorFaults flag
    bool suspect = false;
    HumidityWarning humidityWarning = HumidityWarning::None;
    ZigbeeState zigbee = ZigbeeState::Off;
    uint32_t pairingSeconds = 0;  // where shown (Status page), else 0
    uint32_t retrySeconds = 0;
    bool operator==(const Feedback &) const = default;
  };

  void flush();
  uint32_t dwellMs() const;
  Feedback feedbackOf(const DisplayModel &model) const;

  bool present_ = false;
  Page page_ = Page::Dashboard;
  uint32_t pageSinceMs_ = 0;
  uint32_t lastRenderMs_ = 0;
  Feedback lastFeedback_;
  uint32_t lastFrameHash_ = 0;
};
