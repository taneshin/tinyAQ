#include "button.h"

#include <Arduino.h>

#include "config.h"

void Button::begin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, INPUT_PULLUP);
  rawPressed_ = pressed_ = digitalRead(pin_) == LOW;
  // A button already held at boot (e.g. after entering download mode) must
  // not trigger anything until it has been released once.
  longFired_ = pressed_;
  rawChangedMs_ = pressedAtMs_ = millis();
}

ButtonEvent Button::update(uint32_t now) {
  bool raw = digitalRead(pin_) == LOW;
  if (raw != rawPressed_) {
    rawPressed_ = raw;
    rawChangedMs_ = now;
  }
  if (rawPressed_ != pressed_ && now - rawChangedMs_ >= BUTTON_DEBOUNCE_MS) {
    pressed_ = rawPressed_;
    if (pressed_) {
      pressedAtMs_ = now;
      longFired_ = false;
    } else {
      bool wasLong = longFired_;
      longFired_ = false;
      if (!wasLong && now - pressedAtMs_ < BUTTON_LONG_PRESS_HINT_MS) {
        return ButtonEvent::ShortPress;
      }
    }
  }
  if (pressed_ && !longFired_ && now - pressedAtMs_ >= BUTTON_FACTORY_RESET_MS) {
    longFired_ = true;
    return ButtonEvent::LongPress;
  }
  return ButtonEvent::None;
}

uint32_t Button::heldMs(uint32_t now) const {
  return pressed_ && !longFired_ ? now - pressedAtMs_ : 0;
}
