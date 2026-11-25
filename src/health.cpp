#include "health.h"

#include <Arduino.h>
#include <Preferences.h>

#include "config.h"

namespace {

constexpr const char *kNamespace = "tinyaq";
constexpr const char *kKey = "health";
constexpr uint16_t kStoredVersion = 1;
// A sample gap longer than this (sensor restart) is not counted as exposure.
constexpr uint32_t kMaxSampleGapMs = 2000;

struct Stored {
  uint16_t version;
  HealthStats stats;
};

const char *const kFaultNames[kFaultKindCount] = {"fan", "power/fan", "PM", "CO2",
                                                  "gas", "RH/T"};

const char *warningName(HumidityWarning w) {
  switch (w) {
    case HumidityWarning::None: return "none";
    case HumidityWarning::High: return "over 80 %RH for more than 1 h";
    case HumidityWarning::VeryHigh: return "over 90 %RH";
    case HumidityWarning::Condensing: return "over 95 %RH, readings suspect";
  }
  return "";
}

// Adds `ms` to a seconds counter, carrying the sub-second rest.
bool addTime(uint32_t &seconds, uint32_t &remainderMs, uint32_t ms) {
  remainderMs += ms;
  if (remainderMs < 1000) {
    return false;
  }
  seconds += remainderMs / 1000;
  remainderMs %= 1000;
  return true;
}

}  // namespace

void SensorHealth::begin() {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    Serial.println("[health] cannot open flash storage; counters start at 0");
    return;
  }
  Stored stored;
  if (prefs.getBytesLength(kKey) == sizeof(stored) &&
      prefs.getBytes(kKey, &stored, sizeof(stored)) == sizeof(stored) &&
      stored.version == kStoredVersion) {
    stats_ = stored.stats;
  }
  prefs.end();
  Serial.printf("[health] %lu h at 80+ %%RH, %lu h at 90+ %%RH, %lu faults so far\n",
                (unsigned long)(stats_.secondsHighRh / 3600),
                (unsigned long)(stats_.secondsVeryHighRh / 3600),
                (unsigned long)stats_.totalFaults());
}

void SensorHealth::update(uint32_t now, const Readings &readings,
                          const SensorFaults &faults, uint32_t sampleCount) {
  countFaults(faults);
  if (sampleCount != lastSampleCount_) {
    uint32_t gap = now - lastSampleMs_;
    uint32_t dt = haveSample_ && gap <= kMaxSampleGapMs ? gap : 0;
    haveSample_ = true;
    lastSampleCount_ = sampleCount;
    lastSampleMs_ = now;
    trackHumidity(dt, readings.humidity);
  }
  saveIfDue(now);
}

void SensorHealth::trackHumidity(uint32_t dtMs, float rh) {
  HumidityWarning before = warning_;
  if (!isValid(rh)) {
    // Unknown (sensor fault or restart): no warning without a reading.
    inHighRun_ = veryHigh_ = condensing_ = false;
    highRunSeconds_ = runRemainderMs_ = 0;
    warning_ = HumidityWarning::None;
  } else {
    // Warnings start at the threshold and end a little below it, so a
    // reading hovering around a threshold does not make them flicker.
    const float h = HUMIDITY_HYSTERESIS_RH;
    condensing_ = rh >= HUMIDITY_CONDENSING_RH ||
                  (condensing_ && rh >= HUMIDITY_CONDENSING_RH - h);
    veryHigh_ = rh >= HUMIDITY_VERY_HIGH_RH ||
                (veryHigh_ && rh >= HUMIDITY_VERY_HIGH_RH - h);
    inHighRun_ = rh >= HUMIDITY_HIGH_RH || (inHighRun_ && rh >= HUMIDITY_HIGH_RH - h);
    if (inHighRun_) {
      addTime(highRunSeconds_, runRemainderMs_, dtMs);
    } else {
      highRunSeconds_ = runRemainderMs_ = 0;
    }

    if (rh >= HUMIDITY_HIGH_RH) {
      dirty_ |= addTime(stats_.secondsHighRh, highRemainderMs_, dtMs);
    }
    if (rh >= HUMIDITY_VERY_HIGH_RH) {
      dirty_ |= addTime(stats_.secondsVeryHighRh, veryHighRemainderMs_, dtMs);
    }

    if (condensing_) {
      warning_ = HumidityWarning::Condensing;
    } else if (veryHigh_) {
      warning_ = HumidityWarning::VeryHigh;
    } else if (highRunSeconds_ > HUMIDITY_HIGH_WARNING_S) {
      warning_ = HumidityWarning::High;
    } else {
      warning_ = HumidityWarning::None;
    }
  }
  if (warning_ != before) {
    Serial.printf("[health] humidity warning: %s\n", warningName(warning_));
  }
}

void SensorHealth::countFaults(const SensorFaults &faults) {
  for (uint8_t i = 0; i < kFaultKindCount; i++) {
    bool active = faultActive(faults, (FaultKind)i);
    if (active && !wasActive_[i]) {
      if (stats_.faultCounts[i] < UINT16_MAX) {
        stats_.faultCounts[i]++;
      }
      dirty_ = true;
      faultUnsaved_ = true;
      Serial.printf("[health] %s fault (%u so far)\n", kFaultNames[i],
                    stats_.faultCounts[i]);
    }
    wasActive_[i] = active;
  }
}

void SensorHealth::saveIfDue(uint32_t now) {
  if (!dirty_) {
    return;
  }
  // Flash wears with every write: save hourly, or after a new fault (which
  // may come with a power problem) once at least 10 min have passed.
  uint32_t since = now - lastSaveMs_;
  if (since < HEALTH_SAVE_INTERVAL_MS &&
      !(faultUnsaved_ && since >= HEALTH_FAULT_SAVE_INTERVAL_MS)) {
    return;
  }
  lastSaveMs_ = now;
  dirty_ = false;
  faultUnsaved_ = false;

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return;
  }
  Stored stored;
  stored.version = kStoredVersion;
  stored.stats = stats_;
  if (prefs.putBytes(kKey, &stored, sizeof(stored)) != sizeof(stored)) {
    Serial.println("[health] saving the counters failed");
  }
  prefs.end();
}
