// tinyAQ hardware test: checks that the OLED works and that the NanoC6 button
// (G9) reaches the firmware. Built by `pio run -e oled-button-test`; uses the
// pins and OLED controller setting from src/config.h, nothing else.
//
// - Boot: framed start screen with "Press the button".
// - Button down: "Button down" with a bar that fills towards a long press.
// - Short press (released before 1 s): "Button pressed" with a counter,
//   inverted on every other press.
// - Long press (held 1 s): checkerboard pixel test.
// Every button event is also printed to serial at 115200 baud, so a dead
// screen can be told apart from a dead button.

#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>

#include "config.h"
#include "oled_button_test/test_screens.h"

namespace {

#if TINYAQ_OLED_CONTROLLER == TINYAQ_OLED_SSD1306
using OledDriver = U8G2_SSD1306_128X64_NONAME_F_HW_I2C;
constexpr const char *kControllerName = "SSD1306";
#elif TINYAQ_OLED_CONTROLLER == TINYAQ_OLED_SH1106
using OledDriver = U8G2_SH1106_128X64_NONAME_F_HW_I2C;
constexpr const char *kControllerName = "SH1106";
#else
#error "TINYAQ_OLED_CONTROLLER must be TINYAQ_OLED_SSD1306 or TINYAQ_OLED_SH1106"
#endif

OledDriver oled(TINYAQ_OLED_FLIP ? U8G2_R2 : U8G2_R0, U8X8_PIN_NONE, PIN_I2C_SCL,
                PIN_I2C_SDA);

constexpr uint8_t kOledAddresses[] = {0x3C, 0x3D};
constexpr uint32_t kDebounceMs = 30;
constexpr uint32_t kLongPressMs = 1000;
constexpr uint32_t kHeldRedrawMs = 100;  // a full frame takes ~100 ms at 100 kHz
constexpr uint32_t kOledRetryMs = 3000;

bool oledPresent = false;
uint8_t oledAddress = 0;
uint32_t lastOledProbeMs = 0;

bool rawDown = false;
bool down = false;  // debounced
uint32_t rawChangedMs = 0;
uint32_t downSinceMs = 0;
bool longFired = false;
bool ignoreUntilRelease = false;
uint32_t lastHeldDrawMs = 0;

uint32_t shortPresses = 0;
uint32_t longPresses = 0;

bool findOled() {
  for (uint8_t address : kOledAddresses) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      oledAddress = address;
      return true;
    }
  }
  return false;
}

void scanI2c() {
  Serial.print("[test] I2C devices:");
  int found = 0;
  for (uint8_t address = 0x08; address < 0x78; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      Serial.printf(" 0x%02X", address);
      found++;
    }
  }
  Serial.println(found ? "" : " none");
}

void startOled() {
  oled.setI2CAddress(oledAddress << 1);  // U8g2 takes the 8-bit form
  oled.setBusClock(I2C_FREQUENCY_HZ);
  oled.begin();
  oledPresent = true;
  Serial.printf("[test] OLED found at 0x%02X, driving it as %s\n", oledAddress,
                kControllerName);
  test_screens::drawStart(oled.getU8g2(), kControllerName, oledAddress);
  oled.sendBuffer();
}

void show() {
  if (oledPresent) oled.sendBuffer();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(500);  // give USB CDC a moment so the first lines are not lost
  Serial.println("\n[test] tinyAQ OLED + button test");
  Serial.printf("[test] SDA G%u, SCL G%u, button G%u, controller %s\n", PIN_I2C_SDA,
                PIN_I2C_SCL, PIN_BUTTON, kControllerName);

  pinMode(PIN_BUTTON, INPUT_PULLUP);
  rawDown = down = digitalRead(PIN_BUTTON) == LOW;
  // A button still held from entering download mode must not count.
  ignoreUntilRelease = down;
  rawChangedMs = millis();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
  if (findOled()) {
    startOled();
  } else {
    Serial.println("[test] ERROR: no OLED found at 0x3C/0x3D. Check VCC/GND, SDA/SCL "
                   "wiring and 3.3 V. The button test still runs.");
    scanI2c();
  }
  lastOledProbeMs = millis();
}

void loop() {
  uint32_t now = millis();

  // Keep looking for a missing OLED so a loose cable can be fixed live.
  if (!oledPresent && now - lastOledProbeMs >= kOledRetryMs) {
    lastOledProbeMs = now;
    if (findOled()) {
      startOled();
    } else {
      Serial.println("[test] still no OLED at 0x3C/0x3D");
    }
  }

  bool raw = digitalRead(PIN_BUTTON) == LOW;
  if (raw != rawDown) {
    rawDown = raw;
    rawChangedMs = now;
  }

  if (rawDown != down && now - rawChangedMs >= kDebounceMs) {
    down = rawDown;
    if (ignoreUntilRelease) {
      if (!down) ignoreUntilRelease = false;
    } else if (down) {
      downSinceMs = now;
      longFired = false;
      lastHeldDrawMs = 0;
      Serial.println("[test] button down");
    } else {
      uint32_t heldMs = now - downSinceMs;
      if (longFired) {
        Serial.printf("[test] button up after long press (%lu ms)\n", (unsigned long)heldMs);
      } else {
        shortPresses++;
        Serial.printf("[test] short press #%lu (%lu ms)\n", (unsigned long)shortPresses,
                      (unsigned long)heldMs);
        test_screens::drawShortPress(oled.getU8g2(), shortPresses);
        show();
      }
    }
  }

  if (down && !ignoreUntilRelease && !longFired) {
    uint32_t heldMs = now - downSinceMs;
    if (heldMs >= kLongPressMs) {
      longFired = true;
      longPresses++;
      Serial.printf("[test] long press #%lu\n", (unsigned long)longPresses);
      test_screens::drawLongPress(oled.getU8g2(), longPresses);
      show();
    } else if (lastHeldDrawMs == 0 || now - lastHeldDrawMs >= kHeldRedrawMs) {
      lastHeldDrawMs = now;
      test_screens::drawHeld(oled.getU8g2(), heldMs, kLongPressMs);
      show();
    }
  }
}
