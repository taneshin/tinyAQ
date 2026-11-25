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

// Fault flags from the SEN66 device status register. Sensirion: while an
// error flag is set, the values of that part are "most likely wrong" (fan:
// all values), so the sensor blanks them.
struct SensorFaults {
  bool fan = false;
  bool rht = false;  // temperature and humidity
  bool gas = false;  // VOC and NOx
  bool co2 = false;
  bool pm = false;
  bool fanSpeedWarning = false;  // as of the last status read; not an error
  // The fan speed warning has stayed set for SENSOR_SPEED_WARNING_PERSIST_MS:
  // weak power supply or failing fan.
  bool checkPowerFan = false;

  bool any() const { return fan || rht || gas || co2 || pm; }
};

// Fault kinds counted by SensorHealth, in display order.
enum class FaultKind : uint8_t { Fan, Power, Pm, Co2, Gas, Rht };
constexpr uint8_t kFaultKindCount = 6;

inline bool faultActive(const SensorFaults &f, FaultKind kind) {
  switch (kind) {
    case FaultKind::Fan: return f.fan;
    case FaultKind::Power: return f.checkPowerFan;
    case FaultKind::Pm: return f.pm;
    case FaultKind::Co2: return f.co2;
    case FaultKind::Gas: return f.gas;
    case FaultKind::Rht: return f.rht;
  }
  return false;
}

enum class HumidityWarning : uint8_t {
  None,
  High,        // at or above 80 %RH for more than an hour
  VeryHigh,    // at or above 90 %RH: beyond the sensor's short-term limit
  Condensing,  // at or above 95 %RH: possible condensation, readings suspect
};

// Long-term counters kept in flash across restarts.
struct HealthStats {
  uint32_t secondsHighRh = 0;      // at or above 80 %RH
  uint32_t secondsVeryHighRh = 0;  // at or above 90 %RH
  uint16_t faultCounts[kFaultKindCount] = {};

  uint32_t totalFaults() const {
    uint32_t n = 0;
    for (uint16_t c : faultCounts) n += c;
    return n;
  }
};
