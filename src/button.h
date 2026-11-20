// Debounced user button with short-press and long-press detection.
#pragma once

#include <stdint.h>

enum class ButtonEvent : uint8_t {
  None,
  ShortPress,  // released before the long-press hint threshold
  LongPress,   // held for BUTTON_FACTORY_RESET_MS (fires once, while held)
};

class Button {
 public:
  void begin(uint8_t pin);
  ButtonEvent update(uint32_t now);
  // How long the button has been held, 0 when released.
  uint32_t heldMs(uint32_t now) const;

 private:
  uint8_t pin_ = 0;
  bool rawPressed_ = false;
  bool pressed_ = false;  // debounced
  bool longFired_ = false;
  uint32_t rawChangedMs_ = 0;
  uint32_t pressedAtMs_ = 0;
};
