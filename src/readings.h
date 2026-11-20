// Shared data model passed from the sensor to the display, LED and Zigbee.
#pragma once

#include <math.h>
#include <stdint.h>

// One SEN66 sample. A field is NAN while the sensor reports it as unknown
// (warm-up) or before the first sample arrives.
struct Readings {
  float pm1 = NAN;    // ug/m3
  float pm25 = NAN;   // ug/m3
  float pm4 = NAN;    // ug/m3
  float pm10 = NAN;   // ug/m3
  float humidity = NAN;     // %RH
  float temperature = NAN;  // degC
  float vocIndex = NAN;     // 1..500, 100 = average of the last 24 h
  float noxIndex = NAN;     // 1..500, 1 = average of the last 24 h
  float co2 = NAN;          // ppm
};

inline bool isValid(float v) { return !isnan(v); }

enum class SensorState : uint8_t {
  Starting,    // probing / resetting the sensor
  NotFound,    // nothing answers on the bus, retrying
  WarmingUp,   // measuring, but CO2/NOx/PM not reported yet
  Measuring,   // all values available
  Error,       // was working, then failed repeatedly; re-initialising
};

// Bits mirrored from the SEN66 device status register that matter to a user.
struct SensorFaults {
  bool fan = false;
  bool fanSpeedWarning = false;
  bool rht = false;
  bool gas = false;
  bool co2 = false;
  bool pm = false;

  bool any() const { return fan || rht || gas || co2 || pm; }
};
