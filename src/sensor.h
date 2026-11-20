// SEN66 driver wrapper: non-blocking start-up, 1 Hz sampling, error recovery.
#pragma once

#include <SensirionI2cSen66.h>
#include <Wire.h>

#include "readings.h"

class AirSensor {
 public:
  void begin(TwoWire &wire);
  // Call every loop iteration; never blocks for more than one I2C transfer.
  void update(uint32_t now);

  SensorState state() const { return state_; }
  const Readings &readings() const { return readings_; }
  const SensorFaults &faults() const { return faults_; }
  // Incremented for every new sample, so consumers can detect fresh data.
  uint32_t sampleCount() const { return sampleCount_; }
  // 0..100 progress of the warm-up phase.
  uint8_t warmupPercent(uint32_t now) const;
  // Seconds until the next re-probe while NotFound / Error.
  uint32_t retryInSeconds(uint32_t now) const;
  const char *serialNumber() const { return serial_; }
  const char *lastError() const { return lastError_; }

 private:
  void start(uint32_t now);
  void poll(uint32_t now);
  void readStatus();
  void fail(uint32_t now, const char *what, int16_t error);
  void enterRetry(uint32_t now, SensorState state);

  SensirionI2cSen66 sen66_;
  bool running_ = false;  // continuous measurement started
  SensorState state_ = SensorState::Starting;
  Readings readings_;
  SensorFaults faults_;
  uint32_t sampleCount_ = 0;
  uint32_t stateSinceMs_ = 0;  // when the current state was entered
  uint32_t nextActionMs_ = 0;  // next start attempt / poll time
  uint32_t lastSampleMs_ = 0;
  uint32_t lastStatusMs_ = 0;
  uint8_t consecutiveErrors_ = 0;
  char serial_[32] = "";
  char lastError_[48] = "";
};
