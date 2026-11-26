// Build-time configuration for tinyAQ. Everything a user is expected to tweak
// lives in this file.
#pragma once

#include <Arduino.h>

#define TINYAQ_FIRMWARE_VERSION "1.0.0"

// ---------------------------------------------------------------------------
// OLED controller
//
// 4-pin I2C 128x64 modules come with one of two controllers:
//   - SSD1306: most 0.96" modules
//   - SH1106:  most 1.3" modules (132-column RAM; an SSD1306 driver shows the
//              image shifted by 2 px with a garbage column on one edge)
// If the picture is shifted, garbled or only partly drawn, switch this line.
// ---------------------------------------------------------------------------
#define TINYAQ_OLED_SSD1306 1
#define TINYAQ_OLED_SH1106 2
#ifndef TINYAQ_OLED_CONTROLLER
#define TINYAQ_OLED_CONTROLLER TINYAQ_OLED_SSD1306
#endif

// Rotate the picture by 180 degrees (for mounting the screen upside down).
#define TINYAQ_OLED_FLIP false

// ---------------------------------------------------------------------------
// Pins (M5Stack NanoC6, from the core's m5stack_nanoc6 variant which matches
// https://docs.m5stack.com/en/core/M5NanoC6)
// ---------------------------------------------------------------------------
// Grove port: yellow = G2 = SDA, white = G1 = SCL. SEN66 and OLED share it.
constexpr uint8_t PIN_I2C_SDA = SDA;               // GPIO2
constexpr uint8_t PIN_I2C_SCL = SCL;               // GPIO1
constexpr uint8_t PIN_BUTTON = BTN_PIN;            // GPIO9, active low
constexpr uint8_t PIN_RGB_DATA = RGB_LED_DATA_PIN; // GPIO20, WS2812
constexpr uint8_t PIN_RGB_POWER = RGB_LED_PWR_PIN; // GPIO19, high = LED powered

// The SEN66 supports I2C standard mode only (100 kHz), so the whole shared bus
// runs at that speed.
constexpr uint32_t I2C_FREQUENCY_HZ = 100000;

// ---------------------------------------------------------------------------
// Sensor
// ---------------------------------------------------------------------------
// The SEN66 produces one sample per second; poll its data-ready flag faster
// than that so samples are picked up promptly.
constexpr uint32_t SENSOR_DATA_READY_POLL_MS = 250;
constexpr uint32_t SENSOR_STALL_TIMEOUT_MS = 5000;   // no new sample = error
constexpr uint8_t SENSOR_MAX_CONSECUTIVE_ERRORS = 3;
// While the sensor keeps failing, wait 5 s, 10 s, 20 s, ... up to 5 min
// between attempts. After this long without a failure the wait starts at 5 s
// again.
constexpr uint32_t SENSOR_RETRY_MIN_MS = 5000;
constexpr uint32_t SENSOR_RETRY_MAX_MS = 300000;
constexpr uint32_t SENSOR_STABLE_MS = 300000;
// Device status (fault flags) is read and cleared this often. A fault keeps
// its values blanked until two reads in a row come back clean.
constexpr uint32_t SENSOR_STATUS_INTERVAL_MS = 10000;
// A fan speed warning that stays set this long means a weak supply or a
// failing fan: shown as "check power/fan".
constexpr uint32_t SENSOR_SPEED_WARNING_PERSIST_MS = 60000;
// NOx index needs ~11 s after start, CO2 ~6 s. Used for the warm-up bar.
constexpr uint32_t SENSOR_WARMUP_EXPECTED_MS = 12000;
// Leave the warm-up screen even if some value never becomes available, so a
// single failed sub-sensor does not hide the others.
constexpr uint32_t SENSOR_WARMUP_MAX_MS = 60000;
// PM values are within specification 30 s after measurement starts; they are
// held back from Zigbee until then.
constexpr uint32_t SENSOR_PM_STARTUP_MS = 30000;

// Temperature compensation (Sensirion "STAR" offset, slot 0). Leave at 0 unless
// the reference-thermometer check in the README shows an offset larger than
// 0.5 degC. Offset in degC (negative if tinyAQ reads warm), slope in degC per
// degC, time constant in seconds. Re-applied at every sensor start because the
// sensor forgets it on reset or power loss. Humidity is recomputed by the
// sensor from the compensated temperature.
constexpr float SENSOR_TEMP_OFFSET_C = 0.0f;
constexpr float SENSOR_TEMP_SLOPE = 0.0f;
constexpr uint16_t SENSOR_TEMP_TIME_CONSTANT_S = 0;

// ---------------------------------------------------------------------------
// High humidity (Sensirion: 20-80 %RH recommended, 90 %RH short-term maximum,
// never condensing)
// ---------------------------------------------------------------------------
constexpr float HUMIDITY_HIGH_RH = 80.0f;       // counted; warning after 1 h
constexpr float HUMIDITY_VERY_HIGH_RH = 90.0f;  // counted; strong warning
constexpr float HUMIDITY_CONDENSING_RH = 95.0f; // every reading suspect
constexpr float HUMIDITY_HYSTERESIS_RH = 2.0f;  // a warning ends this far below
constexpr uint32_t HUMIDITY_HIGH_WARNING_S = 3600;
// Exposure and fault counters are kept in flash. Save at most this often, or
// sooner (but not more often than the second interval) after a new fault.
constexpr uint32_t HEALTH_SAVE_INTERVAL_MS = 3600000;
constexpr uint32_t HEALTH_FAULT_SAVE_INTERVAL_MS = 600000;

// ---------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------
constexpr bool DISPLAY_TEMP_FAHRENHEIT = false;
constexpr uint32_t DISPLAY_BOOT_SCREEN_MS = 2000;
// false: a page stays until the button is pressed. true: the pages below rotate
// on their own, using the dwell times that follow (they are unused when false).
constexpr bool DISPLAY_AUTO_ROTATE = false;
constexpr uint32_t DISPLAY_DASHBOARD_MS = 10000;  // main screen dwell time
constexpr uint32_t DISPLAY_SECONDARY_MS = 5000;   // AQI / PM / VOC+NOx pages
constexpr uint32_t DISPLAY_STATUS_MS = 30000;     // Status / Device pages, then back to the dashboard
// The readings on screen are redrawn this often. A page change, the button
// hold countdown and a change of sensor, fault or Zigbee state show at once.
constexpr uint32_t DISPLAY_REFRESH_MS = 2000;

// ---------------------------------------------------------------------------
// RGB LED
// ---------------------------------------------------------------------------
enum class LedMode : uint8_t {
  Off,
  Pm25,   // US AQI colour of PM2.5
  Co2,    // CO2 band colour
  Worst,  // whichever of the two is worse
};
constexpr LedMode LED_MODE = LedMode::Worst;
constexpr uint8_t LED_BRIGHTNESS = 40;  // 0-255; the LED is very bright

// ---------------------------------------------------------------------------
// Button
// ---------------------------------------------------------------------------
constexpr uint32_t BUTTON_DEBOUNCE_MS = 30;
constexpr uint32_t BUTTON_LONG_PRESS_HINT_MS = 1000;  // show the hold countdown
constexpr uint32_t BUTTON_HOLD_MS = 5000;  // Zigbee pair, or forget when paired

// ---------------------------------------------------------------------------
// Zigbee
// ---------------------------------------------------------------------------
#define ZIGBEE_MANUFACTURER "tinyAQ"
#define ZIGBEE_MODEL "tinyAQ-SEN66"

constexpr uint8_t ZB_EP_TEMP_HUMIDITY = 10;
constexpr uint8_t ZB_EP_CO2 = 11;
constexpr uint8_t ZB_EP_PM25 = 12;
constexpr uint8_t ZB_EP_PM1 = 13;
constexpr uint8_t ZB_EP_PM10 = 14;
constexpr uint8_t ZB_EP_VOC = 15;
constexpr uint8_t ZB_EP_NOX = 16;
constexpr uint8_t ZB_EP_SUSPECT = 17;

// Reporting: a value that moved by at least its DELTA is reported, but no
// more often than every REPORT_MIN_S; every value is reported at least every
// REPORT_MAX_S. These are a floor: a coordinator may configure faster
// reporting or smaller changes, never slower (ZHA asks for a 30 s minimum
// interval during pairing; the device keeps 5 s). See zigbee_link.cpp.
constexpr uint16_t ZB_REPORT_MIN_S = 5;
constexpr uint16_t ZB_REPORT_MAX_S = 300;
constexpr float ZB_REPORT_DELTA_TEMP_C = 0.2f;
constexpr float ZB_REPORT_DELTA_HUMIDITY = 1.0f;
constexpr float ZB_REPORT_DELTA_CO2_PPM = 10.0f;
constexpr float ZB_REPORT_DELTA_PM = 1.0f;     // PM is sent in whole ug/m3
constexpr float ZB_REPORT_DELTA_INDEX = 1.0f;
// How often the latest sample is written to the Zigbee attributes. The SEN66
// gives one sample per second, so a change reaches the stack within a second
// and Home Assistant within REPORT_MIN_S.
constexpr uint32_t ZB_UPDATE_INTERVAL_MS = 1000;
// After a button hold, an unpaired device looks for a network this long,
// then turns Zigbee off again.
constexpr uint32_t ZB_PAIRING_WINDOW_MS = 180000;
// Forgetting a joined network: how long to wait for the leave to complete
// before erasing the settings anyway.
constexpr uint32_t ZB_LEAVE_TIMEOUT_MS = 5000;
// After a value comes back from "unknown", report its changes explicitly for
// this long (ZHA's maximum report interval): the stack's own change detection
// may still compare against the invalid value until its next periodic report.
constexpr uint32_t ZB_REPORT_RECOVERY_MS = 900000;
