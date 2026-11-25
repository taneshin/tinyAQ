#include "led.h"

#include <Arduino.h>

#include "config.h"

namespace {

Rgb scale(Rgb c, uint16_t level) {  // level 0..255
  uint32_t k = (uint32_t)level * LED_BRIGHTNESS;
  return {(uint8_t)(c.r * k / (255 * 255)), (uint8_t)(c.g * k / (255 * 255)),
          (uint8_t)(c.b * k / (255 * 255))};
}

bool blink(uint32_t now, uint32_t periodMs) { return (now % periodMs) < periodMs / 2; }

}  // namespace

void StatusLed::begin() {
  pinMode(PIN_RGB_POWER, OUTPUT);
  digitalWrite(PIN_RGB_POWER, HIGH);
  // The first frame sent right after the LED is powered is lost; give it a
  // moment (M5Unified measured 1 ms as enough on the NanoC6).
  delay(5);
  write({0, 0, 0});
}

void StatusLed::setAirQuality(const Readings &r) {
  int aqi = usAqiFromPm25(r.pm25);
  bool havePm = aqi >= 0;
  bool haveCo2 = isValid(r.co2);
  AqLevel pmLevel = havePm ? levelFromAqi(aqi) : AqLevel::Good;
  AqLevel co2Level = haveCo2 ? levelFromCo2(r.co2) : AqLevel::Good;

  bool known = false;
  AqLevel level = AqLevel::Good;
  switch (LED_MODE) {
    case LedMode::Off:
      break;
    case LedMode::Pm25:
      known = havePm;
      level = pmLevel;
      break;
    case LedMode::Co2:
      known = haveCo2;
      level = co2Level;
      break;
    case LedMode::Worst:
      known = havePm || haveCo2;
      level = pmLevel > co2Level ? pmLevel : co2Level;
      break;
  }
  airQualityColor_ = known ? levelColor(level) : Rgb{0, 0, 0};
}

void StatusLed::update(uint32_t now) {
  switch (pattern_) {
    case LedPattern::Off:
      write({0, 0, 0});
      break;
    case LedPattern::AirQuality:
      write(scale(airQualityColor_, 255));
      break;
    case LedPattern::WarmingUp: {
      // Triangle wave 0..255..0 over 3 s, quantised to limit LED writes.
      uint32_t phase = now % 3000;
      uint32_t level = phase < 1500 ? phase * 255 / 1500 : (3000 - phase) * 255 / 1500;
      write(scale({0, 0, 255}, (uint16_t)(level & ~0x0F)));
      break;
    }
    case LedPattern::SensorError:
      write(blink(now, 1000) ? scale({255, 0, 0}, 255) : Rgb{0, 0, 0});
      break;
    case LedPattern::SensorFault: {
      // A fault flag is set: the remaining values' colour (off if none),
      // interrupted by red-dark-red-dark every 3 s. Distinct from the even
      // red blink of a sensor that does not answer.
      uint32_t phase = now % 3000;
      if (phase < 800) {
        bool red = phase < 200 || (phase >= 400 && phase < 600);
        write(red ? scale({255, 0, 0}, 255) : Rgb{0, 0, 0});
      } else {
        write(scale(airQualityColor_, 255));
      }
      break;
    }
    case LedPattern::Identify:
    case LedPattern::FactoryReset:
      write(blink(now, 300) ? scale({255, 255, 255}, 255) : Rgb{0, 0, 0});
      break;
  }
}

void StatusLed::write(Rgb c) {
  if (c.r == lastWritten_.r && c.g == lastWritten_.g && c.b == lastWritten_.b) {
    return;
  }
  rgbLedWrite(PIN_RGB_DATA, c.r, c.g, c.b);
  lastWritten_ = c;
}
