#include "air_quality.h"

#include <math.h>

namespace {

struct Breakpoint {
  float concLow, concHigh;
  int aqiLow, aqiHigh;
};

// EPA 40 CFR Part 58 Appendix G, PM2.5 24-hour breakpoints (2024 revision).
constexpr Breakpoint PM25_BREAKPOINTS[] = {
    {0.0f, 9.0f, 0, 50},
    {9.1f, 35.4f, 51, 100},
    {35.5f, 55.4f, 101, 150},
    {55.5f, 125.4f, 151, 200},
    {125.5f, 225.4f, 201, 300},
    {225.5f, 325.4f, 301, 500},
};

}  // namespace

int usAqiFromPm25(float pm25) {
  if (isnan(pm25) || pm25 < 0) {
    return -1;
  }
  // The EPA method truncates the concentration to one decimal. The epsilon
  // keeps e.g. 9.1 (stored as 9.0999...) from truncating to 9.0.
  float c = floorf(pm25 * 10.0f + 0.001f) / 10.0f;
  for (const Breakpoint &bp : PM25_BREAKPOINTS) {
    if (c <= bp.concHigh) {
      float aqi = (bp.aqiHigh - bp.aqiLow) / (bp.concHigh - bp.concLow) *
                      (c - bp.concLow) +
                  bp.aqiLow;
      return (int)lroundf(aqi);
    }
  }
  return 500;  // beyond the index
}

AqLevel levelFromAqi(int aqi) {
  if (aqi <= 50) return AqLevel::Good;
  if (aqi <= 100) return AqLevel::Moderate;
  if (aqi <= 150) return AqLevel::UnhealthySensitive;
  if (aqi <= 200) return AqLevel::Unhealthy;
  if (aqi <= 300) return AqLevel::VeryUnhealthy;
  return AqLevel::Hazardous;
}

AqLevel levelFromCo2(float co2ppm) {
  if (co2ppm < 800) return AqLevel::Good;
  if (co2ppm < 1000) return AqLevel::Moderate;
  if (co2ppm < 1500) return AqLevel::UnhealthySensitive;
  if (co2ppm < 2000) return AqLevel::Unhealthy;
  if (co2ppm < 3000) return AqLevel::VeryUnhealthy;
  return AqLevel::Hazardous;
}

const char *levelName(AqLevel level) {
  switch (level) {
    case AqLevel::Good: return "Good";
    case AqLevel::Moderate: return "Moderate";
    case AqLevel::UnhealthySensitive: return "Unhealthy SG";
    case AqLevel::Unhealthy: return "Unhealthy";
    case AqLevel::VeryUnhealthy: return "V. unhealthy";
    case AqLevel::Hazardous: return "Hazardous";
  }
  return "";
}

Rgb levelColor(AqLevel level) {
  // Tuned for a WS2812 rather than copied from the EPA palette: the LED's
  // green is much brighter than its red, so yellow and orange get less green
  // than their sRGB values.
  switch (level) {
    case AqLevel::Good: return {0, 255, 0};
    case AqLevel::Moderate: return {255, 150, 0};
    case AqLevel::UnhealthySensitive: return {255, 60, 0};
    case AqLevel::Unhealthy: return {255, 0, 0};
    case AqLevel::VeryUnhealthy: return {160, 0, 255};
    case AqLevel::Hazardous: return {150, 0, 30};
  }
  return {0, 0, 0};
}
