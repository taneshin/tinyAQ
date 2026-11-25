// tinyAQ: SEN66 air quality monitor on an M5Stack NanoC6 with a 128x64 OLED,
// reporting to Home Assistant over Zigbee.
//
// Button: short press = next screen; hold 5 s = pair with a Zigbee network, or
// forget it when already paired.

#include <Arduino.h>
#include <Wire.h>

#include "button.h"
#include "config.h"
#include "display.h"
#include "health.h"
#include "led.h"
#include "sensor.h"
#include "zigbee_link.h"

namespace {

AirSensor sensor;
SensorHealth health;
Display display;
StatusLed led;
Button button;
ZigbeeLink zigbee;

uint32_t lastLoggedSample = 0;
// What the current button hold will do; fixed once the countdown shows, so
// a state change during the hold cannot turn "pair" into "forget".
ZigbeeHoldAction holdAction = ZigbeeHoldAction::Pair;

// "raw" is the temperature without offset compensation, for the
// reference-thermometer check (README).
void logReadings(const Readings &r, float rawTemperature) {
  Serial.printf(
      "[data] PM1 %.1f PM2.5 %.1f PM4 %.1f PM10 %.1f ug/m3 | %.2f C (raw %.2f) "
      "%.1f %%RH | VOC %.0f NOx %.0f | CO2 %.0f ppm\n",
      r.pm1, r.pm25, r.pm4, r.pm10, r.temperature, rawTemperature, r.humidity,
      r.vocIndex, r.noxIndex, r.co2);
}

LedPattern ledPatternFor(SensorState state, const SensorFaults &faults) {
  switch (state) {
    case SensorState::Measuring:
      return faults.any() || faults.checkPowerFan ? LedPattern::SensorFault
                                                  : LedPattern::AirQuality;
    case SensorState::WarmingUp: return LedPattern::WarmingUp;
    case SensorState::NotFound:
    case SensorState::Error: return LedPattern::SensorError;
    case SensorState::Starting: return LedPattern::Off;
  }
  return LedPattern::Off;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.printf("\ntinyAQ v%s\n", TINYAQ_FIRMWARE_VERSION);

  led.begin();
  button.begin(PIN_BUTTON);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
  display.begin(Wire);
  display.showBoot();
  uint32_t bootShownAt = millis();

  health.begin();
  sensor.begin(Wire);
  zigbee.begin();

  // Keep the boot screen up for a moment; Zigbee start-up above usually
  // takes part of that time already.
  uint32_t elapsed = millis() - bootShownAt;
  if (elapsed < DISPLAY_BOOT_SCREEN_MS) {
    delay(DISPLAY_BOOT_SCREEN_MS - elapsed);
  }
}

void loop() {
  uint32_t now = millis();

  sensor.update(now);
  const Readings &readings = sensor.readings();
  const SensorFaults &faults = sensor.faults();
  if (sensor.sampleCount() - lastLoggedSample >= 10) {
    lastLoggedSample = sensor.sampleCount();
    logReadings(readings, sensor.rawTemperature());
  }
  health.update(now, readings, faults, sensor.sampleCount());
  // A fault, a persistent fan speed warning or condensing humidity: the
  // values still shown may be wrong too.
  bool measuring = sensor.state() == SensorState::Measuring ||
                   sensor.state() == SensorState::WarmingUp;
  bool suspect = measuring && (faults.any() || faults.checkPowerFan ||
                               health.humidityWarning() == HumidityWarning::Condensing);

  ButtonEvent event = button.update(now);
  uint32_t held = button.heldMs(now);
  switch (event) {
    case ButtonEvent::ShortPress:
      display.nextScreen(now);
      break;
    case ButtonEvent::LongPress:
      if (holdAction == ZigbeeHoldAction::Pair) {
        zigbee.pair(now);
      } else {
        display.showForgetting();
        led.setPattern(LedPattern::ButtonHold);
        led.update(now);
        delay(1000);
        zigbee.forget();  // reboots
      }
      break;
    case ButtonEvent::None:
      break;
  }
  if (held < BUTTON_LONG_PRESS_HINT_MS) {
    holdAction = zigbee.holdAction();
  }

  // PM is within specification only 30 s after the start; the display may
  // show it earlier, Home Assistant gets it once it is.
  Readings reported = readings;
  if (!sensor.pmSettled(now)) {
    reported.pm1 = reported.pm25 = reported.pm4 = reported.pm10 = NAN;
  }
  zigbee.update(now, reported, suspect);

  if (held >= BUTTON_LONG_PRESS_HINT_MS) {
    led.setPattern(LedPattern::ButtonHold);
  } else if (zigbee.identifying(now)) {
    led.setPattern(LedPattern::Identify);
  } else {
    led.setPattern(ledPatternFor(sensor.state(), faults));
  }
  led.setAirQuality(readings);
  led.update(now);

  DisplayModel model;
  model.sensorState = sensor.state();
  model.readings = readings;
  model.faults = faults;
  model.suspect = suspect;
  model.humidityWarning = health.humidityWarning();
  model.health = health.stats();
  model.warmupPercent = sensor.warmupPercent(now);
  model.sensorRetryInSeconds = sensor.retryInSeconds(now);
  model.sensorError = sensor.lastError();
  model.sensorSerial = sensor.serialNumber();
  model.sensorFirmware = sensor.firmwareVersion();
  model.zigbee = zigbee.state();
  model.zigbeePairingSeconds = zigbee.pairingSecondsLeft(now);
  model.holdAction = holdAction;
  model.buttonHeldMs = held;
  model.uptimeSeconds = now / 1000;
  display.update(now, model);

  delay(10);
}
