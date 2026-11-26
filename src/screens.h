// Screen layouts for the 128x64 OLED, drawn with the U8g2 C API only so they
// can also be rendered off-device (see tools/oled-preview).
//
// Layout follows AirGradient ONE (OneOpenAir): a temperature / humidity header
// above CO2 and PM2.5 in large digits with VOC / NOx on the side; the other
// pages are reimplementations in the same visual language.
#pragma once

#include <clib/u8g2.h>

#include "readings.h"
#include "zigbee_link.h"

// Everything the screens show, gathered by main.cpp each loop.
struct DisplayModel {
  SensorState sensorState = SensorState::Starting;
  Readings readings;
  SensorFaults faults;
  // A fault, a power/fan warning or condensing humidity: shown values may be
  // wrong too.
  bool suspect = false;
  HumidityWarning humidityWarning = HumidityWarning::None;
  HealthStats health;
  uint8_t warmupPercent = 0;
  uint32_t sensorRetryInSeconds = 0;
  const char *sensorError = "";
  const char *sensorSerial = "";
  const char *sensorFirmware = "";
  ZigbeeState zigbee = ZigbeeState::Off;
  uint32_t zigbeePairingSeconds = 0;  // time left to find a network
  // Button hold time and what the hold will do, for the hold countdown.
  uint32_t buttonHeldMs = 0;
  ZigbeeHoldAction holdAction = ZigbeeHoldAction::Pair;
  uint32_t uptimeSeconds = 0;
};

// Pages in button order. Auto-rotation cycles the first kAutoRotatePages;
// the rest are reached with the button only.
enum class Page : uint8_t { Dashboard, Aqi, Particles, Gas, Status, Device };
constexpr uint8_t kPageCount = 6;
constexpr uint8_t kAutoRotatePages = 4;

namespace screens {

void drawBoot(u8g2_t *g);
// Shown while a paired device leaves its network, before it reboots.
void drawForgetting(u8g2_t *g);
// Draws `page`, or whichever overlay (hold countdown, sensor warm-up or
// fault) currently takes precedence over it.
void drawPage(u8g2_t *g, Page page, const DisplayModel &m);
// The number the button hold countdown shows after holding for `heldMs`.
uint32_t holdSecondsLeft(uint32_t heldMs);

}  // namespace screens
