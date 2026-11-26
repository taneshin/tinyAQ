#include "zigbee_link.h"

#ifndef ZIGBEE_MODE_ZCZR
#error "Build with -DZIGBEE_MODE_ZCZR (set in platformio.ini)"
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
// user pairs it. Initialisation, which also brings a paired router back onto
// its stored network, always passes. Only the library calls this function,
// from the Zigbee task; the return value is ignored or only logged there.
//
// Two router specifics are held back for good:
// - Network formation. A router given this mode starts a network of its
//   own (distributed security) instead of joining one. The library only asks
//   for it as a coordinator, but a router must never do it.
// - Steering while joined. On a network, steering opens it for new devices
//   (Mgmt_Permit_Joining for 180 s); the device must leave that to the
//   coordinator. Steering only runs to join, during the pairing window.
// The stack's own rejoin of a stored network (e.g. after a missed network key
// or channel change) does not come through here and is not affected.
extern "C" esp_err_t __real_esp_zb_bdb_start_top_level_commissioning(uint8_t mode_mask);
extern "C" esp_err_t __wrap_esp_zb_bdb_start_top_level_commissioning(uint8_t mode_mask) {
  uint8_t heldBack = ESP_ZB_BDB_MODE_NETWORK_FORMATION;
  if (!steeringAllowed || esp_zb_bdb_dev_joined()) {
    heldBack |= ESP_ZB_BDB_MODE_NETWORK_STEERING;
  }
  uint8_t allowed = mode_mask & ~heldBack;
  // Initialisation is mode 0, so an emptied request must not go on as one.
  if (allowed == 0 && (mode_mask & heldBack) != 0) {
    return ESP_OK;
  }
  return __real_esp_zb_bdb_start_top_level_commissioning(allowed);
}

namespace {

// BACnet engineering units (Analog Input EngineeringUnits attribute).
constexpr uint16_t kUnitsMicrogramsPerCubicMeter = 219;
constexpr uint16_t kUnitsNone = 95;

// An Analog Input endpoint (Basic, Identify, Analog Input) for a value that
// has no standard cluster. Built here rather than with ZigbeeAnalog, which
// always adds an ApplicationType attribute: ZHA takes the unit from
// ApplicationType whenever it is present and ignores EngineeringUnits, and
// no application type stands for ug/m3 or an index.
class AnalogInputEP : public ZigbeeEP {
 public:
  explicit AnalogInputEP(uint8_t endpoint) : ZigbeeEP(endpoint) {
    _device_id = ESP_ZB_HA_SIMPLE_SENSOR_DEVICE_ID;
    _cluster_list = esp_zb_zcl_cluster_list_create();
    esp_zb_cluster_list_add_basic_cluster(_cluster_list, esp_zb_basic_cluster_create(NULL),
                                          ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_identify_cluster(_cluster_list, esp_zb_identify_cluster_create(NULL),
                                             ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    _ep_config = {.endpoint = _endpoint,
                  .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,
                  .app_device_id = ESP_ZB_HA_SIMPLE_SENSOR_DEVICE_ID,
                  .app_device_version = 0};
  }

  // `resolution` is the smallest step the value takes; ZHA shows as many
  // decimals as it has.
  bool addInput(const char *description, uint16_t units, float resolution, float max) {
    esp_zb_analog_input_cluster_cfg_t cfg = {
        .out_of_service = false, .present_value = NAN, .status_flags = 0};
    esp_zb_attribute_list_t *cluster = esp_zb_analog_input_cluster_create(&cfg);
    char zclDescription[ZB_MAX_NAME_LENGTH + 2];
    size_t length = strnlen(description, ZB_MAX_NAME_LENGTH);
    zclDescription[0] = (char)length;  // ZCL strings start with their length
    memcpy(zclDescription + 1, description, length);
    zclDescription[length + 1] = '\0';
    float min = 0;
    return esp_zb_analog_input_cluster_add_attr(
               cluster, ESP_ZB_ZCL_ATTR_ANALOG_INPUT_DESCRIPTION_ID, zclDescription) == ESP_OK &&
           esp_zb_analog_input_cluster_add_attr(
               cluster, ESP_ZB_ZCL_ATTR_ANALOG_INPUT_ENGINEERING_UNITS_ID, &units) == ESP_OK &&
           esp_zb_analog_input_cluster_add_attr(
               cluster, ESP_ZB_ZCL_ATTR_ANALOG_INPUT_RESOLUTION_ID, &resolution) == ESP_OK &&
           esp_zb_analog_input_cluster_add_attr(
               cluster, ESP_ZB_ZCL_ATTR_ANALOG_INPUT_MIN_PRESENT_VALUE_ID, &min) == ESP_OK &&
           esp_zb_analog_input_cluster_add_attr(
               cluster, ESP_ZB_ZCL_ATTR_ANALOG_INPUT_MAX_PRESENT_VALUE_ID, &max) == ESP_OK &&
           esp_zb_cluster_list_add_analog_input_cluster(_cluster_list, cluster,
                                                        ESP_ZB_ZCL_CLUSTER_SERVER_ROLE) == ESP_OK;
  }

  bool write(float value) {
    return setClusterAttribute(ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
                               ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID,
                               &value) == ESP_ZB_ZCL_STATUS_SUCCESS;
  }

  bool report() {
    esp_zb_zcl_report_attr_cmd_t cmd = {};
    cmd.zcl_basic_cmd.src_endpoint = _endpoint;
    cmd.address_mode = ESP_ZB_APS_ADDR_MODE_DST_ADDR_ENDP_NOT_PRESENT;  // to the bindings
    cmd.clusterID = ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT;
    cmd.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_CLI;
    cmd.attributeID = ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID;
    return reportClusterAttribute(&cmd);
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
AnalogInputEP zbPm1(ZB_EP_PM1);
AnalogInputEP zbPm10(ZB_EP_PM10);
AnalogInputEP zbVoc(ZB_EP_VOC);
AnalogInputEP zbNox(ZB_EP_NOX);
ZigbeeBinary zbSuspect(ZB_EP_SUSPECT);

bool joinLogged = false;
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
    {[](float v) { return zbPm1.write(v); }, [] { return zbPm1.report(); }, false},
    {[](float v) { return zbPm10.write(v); }, [] { return zbPm10.report(); }, false},
    {[](float v) { return zbVoc.write(v); }, [] { return zbVoc.report(); }, false},
    {[](float v) { return zbNox.write(v); }, [] { return zbNox.report(); }, false},
    {[](float v) { return zbSuspect.setBinaryInput(v != 0.0f); }, [] { return zbSuspect.reportBinaryInput(); }, true},
};

void onIdentify(uint16_t seconds) {
  // Runs in the Zigbee task; only touch a plain word.
  identifyUntilMs = seconds == 0 ? 0 : millis() + seconds * 1000UL;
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

// How the stack stores a reportable change: in the attribute's own type.
enum class DeltaType : uint8_t { S16, U16, F32 };

// A measurement the stack reports by itself, and the device's reportable
// change for it in the attribute's own units.
struct ReportedAttr {
  const char *name;  // for the log
  uint8_t endpoint;
  uint16_t cluster;
  uint16_t attr;
  DeltaType type;
  float delta;
};

const ReportedAttr kReportedAttrs[] = {
    // 0.01 degC and 0.01 %RH steps
    {"temperature", ZB_EP_TEMP_HUMIDITY, ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT,
     ESP_ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID, DeltaType::S16, ZB_REPORT_DELTA_TEMP_C * 100},
    {"humidity", ZB_EP_TEMP_HUMIDITY, ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
     ESP_ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID, DeltaType::U16, ZB_REPORT_DELTA_HUMIDITY * 100},
    // A fraction: ppm / 1e6
    {"CO2", ZB_EP_CO2, ESP_ZB_ZCL_CLUSTER_ID_CARBON_DIOXIDE_MEASUREMENT,
     ESP_ZB_ZCL_ATTR_CARBON_DIOXIDE_MEASUREMENT_MEASURED_VALUE_ID, DeltaType::F32,
     ZB_REPORT_DELTA_CO2_PPM / 1e6f},
    {"PM2.5", ZB_EP_PM25, ESP_ZB_ZCL_CLUSTER_ID_PM2_5_MEASUREMENT,
     ESP_ZB_ZCL_ATTR_PM2_5_MEASUREMENT_MEASURED_VALUE_ID, DeltaType::F32, ZB_REPORT_DELTA_PM},
    {"PM1.0", ZB_EP_PM1, ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT,
     ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID, DeltaType::F32, ZB_REPORT_DELTA_PM},
    {"PM10", ZB_EP_PM10, ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT,
     ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID, DeltaType::F32, ZB_REPORT_DELTA_PM},
    {"VOC index", ZB_EP_VOC, ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT,
     ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID, DeltaType::F32, ZB_REPORT_DELTA_INDEX},
    {"NOx index", ZB_EP_NOX, ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT,
     ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID, DeltaType::F32, ZB_REPORT_DELTA_INDEX},
};
constexpr size_t kReportedAttrCount = sizeof(kReportedAttrs) / sizeof(kReportedAttrs[0]);

// Maximum interval meaning "do not report" (ZCL).
constexpr uint16_t kReportingOff = 0xFFFF;

float deltaOf(const esp_zb_zcl_reporting_info_t &info, DeltaType type) {
  switch (type) {
    case DeltaType::S16: return info.u.send_info.delta.s16;
    case DeltaType::U16: return info.u.send_info.delta.u16;
    case DeltaType::F32: return info.u.send_info.delta.f32;
  }
  return 0;
}

void setDelta(esp_zb_zcl_reporting_info_t &info, DeltaType type, float delta) {
  info.u.send_info.delta.u32 = 0;
  switch (type) {
    case DeltaType::S16: info.u.send_info.delta.s16 = (int16_t)lroundf(delta); break;
    case DeltaType::U16: info.u.send_info.delta.u16 = (uint16_t)lroundf(delta); break;
    case DeltaType::F32: info.u.send_info.delta.f32 = delta; break;
  }
}

// The device's reportable change as the stack stores it (integers rounded),
// so comparing it with a stored one is exact.
float storedDelta(const ReportedAttr &a) {
  esp_zb_zcl_reporting_info_t info = {};
  setDelta(info, a.type, a.delta);
  return deltaOf(info, a.type);
}

// The device's reporting settings (ZB_REPORT_*) are a floor. An attribute
// nobody has configured gets them as they are. A coordinator may configure
// faster reporting or smaller reportable changes, but not slower: a longer
// minimum interval or a larger reportable change is brought back to the
// device's (ZHA sets a 30 s minimum during pairing). The maximum interval,
// and a coordinator turning reporting off, are left as configured; so is a
// maximum interval no longer than ZB_REPORT_MIN_S, whose periodic reports
// are frequent enough. Runs every update, so a coordinator's
// (re)configuration is caught within a second.
void enforceReportingFloor() {
  enum class Outcome : uint8_t { Unchanged, Defaulted, Raised, Failed };
  struct Result {
    Outcome outcome = Outcome::Unchanged;
    uint16_t fromMin = 0, toMin = 0;
    float fromDelta = 0, toDelta = 0;
  } results[kReportedAttrCount];
  static uint32_t failureLogged = 0;  // bit per attribute: log a failure once

  esp_zb_lock_acquire(portMAX_DELAY);
  for (size_t i = 0; i < kReportedAttrCount; i++) {
    const ReportedAttr &a = kReportedAttrs[i];
    Result &r = results[i];
    esp_zb_zcl_attr_location_info_t where = {};
    where.endpoint_id = a.endpoint;
    where.cluster_id = a.cluster;
    where.cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE;
    where.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;
    where.attr_id = a.attr;
    const esp_zb_zcl_reporting_info_t *current = esp_zb_zcl_find_reporting_info(where);

    esp_zb_zcl_reporting_info_t info;
    if (current != nullptr) {
      info = *current;  // keeps the destination and the last reported value
    } else {
      memset(&info, 0, sizeof(info));
      info.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_SRV;  // we send the reports
      info.ep = a.endpoint;
      info.cluster_id = a.cluster;
      info.cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE;
      info.attr_id = a.attr;
      info.dst.profile_id = ESP_ZB_AF_HA_PROFILE_ID;
      info.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;
    }
    auto &send = info.u.send_info;

    // The stack's own default entry (no periodic report, any change) means
    // nobody has configured this attribute yet.
    r.fromMin = send.min_interval;
    r.fromDelta = deltaOf(info, a.type);
    if (current == nullptr || (send.max_interval == 0 && send.delta.u32 == 0)) {
      send.min_interval = ZB_REPORT_MIN_S;
      send.max_interval = ZB_REPORT_MAX_S;
      setDelta(info, a.type, a.delta);
      r.outcome = Outcome::Defaulted;
    } else {
      bool periodicEnough = send.max_interval != 0 && send.max_interval <= ZB_REPORT_MIN_S;
      bool slow = send.min_interval > ZB_REPORT_MIN_S;
      bool coarse = r.fromDelta > storedDelta(a);
      if (send.max_interval == kReportingOff || periodicEnough || (!slow && !coarse)) {
        continue;
      }
      if (slow) {
        send.min_interval = ZB_REPORT_MIN_S;
      }
      if (coarse) {
        setDelta(info, a.type, a.delta);
      }
      r.outcome = Outcome::Raised;
    }
    r.toMin = send.min_interval;
    r.toDelta = deltaOf(info, a.type);
    // zb_zcl_put_reporting_info() takes the intervals from the def_ fields.
    send.def_min_interval = send.min_interval;
    send.def_max_interval = send.max_interval;
    if (esp_zb_zcl_update_reporting_info(&info) != ESP_OK) {
      r.outcome = Outcome::Failed;
    }
  }
  esp_zb_lock_release();

  // Changes are in the attribute's raw units (0.01 degC, ppm / 1e6, ...).
  for (size_t i = 0; i < kReportedAttrCount; i++) {
    const Result &r = results[i];
    const char *name = kReportedAttrs[i].name;
    switch (r.outcome) {
      case Outcome::Unchanged: break;
      case Outcome::Defaulted:
        Serial.printf("[zigbee] %s: reporting set to the device's (min %u s, change %g)\n", name,
                      (unsigned)r.toMin, r.toDelta);
        break;
      case Outcome::Raised:
        Serial.printf("[zigbee] %s: configured reporting raised to the device's floor: "
                      "min %u -> %u s, change %g -> %g\n",
                      name, (unsigned)r.fromMin, (unsigned)r.toMin, r.fromDelta, r.toDelta);
        break;
      case Outcome::Failed:
        if (!(failureLogged & (1u << i))) {
          failureLogged |= 1u << i;
          Serial.printf("[zigbee] %s: could not update its reporting\n", name);
        }
        break;
    }
  }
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
  // PM goes out in whole ug/m3 (see update()), so its resolution is 1.
  bool analogOk = zbPm1.addInput("PM1.0", kUnitsMicrogramsPerCubicMeter, 1, 1000) &&
                  zbPm10.addInput("PM10", kUnitsMicrogramsPerCubicMeter, 1, 1000) &&
                  zbVoc.addInput("VOC index", kUnitsNone, 1, 500) &&
                  zbNox.addInput("NOx index", kUnitsNone, 1, 500);
  if (!analogOk) {
    Serial.println("[zigbee] failed to create an Analog Input cluster");
  }
  zbSuspect.addBinaryInput();
  zbSuspect.setBinaryInputDescription("Readings suspect");

  for (ZigbeeEP *ep : all) {
    Zigbee.addEndpoint(ep);
  }

  // A router: mains powered and always listening, so it relays for other
  // devices. Its tables (the library's 10 children, the stack's 64-device
  // network size) come out of the heap when the stack starts.
  //
  // Returns at once when no network is stored (steering is held back, see
  // above). A paired router resumes its stored network straight away, without
  // waiting for the coordinator. If it cannot, begin() gives up after the
  // library's 30 s timeout and the stack keeps trying in the background, so
  // the monitor works without Zigbee.
  if (!Zigbee.begin(ZIGBEE_ROUTER)) {
    Serial.println("[zigbee] failed to start or to resume the network");
  } else if (!Zigbee.connected()) {
    Serial.printf("[zigbee] off (not paired); hold the button %lu s to pair\n",
                  (unsigned long)(BUTTON_HOLD_MS / 1000));
  }
  Serial.printf("[zigbee] router; %lu bytes of heap free\n", (unsigned long)ESP.getFreeHeap());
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
  if (!joinLogged) {
    joinLogged = true;
    Serial.println("[zigbee] joined");
  }
  if (now - lastPushMs < ZB_UPDATE_INTERVAL_MS) {
    return;
  }
  lastPushMs = now;
  enforceReportingFloor();

  // Round so sensor noise below the shown resolution does not turn into
  // attribute churn. PM goes out in whole ug/m3: a decimal is far below the
  // sensor's accuracy (several ug/m3), and a whole number is exact as a
  // float, where one decimal (0.1 has no exact binary form) shows in Home
  // Assistant as e.g. 12.300000190734863 wherever the integration sets no
  // display precision (ZHA's PM2.5 sensor).
  const float values[kChannelCount] = {
      round1(r.temperature), round1(r.humidity), roundf(r.co2),
      roundf(r.pm25),        roundf(r.pm1),      roundf(r.pm10),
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
