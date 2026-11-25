#include "zigbee_link.h"

#ifndef ZIGBEE_MODE_ED
#error "Build with -DZIGBEE_MODE_ED (set in platformio.ini)"
#endif

#include <Zigbee.h>
#include <esp_arduino_version.h>

#include <atomic>

#include "config.h"

// The steering gate below depends on how this version of the library
// commissions (ZigbeeCore.cpp: esp_zb_app_signal_handler). Re-check it before
// moving to another core.
#if ESP_ARDUINO_VERSION != ESP_ARDUINO_VERSION_VAL(3, 3, 12)
#error "Re-check the Zigbee steering gate in zigbee_link.cpp against this core's Zigbee library"
#endif

namespace {

// Network steering (looking for a network to join) is only allowed while
// the user asked to pair. Written by the loop task, read by the Zigbee task.
std::atomic<bool> steeringAllowed{false};

}  // namespace

// The library starts network steering on its own whenever no network is
// stored: at boot, and again a second after every failed attempt, with no way
// to stop it. Every such call goes through
// esp_zb_bdb_start_top_level_commissioning(), which the linker redirects here
// (-Wl,--wrap in platformio.ini), so an unpaired device stays off until the
// user pairs it. Initialisation, which also rejoins a paired device's stored
// network, always passes. Only the library calls this function, from the
// Zigbee task; the return value is ignored or only logged there.
extern "C" esp_err_t __real_esp_zb_bdb_start_top_level_commissioning(uint8_t mode_mask);
extern "C" esp_err_t __wrap_esp_zb_bdb_start_top_level_commissioning(uint8_t mode_mask) {
  if ((mode_mask & ESP_ZB_BDB_MODE_NETWORK_STEERING) && !steeringAllowed) {
    return ESP_OK;
  }
  return __real_esp_zb_bdb_start_top_level_commissioning(mode_mask);
}

namespace {

// ZigbeeAnalog::setAnalogInputReporting() stores the reportable change as an
// integer, but Present Value is a single-precision float, so the stack would
// read the delta as a denormal and report every tiny change. Encode it as a
// float the way the core's own PM2.5 and CO2 endpoints do.
class AnalogSensorEP : public ZigbeeAnalog {
 public:
  using ZigbeeAnalog::ZigbeeAnalog;

  bool setInputReporting(uint16_t minInterval, uint16_t maxInterval, float delta) {
    esp_zb_zcl_reporting_info_t info;
    memset(&info, 0, sizeof(info));
    info.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_SRV;
    info.ep = _endpoint;
    info.cluster_id = ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT;
    info.cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE;
    info.attr_id = ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID;
    info.u.send_info.min_interval = minInterval;
    info.u.send_info.max_interval = maxInterval;
    info.u.send_info.def_min_interval = minInterval;
    info.u.send_info.def_max_interval = maxInterval;
    memcpy(&info.u.send_info.delta.s32, &delta, sizeof(float));
    info.dst.profile_id = ESP_ZB_AF_HA_PROFILE_ID;
    info.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;
    return setClusterReporting(&info);
  }
};

// The library's temperature and humidity setters cannot write the ZCL
// invalid values (0x8000, 0xFFFF) and truncate instead of rounding.
class ClimateEP : public ZigbeeTempSensor {
 public:
  using ZigbeeTempSensor::ZigbeeTempSensor;

  bool writeTemperature(float celsius) {
    int16_t value = isValid(celsius) ? (int16_t)lroundf(celsius * 100.0f) : INT16_MIN;
    return setClusterAttribute(ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT,
                               ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
                               ESP_ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID,
                               &value) == ESP_ZB_ZCL_STATUS_SUCCESS;
  }

  bool writeHumidity(float rh) {
    uint16_t value = isValid(rh) ? (uint16_t)lroundf(rh * 100.0f) : UINT16_MAX;
    return setClusterAttribute(ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
                               ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
                               ESP_ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID,
                               &value) == ESP_ZB_ZCL_STATUS_SUCCESS;
  }
};

ClimateEP zbClimate(ZB_EP_TEMP_HUMIDITY);
ZigbeeCarbonDioxideSensor zbCo2(ZB_EP_CO2);
ZigbeePM25Sensor zbPm25(ZB_EP_PM25);
AnalogSensorEP zbPm1(ZB_EP_PM1);
AnalogSensorEP zbPm10(ZB_EP_PM10);
AnalogSensorEP zbVoc(ZB_EP_VOC);
AnalogSensorEP zbNox(ZB_EP_NOX);
ZigbeeBinary zbSuspect(ZB_EP_SUSPECT);

bool reportingConfigured = false;
bool pairing = false;  // the pairing window is open
uint32_t pairingUntilMs = 0;
uint32_t lastPushMs = 0;
volatile uint32_t identifyUntilMs = 0;

// One reported attribute. CO2, PM and the Analog Inputs are floats, whose
// ZCL invalid value is NaN; the setters pass NAN through unchanged.
struct Channel {
  bool (*write)(float value);  // NAN writes the ZCL invalid value
  bool (*report)();
  bool reportEveryChange;      // on/off values: report each change at once
  float sent = NAN;            // last value written
  bool written = false;
  bool reportDue = false;
  uint32_t lastReportMs = 0;
  bool recovered = false;          // came back from unknown at recoveredMs
  uint32_t recoveredMs = 0;        // see ZB_REPORT_RECOVERY_MS
};

enum ChannelId : uint8_t {
  kTemperature, kHumidity, kCo2, kPm25, kPm1, kPm10, kVoc, kNox, kSuspect, kChannelCount
};

Channel channels[kChannelCount] = {
    {[](float v) { return zbClimate.writeTemperature(v); }, [] { return zbClimate.reportTemperature(); }, false},
    {[](float v) { return zbClimate.writeHumidity(v); }, [] { return zbClimate.reportHumidity(); }, false},
    {[](float v) { return zbCo2.setCarbonDioxide(v); }, [] { return zbCo2.report(); }, false},
    {[](float v) { return zbPm25.setPM25(v); }, [] { return zbPm25.report(); }, false},
    {[](float v) { return zbPm1.setAnalogInput(v); }, [] { return zbPm1.reportAnalogInput(); }, false},
    {[](float v) { return zbPm10.setAnalogInput(v); }, [] { return zbPm10.reportAnalogInput(); }, false},
    {[](float v) { return zbVoc.setAnalogInput(v); }, [] { return zbVoc.reportAnalogInput(); }, false},
    {[](float v) { return zbNox.setAnalogInput(v); }, [] { return zbNox.reportAnalogInput(); }, false},
    {[](float v) { return zbSuspect.setBinaryInput(v != 0.0f); }, [] { return zbSuspect.reportBinaryInput(); }, true},
};

void onIdentify(uint16_t seconds) {
  // Runs in the Zigbee task; only touch a plain word.
  identifyUntilMs = seconds == 0 ? 0 : millis() + seconds * 1000UL;
}

void setupAnalog(AnalogSensorEP &ep, const char *description, float max,
                 float resolution) {
  ep.addAnalogInput();
  // Application type "other": there is no BACnet type for ug/m3 or an index,
  // and the default (temperature) would make ZHA show these in degC.
  ep.setAnalogInputApplication(
      ESP_ZB_ZCL_AI_SET_APP_TYPE_WITH_ID(ESP_ZB_ZCL_AI_APP_TYPE_OTHER, 0xFFFF));
  ep.setAnalogInputDescription(description);
  ep.setAnalogInputResolution(resolution);
  ep.setAnalogInputMinMax(0, max);
}

float round1(float v) { return roundf(v * 10.0f) / 10.0f; }

// Writes `value` (NAN = unknown) if it differs from what was last written.
void push(Channel &c, float value, uint32_t now) {
  bool valid = isValid(value);
  bool validityChanged = !c.written || valid != isValid(c.sent);
  if (validityChanged || (valid && value != c.sent)) {
    if (!c.write(value)) {
      return;
    }
    // The stack reports on its own once a value moves by the reportable
    // change, which a change to or from NaN never does. Report those (and
    // on/off changes, and changes soon after a value came back) explicitly,
    // at most once per minimum interval.
    bool recovering = c.recovered && now - c.recoveredMs < ZB_REPORT_RECOVERY_MS;
    if (validityChanged || c.reportEveryChange || recovering) {
      c.reportDue = true;
    }
    if (validityChanged) {
      c.recovered = valid && c.written;
      c.recoveredMs = now;
    }
    c.sent = value;
    c.written = true;
  }
  if (c.reportDue && now - c.lastReportMs >= ZB_REPORT_MIN_S * 1000UL) {
    c.report();  // best effort; the periodic report follows anyway
    c.reportDue = false;
    c.lastReportMs = now;
  }
}

void configureReporting() {
  zbClimate.setReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_TEMP_C);
  zbClimate.setHumidityReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_HUMIDITY);
  zbCo2.setReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_CO2_PPM);
  zbPm25.setReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_PM);
  zbPm1.setInputReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_PM);
  zbPm10.setInputReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_PM);
  zbVoc.setInputReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_INDEX);
  zbNox.setInputReporting(ZB_REPORT_MIN_S, ZB_REPORT_MAX_S, ZB_REPORT_DELTA_INDEX);
}

}  // namespace

void ZigbeeLink::begin() {
  ZigbeeEP *all[] = {&zbClimate, &zbCo2, &zbPm25, &zbPm1,
                     &zbPm10,    &zbVoc, &zbNox,  &zbSuspect};
  for (ZigbeeEP *ep : all) {
    ep->setManufacturerAndModel(ZIGBEE_MANUFACTURER, ZIGBEE_MODEL);
  }
  zbClimate.setPowerSource(ZB_POWER_SOURCE_MAINS);
  zbClimate.onIdentify(onIdentify);

  // SEN66 operating ranges.
  zbClimate.setMinMaxValue(-10, 50);
  zbClimate.setTolerance(0.45f);
  zbClimate.addHumiditySensor(0, 100, 4.5f);
  zbCo2.setMinMaxValue(0, 40000);
  zbPm25.setMinMaxValue(0, 1000);
  setupAnalog(zbPm1, "PM1.0", 1000, 0.1f);
  setupAnalog(zbPm10, "PM10", 1000, 0.1f);
  setupAnalog(zbVoc, "VOC index", 500, 1);
  setupAnalog(zbNox, "NOx index", 500, 1);
  zbSuspect.addBinaryInput();
  zbSuspect.setBinaryInputDescription("Readings suspect");

  for (ZigbeeEP *ep : all) {
    Zigbee.addEndpoint(ep);
  }

  // Returns at once when no network is stored (steering is held back, see
  // above). A paired device returns once it has rejoined, or after the
  // library's 30 s timeout; it keeps trying in the background then, so the
  // monitor works without its coordinator.
  if (!Zigbee.begin(ZIGBEE_END_DEVICE)) {
    Serial.println("[zigbee] failed to start or to rejoin");
  } else if (!Zigbee.connected()) {
    Serial.printf("[zigbee] off (not paired); hold the button %lu s to pair\n",
                  (unsigned long)(BUTTON_HOLD_MS / 1000));
  }
}

void ZigbeeLink::pair(uint32_t now) {
  ZigbeeState s = state();
  if (s != ZigbeeState::Off && s != ZigbeeState::Pairing) {
    return;
  }
  pairingUntilMs = now + ZB_PAIRING_WINDOW_MS;
  if (pairing) {
    Serial.println("[zigbee] pairing time restarted");
    return;
  }
  pairing = true;
  steeringAllowed = true;
  esp_zb_lock_acquire(portMAX_DELAY);
  esp_err_t err =
      __real_esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_NETWORK_STEERING);
  esp_zb_lock_release();
  // An error means steering is still busy (e.g. the last attempt of an
  // earlier pairing); the library retries when it ends, which now passes.
  Serial.printf("[zigbee] pairing for %lu s%s\n", (unsigned long)(ZB_PAIRING_WINDOW_MS / 1000),
                err == ESP_OK ? "" : " (steering busy, retrying)");
}

void ZigbeeLink::forget() {
  Serial.println("[zigbee] leaving the network and forgetting it");
  if (Zigbee.connected()) {
    // Tells the coordinator the device is leaving; the stack then signals the
    // leave, on which the library erases the Zigbee settings and reboots.
    esp_zb_lock_acquire(portMAX_DELAY);
    esp_zb_bdb_reset_via_local_action();
    esp_zb_lock_release();
    delay(ZB_LEAVE_TIMEOUT_MS);
    Serial.println("[zigbee] leave not confirmed, erasing anyway");
  }
  if (Zigbee.initialized()) {
    Zigbee.factoryReset(true);  // erases the zb_storage partition and reboots
  }
  esp_restart();
}

void ZigbeeLink::update(uint32_t now, const Readings &r, bool suspect) {
  if (pairing && Zigbee.connected()) {
    pairing = false;
    steeringAllowed = false;
  } else if (pairing && (int32_t)(now - pairingUntilMs) >= 0) {
    // Held back by the gate, the library's next retry ends the search; the
    // cancel stops an attempt that is under way.
    pairing = false;
    steeringAllowed = false;
    esp_zb_lock_acquire(portMAX_DELAY);
    esp_zb_bdb_cancel_steering();
    esp_zb_lock_release();
    Serial.println("[zigbee] no network found, pairing stopped");
  }

  if (!Zigbee.connected()) {
    return;
  }
  if (!reportingConfigured) {
    configureReporting();
    reportingConfigured = true;
    Serial.println("[zigbee] joined");
  }
  if (now - lastPushMs < ZB_UPDATE_INTERVAL_MS) {
    return;
  }
  lastPushMs = now;

  // Round to the resolution users see so sensor noise below it does not
  // turn into attribute churn.
  const float values[kChannelCount] = {
      round1(r.temperature), round1(r.humidity), roundf(r.co2),
      round1(r.pm25),        round1(r.pm1),      round1(r.pm10),
      roundf(r.vocIndex),    roundf(r.noxIndex), suspect ? 1.0f : 0.0f,
  };
  for (uint8_t i = 0; i < kChannelCount; i++) {
    push(channels[i], values[i], now);
  }
}

ZigbeeState ZigbeeLink::state() const {
  if (Zigbee.connected()) {
    return ZigbeeState::Joined;
  }
  if (!Zigbee.started()) {
    return ZigbeeState::Failed;
  }
  // Started but not joined: only a device without a stored network gets
  // here (the library marks a paired device started once it has rejoined).
  return pairing ? ZigbeeState::Pairing : ZigbeeState::Off;
}

ZigbeeHoldAction ZigbeeLink::holdAction() const {
  ZigbeeState s = state();
  return s == ZigbeeState::Off || s == ZigbeeState::Pairing ? ZigbeeHoldAction::Pair
                                                            : ZigbeeHoldAction::Forget;
}

uint32_t ZigbeeLink::pairingSecondsLeft(uint32_t now) const {
  int32_t left = (int32_t)(pairingUntilMs - now);
  return pairing && left > 0 ? ((uint32_t)left + 999) / 1000 : 0;
}

bool ZigbeeLink::identifying(uint32_t now) const {
  uint32_t until = identifyUntilMs;
  return until != 0 && (int32_t)(until - now) > 0;
}
