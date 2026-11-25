// Onboard WS2812 RGB LED: air-quality colour plus a few status patterns.
#pragma once

#include "air_quality.h"
#include "readings.h"

enum class LedPattern : uint8_t {
  Off,
  AirQuality,    // solid colour for the current air quality
  WarmingUp,     // slow blue breathing
  SensorError,   // red blink
  SensorFault,   // air-quality colour with a red double flash every 3 s
  Identify,      // fast white blink (Zigbee identify request)
  ButtonHold,    // fast white blink while the button is held for Zigbee
};

class StatusLed {
 public:
  void begin();
  void setPattern(LedPattern pattern) { pattern_ = pattern; }
  void setAirQuality(const Readings &readings);
  void update(uint32_t now);

 private:
  void write(Rgb color);

  LedPattern pattern_ = LedPattern::Off;
  Rgb airQualityColor_ = {0, 0, 0};
  Rgb lastWritten_ = {1, 1, 1};  // differs from any colour, forces first write
};
