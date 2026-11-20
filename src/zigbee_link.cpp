#include "zigbee_link.h"

#ifndef ZIGBEE_MODE_ED
#error "Build with -DZIGBEE_MODE_ED (set in platformio.ini)"
#endif

#include <Zigbee.h>

#include "config.h"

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

ZigbeeTempSensor zbClimate(ZB_EP_TEMP_HUMIDITY);
ZigbeeCarbonDioxideSensor zbCo2(ZB_EP_CO2);
ZigbeePM25Sensor zbPm25(ZB_EP_PM25);
AnalogSensorEP zbPm1(ZB_EP_PM1);
AnalogSensorEP zbPm10(ZB_EP_PM10);
AnalogSensorEP zbVoc(ZB_EP_VOC);
AnalogSensorEP zbNox(ZB_EP_NOX);

bool started = false;
bool reportingConfigured = false;
uint32_t lastPushMs = 0;
volatile uint32_t identifyUntilMs = 0;

// Last values handed to the stack, so unchanged values are not re-written.
struct Pushed {
  float temperature = NAN, humidity = NAN, co2 = NAN, pm25 = NAN;
  float pm1 = NAN, pm10 = NAN, voc = NAN, nox = NAN;
} pushed;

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

// Writes `value` through `setter` if it is valid and differs from `last`.
template <typename Setter>
void push(float value, float &last, Setter setter) {
  if (!isValid(value) || value == last) {
    return;
  }
  if (setter(value)) {
    last = value;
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
  ZigbeeEP *all[] = {&zbClimate, &zbCo2, &zbPm25, &zbPm1, &zbPm10, &zbVoc, &zbNox};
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

  for (ZigbeeEP *ep : all) {
    Zigbee.addEndpoint(ep);
  }

  // Returns once the stack runs; joining continues in the background so the
  // monitor works (and keeps retrying) without a coordinator.
  started = Zigbee.begin(ZIGBEE_END_DEVICE);
  Serial.printf("[zigbee] %s\n", started ? "started, joining" : "failed to start");
}

void ZigbeeLink::update(uint32_t now, const Readings &r) {
  if (!started || !Zigbee.connected()) {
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
  push(round1(r.temperature), pushed.temperature, [](float v) { return zbClimate.setTemperature(v); });
  push(round1(r.humidity), pushed.humidity, [](float v) { return zbClimate.setHumidity(v); });
  push(roundf(r.co2), pushed.co2, [](float v) { return zbCo2.setCarbonDioxide(v); });
  push(round1(r.pm25), pushed.pm25, [](float v) { return zbPm25.setPM25(v); });
  push(round1(r.pm1), pushed.pm1, [](float v) { return zbPm1.setAnalogInput(v); });
  push(round1(r.pm10), pushed.pm10, [](float v) { return zbPm10.setAnalogInput(v); });
  push(roundf(r.vocIndex), pushed.voc, [](float v) { return zbVoc.setAnalogInput(v); });
  push(roundf(r.noxIndex), pushed.nox, [](float v) { return zbNox.setAnalogInput(v); });
}

ZigbeeState ZigbeeLink::state() const {
  if (!started) {
    return ZigbeeState::Failed;
  }
  return Zigbee.connected() ? ZigbeeState::Joined : ZigbeeState::Searching;
}

bool ZigbeeLink::identifying(uint32_t now) const {
  uint32_t until = identifyUntilMs;
  return until != 0 && (int32_t)(until - now) > 0;
}

void ZigbeeLink::factoryReset() {
  Serial.println("[zigbee] factory reset");
  if (!started) {
    ESP.restart();  // the stack never ran, so there is nothing to erase
  }
  Zigbee.factoryReset();  // reboots
}
