// AirMon: SEN66 air quality monitor on an M5Stack NanoC6 with a 128x64 OLED,
// reporting to Home Assistant over Zigbee.
//
// Button: short press = next screen, hold 5 s = Zigbee factory reset (re-pair).

#include <Arduino.h>
#include <Wire.h>

#include "button.h"
#include "config.h"
#include "display.h"
#include "led.h"
#include "sensor.h"
#include "zigbee_link.h"

namespace {

AirSensor sensor;
Display display;
StatusLed led;
Button button;
ZigbeeLink zigbee;

uint32_t lastLoggedSample = 0;

void logReadings(const Readings &r) {
  Serial.printf(
      "[data] PM1 %.1f PM2.5 %.1f PM4 %.1f PM10 %.1f ug/m3 | %.2f C %.1f %%RH | "
      "VOC %.0f NOx %.0f | CO2 %.0f ppm\n",
      r.pm1, r.pm25, r.pm4, r.pm10, r.temperature, r.humidity, r.vocIndex,
      r.noxIndex, r.co2);
}

LedPattern ledPatternFor(SensorState state) {
  switch (state) {
    case SensorState::Measuring: return LedPattern::AirQuality;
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
  Serial.printf("\nAirMon v%s\n", AIRMON_FIRMWARE_VERSION);

  led.begin();
  button.begin(PIN_BUTTON);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
  display.begin(Wire);
  display.showBoot();
  uint32_t bootShownAt = millis();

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
  if (sensor.sampleCount() - lastLoggedSample >= 10) {
    lastLoggedSample = sensor.sampleCount();
    logReadings(readings);
  }

  switch (button.update(now)) {
    case ButtonEvent::ShortPress:
      display.nextScreen(now);
      break;
    case ButtonEvent::LongPress:
      display.showResetting();
      led.setPattern(LedPattern::FactoryReset);
      led.update(now);
      delay(1000);
      zigbee.factoryReset();  // does not return
      break;
    case ButtonEvent::None:
      break;
  }

  zigbee.update(now, readings);

  uint32_t held = button.heldMs(now);
  if (held >= BUTTON_LONG_PRESS_HINT_MS) {
    led.setPattern(LedPattern::FactoryReset);
  } else if (zigbee.identifying(now)) {
    led.setPattern(LedPattern::Identify);
  } else {
    led.setPattern(ledPatternFor(sensor.state()));
  }
  led.setAirQuality(readings);
  led.update(now);

  DisplayModel model;
  model.sensorState = sensor.state();
  model.readings = readings;
  model.faults = sensor.faults();
  model.warmupPercent = sensor.warmupPercent(now);
  model.sensorRetryInSeconds = sensor.retryInSeconds(now);
  model.sensorError = sensor.lastError();
  model.sensorSerial = sensor.serialNumber();
  model.zigbee = zigbee.state();
  model.resetHeldMs = held;
  model.uptimeSeconds = now / 1000;
  display.update(now, model);

  delay(10);
}
