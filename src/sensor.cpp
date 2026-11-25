#include "sensor.h"

#include "config.h"

namespace {

// readMeasuredValuesAsIntegers() marks unknown values with the type's maximum.
constexpr uint16_t UNKNOWN_U16 = 0xFFFF;
constexpr int16_t UNKNOWN_I16 = 0x7FFF;

constexpr const char *kSen66ProductType = "00085300";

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
  const bool reset = resetNext_;
  present_ = false;

  // Start (and Device Reset) are only accepted in idle mode, and the sensor
  // keeps measuring when only the MCU restarts, so stop it first. This fails
  // harmlessly when the sensor is already idle. Unlike a reset, a stop keeps
  // the VOC/NOx learning and the temperature compensation's warm state.
  // The driver waits the 1.4 s stop time itself.
  sen66_.stopMeasurement();

  int16_t error = 0;
  if (reset) {
    // Escalation after a failed stop/start. Also restarts the VOC (about
    // 1 h) and NOx (about 6 h) learning.
    Serial.println("[sensor] device reset");
    error = sen66_.deviceReset();  // waits the 1.2 s reset time
    if (error != 0) {
      fail(now, "reset", error);
      return;
    }
  }

  // Doubles as the presence check.
  int8_t productType[32] = {0};
  error = sen66_.getProductType(productType, sizeof(productType));
  if (error != 0) {
    fail(now, "product", error);
    return;
  }
  productType[sizeof(productType) - 1] = '\0';
  present_ = true;

  uint8_t major = 0, minor = 0;
  error = sen66_.getVersion(major, minor);
  if (error != 0) {
    fail(now, "version", error);
    return;
  }
  snprintf(firmware_, sizeof(firmware_), "%u.%u", major, minor);

  int8_t serial[sizeof(serial_)] = {0};
  error = sen66_.getSerialNumber(serial, sizeof(serial));
  if (error != 0) {
    fail(now, "serial", error);
    return;
  }
  memcpy(serial_, serial, sizeof(serial_));
  serial_[sizeof(serial_) - 1] = '\0';

  // Volatile: lost on reset or power loss, so sent at every start. Sending
  // zeros also clears an offset left in the sensor by an earlier firmware.
  error = sen66_.setTemperatureOffsetParameters(
      (int16_t)lroundf(SENSOR_TEMP_OFFSET_C * 200.0f),
      (int16_t)lroundf(SENSOR_TEMP_SLOPE * 10000.0f), SENSOR_TEMP_TIME_CONSTANT_S,
      0);
  if (error != 0) {
    fail(now, "temp offset", error);
    return;
  }

  error = sen66_.startContinuousMeasurement();
  if (error != 0) {
    fail(now, "start", error);
    return;
  }
  now = millis();  // the stop above took a while
  Serial.printf("[sensor] SEN66 %s, product %s, firmware %s: measuring (%s)\n",
                serial_, (const char *)productType, firmware_,
                reset ? "after reset" : "stop/start");
  if (strcmp((const char *)productType, kSen66ProductType) != 0) {
    Serial.printf("[sensor] warning: product type is not %s (SEN66)\n",
                  kSen66ProductType);
  }
  measured_ = Readings();
  readings_ = Readings();
  faults_ = SensorFaults();
  previousStatus_.value = 0;
  speedWarningSeen_ = false;
  rawTemperature_ = NAN;
  consecutiveErrors_ = 0;
  lastError_[0] = '\0';
  running_ = true;
  state_ = SensorState::WarmingUp;
  stateSinceMs_ = now;
  startedMs_ = now;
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

  measured_.pm1 = scaled(pm1, 10.0f);
  measured_.pm25 = scaled(pm25, 10.0f);
  measured_.pm4 = scaled(pm4, 10.0f);
  measured_.pm10 = scaled(pm10, 10.0f);
  measured_.humidity = scaled(humidity, 100.0f);
  measured_.temperature = scaled(temperature, 200.0f);
  measured_.vocIndex = scaled(voc, 10.0f);
  measured_.noxIndex = scaled(nox, 10.0f);
  measured_.co2 = co2 == UNKNOWN_U16 ? NAN : (float)co2;
  sampleCount_++;
  lastSampleMs_ = now;
  consecutiveErrors_ = 0;

  if (state_ == SensorState::WarmingUp &&
      (allValid(measured_) || now - stateSinceMs_ > SENSOR_WARMUP_MAX_MS)) {
    state_ = SensorState::Measuring;
    Serial.println("[sensor] warm-up done");
  }

  if ((failedAttempts_ != 0 || resetNext_) && now - startedMs_ >= SENSOR_STABLE_MS) {
    failedAttempts_ = 0;
    resetNext_ = false;
    Serial.println("[sensor] stable again");
  }

  if (now - lastStatusMs_ >= SENSOR_STATUS_INTERVAL_MS) {
    lastStatusMs_ = now;
    readStatus(now);
  }
  applyFaults();
}

void AirSensor::readStatus(uint32_t now) {
  SEN66DeviceStatus status;
  status.value = 0;
  // Error flags stay set in the sensor until read-and-cleared, so a fault
  // since the last read is never missed.
  if (sen66_.readAndClearDeviceStatus(status) != 0) {
    return;  // not fatal; the next measurement read decides about errors
  }
  if (status.value != previousStatus_.value) {
    Serial.printf("[sensor] device status 0x%08lx\n", (unsigned long)status.value);
  }
  // Keep a fault until two reads in a row are clean, so a fault that the
  // sensor re-flags only now and then does not make values flicker.
  SEN66DeviceStatus held;
  held.value = status.value | previousStatus_.value;
  previousStatus_ = status;

  faults_.fan = held.fanError;
  faults_.rht = held.rhtError;
  faults_.gas = held.gasError;
  faults_.co2 = held.co22Error;  // bit 9; bit 12 (co21) is not used by the SEN66
  faults_.pm = held.pmError;

  // The speed warning is not sticky: it shows the fan's current state.
  faults_.fanSpeedWarning = status.fanSpeedWarning;
  if (!status.fanSpeedWarning) {
    speedWarningSeen_ = false;
  } else if (!speedWarningSeen_) {
    speedWarningSeen_ = true;
    speedWarningSinceMs_ = now;
  }
  bool checkPowerFan = speedWarningSeen_ &&
                       now - speedWarningSinceMs_ >= SENSOR_SPEED_WARNING_PERSIST_MS;
  if (checkPowerFan && !faults_.checkPowerFan) {
    Serial.println("[sensor] fan speed warning persists: check power supply and fan");
  }
  faults_.checkPowerFan = checkPowerFan;

  int16_t rawHumidity = 0, rawTemperature = 0;
  uint16_t rawVoc = 0, rawNox = 0, rawCo2 = 0;
  if (sen66_.readMeasuredRawValues(rawHumidity, rawTemperature, rawVoc, rawNox,
                                   rawCo2) == 0) {
    rawTemperature_ = scaled(rawTemperature, 200.0f);
  }
}

void AirSensor::applyFaults() {
  readings_ = measured_;
  if (faults_.fan) {
    readings_ = Readings();  // Sensirion: all values most likely wrong
    return;
  }
  if (faults_.pm) {
    readings_.pm1 = readings_.pm25 = readings_.pm4 = readings_.pm10 = NAN;
  }
  if (faults_.co2) {
    readings_.co2 = NAN;
  }
  if (faults_.gas) {
    readings_.vocIndex = readings_.noxIndex = NAN;
  }
  if (faults_.rht) {
    readings_.temperature = readings_.humidity = NAN;
  }
}

void AirSensor::fail(uint32_t now, const char *what, int16_t error) {
  char detail[32] = "timeout";
  if (error != 0) {
    errorToString(error, detail, sizeof(detail));
  }
  snprintf(lastError_, sizeof(lastError_), "%s: %s", what, detail);

  if (!running_) {
    // The start attempt failed: escalate to a device reset next time.
    resetNext_ = true;
    if (!present_) {
      if (state_ != SensorState::NotFound) {
        Serial.printf("[sensor] SEN66 not found (%s)\n", lastError_);
      }
      enterRetry(now, SensorState::NotFound);
    } else {
      Serial.printf("[sensor] start failed (%s)\n", lastError_);
      enterRetry(now, SensorState::Error);
    }
    return;
  }

  consecutiveErrors_++;
  Serial.printf("[sensor] %s (%u/%u)\n", lastError_, consecutiveErrors_,
                SENSOR_MAX_CONSECUTIVE_ERRORS);
  if (consecutiveErrors_ >= SENSOR_MAX_CONSECUTIVE_ERRORS || error == 0) {
    if (now - startedMs_ < SENSOR_STABLE_MS) {
      resetNext_ = true;  // the last (re)start did not hold
    }
    enterRetry(now, SensorState::Error);
  }
}

void AirSensor::enterRetry(uint32_t now, SensorState state) {
  uint32_t delayMs = SENSOR_RETRY_MIN_MS;
  for (uint8_t i = 0; i < failedAttempts_ && delayMs < SENSOR_RETRY_MAX_MS; i++) {
    delayMs *= 2;
  }
  if (delayMs > SENSOR_RETRY_MAX_MS) {
    delayMs = SENSOR_RETRY_MAX_MS;
  }
  if (failedAttempts_ < UINT8_MAX) {
    failedAttempts_++;
  }
  Serial.printf("[sensor] retry in %lu s%s\n", (unsigned long)(delayMs / 1000),
                resetNext_ ? " with a device reset" : "");

  state_ = state;
  running_ = false;
  measured_ = Readings();  // never show or report stale values
  readings_ = Readings();
  faults_ = SensorFaults();
  rawTemperature_ = NAN;
  stateSinceMs_ = now;
  nextActionMs_ = now + delayMs;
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

bool AirSensor::pmSettled(uint32_t now) const {
  return running_ && now - startedMs_ >= SENSOR_PM_STARTUP_MS;
}
