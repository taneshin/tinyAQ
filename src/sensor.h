// SEN66 driver wrapper: start-up, 1 Hz sampling, fault flags, error recovery.
#pragma once

#include <SensirionI2cSen66.h>
#include <Wire.h>

#include "readings.h"

class AirSensor {
 public:
  void begin(TwoWire &wire);
  // Call every loop iteration. Blocks only while (re)starting the sensor
  // (about 1.5 s for the stop command, 2.7 s if a reset is needed).
  void update(uint32_t now);

  SensorState state() const { return state_; }
  // Latest sample, with the values of any part that has a fault flag set
  // replaced by NAN.
  const Readings &readings() const { return readings_; }
  const SensorFaults &faults() const { return faults_; }
  // Incremented for every new sample, so consumers can detect fresh data.
  uint32_t sampleCount() const { return sampleCount_; }
  // 0..100 progress of the warm-up phase.
  uint8_t warmupPercent(uint32_t now) const;
  // Seconds until the next start attempt while NotFound / Error.
  uint32_t retryInSeconds(uint32_t now) const;
  // True once PM values are within specification (30 s after start).
  bool pmSettled(uint32_t now) const;
  // Temperature without the offset compensation, read every 10 s; for the
  // reference-thermometer check. NAN if unknown.
  float rawTemperature() const { return rawTemperature_; }
  const char *serialNumber() const { return serial_; }
  const char *firmwareVersion() const { return firmware_; }
  const char *lastError() const { return lastError_; }

 private:
  void start(uint32_t now);
  bool configureAndStart(bool reset);
  void poll(uint32_t now);
  void readStatus(uint32_t now);
  void applyFaults();
  void fail(uint32_t now, const char *what, int16_t error);
  void enterRetry(uint32_t now, SensorState state);

  SensirionI2cSen66 sen66_;
  bool running_ = false;  // continuous measurement started
  bool present_ = false;  // answered during the current start attempt
  SensorState state_ = SensorState::Starting;
  Readings measured_;  // as read from the sensor
  Readings readings_;  // measured_ with faulted parts blanked
  SensorFaults faults_;
  SEN66DeviceStatus previousStatus_ = {};
  uint32_t speedWarningSinceMs_ = 0;
  bool speedWarningSeen_ = false;
  float rawTemperature_ = NAN;
  uint32_t sampleCount_ = 0;
  uint32_t stateSinceMs_ = 0;  // when the current state was entered
  uint32_t startedMs_ = 0;     // when continuous measurement started
  uint32_t nextActionMs_ = 0;  // next start attempt / poll time
  uint32_t lastSampleMs_ = 0;
  uint32_t lastStatusMs_ = 0;
  uint8_t consecutiveErrors_ = 0;
  uint8_t failedAttempts_ = 0;  // since the last stable run; sets the backoff
  // A plain stop/start keeps the VOC/NOx learning; a device reset is used
  // only after that has failed.
  bool resetNext_ = false;
  char serial_[32] = "";
  char firmware_[8] = "";
  char lastError_[48] = "";
};
