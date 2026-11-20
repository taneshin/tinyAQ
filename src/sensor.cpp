#include "sensor.h"

#include "config.h"

namespace {

// readMeasuredValuesAsIntegers() marks unknown values with the type's maximum.
constexpr uint16_t UNKNOWN_U16 = 0xFFFF;
constexpr int16_t UNKNOWN_I16 = 0x7FFF;

float scaled(uint16_t raw, float factor) {
  return raw == UNKNOWN_U16 ? NAN : raw / factor;
}

float scaled(int16_t raw, float factor) {
  return raw == UNKNOWN_I16 ? NAN : raw / factor;
}

bool allValid(const Readings &r) {
  return isValid(r.pm1) && isValid(r.pm25) && isValid(r.pm4) &&
         isValid(r.pm10) && isValid(r.humidity) && isValid(r.temperature) &&
         isValid(r.vocIndex) && isValid(r.noxIndex) && isValid(r.co2);
}

}  // namespace

void AirSensor::begin(TwoWire &wire) {
  sen66_.begin(wire, SEN66_I2C_ADDR_6B);
  state_ = SensorState::Starting;
  running_ = false;
  nextActionMs_ = millis();
}

void AirSensor::update(uint32_t now) {
  if ((int32_t)(now - nextActionMs_) < 0) {
    return;
  }
  if (running_) {
    poll(now);
  } else {
    start(now);
  }
}

void AirSensor::start(uint32_t now) {
  // A reset puts the sensor in a known idle state even if the MCU rebooted
  // while it was measuring, and doubles as the presence check. The driver
  // waits the 1.2 s reset time itself, so this blocks once per (re)start.
  int16_t error = sen66_.deviceReset();
  if (error != 0) {
    fail(now, "reset", error);
    return;
  }

  int8_t serial[sizeof(serial_)] = {0};
  error = sen66_.getSerialNumber(serial, sizeof(serial));
  if (error != 0) {
    fail(now, "serial", error);
    return;
  }
  memcpy(serial_, serial, sizeof(serial_));
  serial_[sizeof(serial_) - 1] = '\0';

  error = sen66_.startContinuousMeasurement();
  if (error != 0) {
    fail(now, "start", error);
    return;
  }
  now = millis();  // the reset above took a while
  Serial.printf("[sensor] SEN66 %s measuring\n", serial_);
  readings_ = Readings();
  faults_ = SensorFaults();
  consecutiveErrors_ = 0;
  lastError_[0] = '\0';
  running_ = true;
  state_ = SensorState::WarmingUp;
  stateSinceMs_ = now;
  lastSampleMs_ = now;
  lastStatusMs_ = now;
  nextActionMs_ = now + SENSOR_DATA_READY_POLL_MS;
}

void AirSensor::poll(uint32_t now) {
  nextActionMs_ = now + SENSOR_DATA_READY_POLL_MS;

  uint8_t padding = 0;
  bool ready = false;
  int16_t error = sen66_.getDataReady(padding, ready);
  if (error != 0) {
    fail(now, "data ready", error);
    return;
  }
  if (!ready) {
    if (now - lastSampleMs_ > SENSOR_STALL_TIMEOUT_MS) {
      fail(now, "no new data", 0);
    }
    return;
  }

  uint16_t pm1 = 0, pm25 = 0, pm4 = 0, pm10 = 0, co2 = 0;
  int16_t humidity = 0, temperature = 0, voc = 0, nox = 0;
  error = sen66_.readMeasuredValuesAsIntegers(pm1, pm25, pm4, pm10, humidity,
                                              temperature, voc, nox, co2);
  if (error != 0) {
    fail(now, "read", error);
    return;
  }

  readings_.pm1 = scaled(pm1, 10.0f);
  readings_.pm25 = scaled(pm25, 10.0f);
  readings_.pm4 = scaled(pm4, 10.0f);
  readings_.pm10 = scaled(pm10, 10.0f);
  readings_.humidity = scaled(humidity, 100.0f);
  readings_.temperature = scaled(temperature, 200.0f);
  readings_.vocIndex = scaled(voc, 10.0f);
  readings_.noxIndex = scaled(nox, 10.0f);
  readings_.co2 = co2 == UNKNOWN_U16 ? NAN : (float)co2;
  sampleCount_++;
  lastSampleMs_ = now;
  consecutiveErrors_ = 0;

  if (state_ == SensorState::WarmingUp &&
      (allValid(readings_) || now - stateSinceMs_ > SENSOR_WARMUP_MAX_MS)) {
    state_ = SensorState::Measuring;
    Serial.println("[sensor] warm-up done");
  }

  if (now - lastStatusMs_ >= SENSOR_STATUS_INTERVAL_MS) {
    lastStatusMs_ = now;
    readStatus();
  }
}

void AirSensor::readStatus() {
  SEN66DeviceStatus status;
  status.value = 0;
  // Read-and-clear so a fault that has gone away stops being shown; one that
  // persists is latched again before the next read.
  if (sen66_.readAndClearDeviceStatus(status) != 0) {
    return;  // not fatal; the next measurement read decides about errors
  }
  faults_.fan = status.fanError;
  faults_.fanSpeedWarning = status.fanSpeedWarning;
  faults_.rht = status.rhtError;
  faults_.gas = status.gasError;
  faults_.co2 = status.co22Error;
  faults_.pm = status.pmError;
  if (faults_.any() || faults_.fanSpeedWarning) {
    Serial.printf("[sensor] device status 0x%08lx\n",
                  (unsigned long)status.value);
  }
}

void AirSensor::fail(uint32_t now, const char *what, int16_t error) {
  char detail[32] = "timeout";
  if (error != 0) {
    errorToString(error, detail, sizeof(detail));
  }
  snprintf(lastError_, sizeof(lastError_), "%s: %s", what, detail);

  if (!running_) {
    // Never got as far as measuring: treat as absent and keep probing.
    if (state_ != SensorState::NotFound) {
      Serial.printf("[sensor] SEN66 not found (%s)\n", lastError_);
    }
    enterRetry(now, SensorState::NotFound);
    return;
  }

  consecutiveErrors_++;
  Serial.printf("[sensor] %s (%u/%u)\n", lastError_, consecutiveErrors_,
                SENSOR_MAX_CONSECUTIVE_ERRORS);
  if (consecutiveErrors_ >= SENSOR_MAX_CONSECUTIVE_ERRORS || error == 0) {
    enterRetry(now, SensorState::Error);
  }
}

void AirSensor::enterRetry(uint32_t now, SensorState state) {
  state_ = state;
  running_ = false;
  readings_ = Readings();  // never show or report stale values
  faults_ = SensorFaults();
  stateSinceMs_ = now;
  nextActionMs_ = now + SENSOR_RETRY_INTERVAL_MS;
}

uint8_t AirSensor::warmupPercent(uint32_t now) const {
  if (state_ != SensorState::WarmingUp) {
    return state_ == SensorState::Measuring ? 100 : 0;
  }
  uint32_t elapsed = now - stateSinceMs_;
  if (elapsed >= SENSOR_WARMUP_EXPECTED_MS) {
    return 99;  // values still missing; keep the bar just short of full
  }
  return (uint8_t)(elapsed * 100 / SENSOR_WARMUP_EXPECTED_MS);
}

uint32_t AirSensor::retryInSeconds(uint32_t now) const {
  if (state_ != SensorState::NotFound && state_ != SensorState::Error) {
    return 0;
  }
  int32_t remaining = (int32_t)(nextActionMs_ - now);
  return remaining > 0 ? (remaining + 999) / 1000 : 0;
}
