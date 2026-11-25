// Sensor health over time: high-humidity exposure (time above 80 and 90 %RH,
// warnings) and a count of every sensor fault, so a brief one is not lost.
// The counters are kept in flash and survive restarts.
#pragma once

#include "readings.h"

class SensorHealth {
 public:
  void begin();  // loads the counters
  // Call every loop iteration with the sensor's (fault-blanked) readings.
  void update(uint32_t now, const Readings &readings, const SensorFaults &faults,
              uint32_t sampleCount);

  HumidityWarning humidityWarning() const { return warning_; }
  const HealthStats &stats() const { return stats_; }

 private:
  void trackHumidity(uint32_t dtMs, float rh);
  void countFaults(const SensorFaults &faults);
  void saveIfDue(uint32_t now);

  HealthStats stats_;
  HumidityWarning warning_ = HumidityWarning::None;
  bool inHighRun_ = false;
  bool veryHigh_ = false;
  bool condensing_ = false;
  uint32_t highRunSeconds_ = 0;
  uint32_t highRemainderMs_ = 0;      // sub-second time not yet counted
  uint32_t veryHighRemainderMs_ = 0;
  uint32_t runRemainderMs_ = 0;
  bool haveSample_ = false;
  uint32_t lastSampleCount_ = 0;
  uint32_t lastSampleMs_ = 0;
  bool wasActive_[kFaultKindCount] = {};
  bool dirty_ = false;
  bool faultUnsaved_ = false;
  uint32_t lastSaveMs_ = 0;
};
