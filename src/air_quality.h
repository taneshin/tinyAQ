// Air-quality classification: US EPA AQI from PM2.5 and CO2 bands.
#pragma once

#include <stdint.h>

// Six levels shared by the PM2.5 AQI and the CO2 bands so both map onto the
// same colours.
enum class AqLevel : uint8_t {
  Good,
  Moderate,
  UnhealthySensitive,
  Unhealthy,
  VeryUnhealthy,
  Hazardous,
};

struct Rgb {
  uint8_t r, g, b;
};

// US AQI (0..500) from a PM2.5 concentration in ug/m3, using the EPA
// breakpoints in force since May 2024. Returns -1 for an invalid input.
int usAqiFromPm25(float pm25);
AqLevel levelFromAqi(int aqi);
// CO2 bands as used by AirGradient's LED bar: <800 good ... >3000 hazardous.
AqLevel levelFromCo2(float co2ppm);

const char *levelName(AqLevel level);  // max 12 chars, e.g. "Unhealthy SG"
Rgb levelColor(AqLevel level);
