#include "display.h"

#include <U8g2lib.h>

#include "config.h"

namespace {

#if TINYAQ_OLED_CONTROLLER == TINYAQ_OLED_SSD1306
using OledDriver = U8G2_SSD1306_128X64_NONAME_F_HW_I2C;
#elif TINYAQ_OLED_CONTROLLER == TINYAQ_OLED_SH1106
using OledDriver = U8G2_SH1106_128X64_NONAME_F_HW_I2C;
#else
#error "TINYAQ_OLED_CONTROLLER must be TINYAQ_OLED_SSD1306 or TINYAQ_OLED_SH1106"
#endif

OledDriver oled(TINYAQ_OLED_FLIP ? U8G2_R2 : U8G2_R0, U8X8_PIN_NONE, PIN_I2C_SCL,
                PIN_I2C_SDA);

// 128x64 modules answer on 0x3C, a few (address jumper moved) on 0x3D.
constexpr uint8_t kOledAddresses[] = {0x3C, 0x3D};

bool probe(TwoWire &wire, uint8_t address) {
  wire.beginTransmission(address);
  return wire.endTransmission() == 0;
}

uint32_t frameHash() {
  // FNV-1a over the frame buffer; used to skip identical frames, which at
  // 100 kHz cost ~100 ms of bus time each.
  const uint8_t *buf = oled.getBufferPtr();
  size_t len = 8 * oled.getBufferTileWidth() * oled.getBufferTileHeight();
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++) {
    h = (h ^ buf[i]) * 16777619u;
  }
  return h;
}

}  // namespace

bool Display::begin(TwoWire &wire) {
  for (uint8_t address : kOledAddresses) {
    if (probe(wire, address)) {
      oled.setI2CAddress(address << 1);  // U8g2 takes the 8-bit form
      present_ = true;
      break;
    }
  }
  if (!present_) {
    Serial.println("[display] no OLED found at 0x3C/0x3D");
    return false;
  }
  // U8g2 would otherwise switch the shared bus to 400 kHz on every transfer,
  // which the SEN66 does not support.
  oled.setBusClock(I2C_FREQUENCY_HZ);
  oled.begin();
  pageSinceMs_ = millis();
  return true;
}

void Display::showBoot() {
  if (!present_) return;
  screens::drawBoot(oled.getU8g2());
  flush();
}

void Display::showForgetting() {
  if (!present_) return;
  screens::drawForgetting(oled.getU8g2());
  flush();
}

void Display::nextScreen(uint32_t now) {
  page_ = (Page)(((uint8_t)page_ + 1) % kPageCount);
  pageSinceMs_ = now;
}

uint32_t Display::dwellMs() const {
  switch (page_) {
    case Page::Dashboard: return DISPLAY_DASHBOARD_MS;
    case Page::Status:
    case Page::Device: return DISPLAY_STATUS_MS;
    default: return DISPLAY_SECONDARY_MS;
  }
}

void Display::update(uint32_t now, const DisplayModel &model) {
  if (!present_) return;

  if (DISPLAY_AUTO_ROTATE && now - pageSinceMs_ >= dwellMs()) {
    // The status pages are only reached with the button; leave them for the
    // dashboard instead of continuing the rotation from there.
    uint8_t next = (uint8_t)page_ + 1;
    page_ = next < kAutoRotatePages ? (Page)next : Page::Dashboard;
    pageSinceMs_ = now;
  }

  Feedback feedback = feedbackOf(model);
  bool refreshDue = lastRenderMs_ == 0 || now - lastRenderMs_ >= DISPLAY_REFRESH_MS;
  if (!refreshDue && feedback == lastFeedback_) {
    return;
  }
  lastRenderMs_ = now;
  lastFeedback_ = feedback;
  screens::drawPage(oled.getU8g2(), page_, model);
  flush();
}

Display::Feedback Display::feedbackOf(const DisplayModel &m) const {
  Feedback f;
  f.page = page_;
  if (m.buttonHeldMs >= BUTTON_LONG_PRESS_HINT_MS) {
    f.holdCountdown = 1 + screens::holdSecondsLeft(m.buttonHeldMs);
  }
  f.holdAction = m.holdAction;
  f.sensorState = m.sensorState;
  const SensorFaults &x = m.faults;
  f.faults = x.fan | x.rht << 1 | x.gas << 2 | x.co2 << 3 | x.pm << 4 |
             x.fanSpeedWarning << 5 | x.checkPowerFan << 6;
  f.suspect = m.suspect;
  f.humidityWarning = m.humidityWarning;
  f.zigbee = m.zigbee;
  f.pairingSeconds = page_ == Page::Status ? m.zigbeePairingSeconds : 0;
  f.retrySeconds = m.sensorRetryInSeconds;
  return f;
}

void Display::flush() {
  uint32_t hash = frameHash();
  if (hash == lastFrameHash_) {
    return;
  }
  lastFrameHash_ = hash;
  oled.sendBuffer();
}
