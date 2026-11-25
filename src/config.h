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
constexpr uint32_t SENSOR_RETRY_INTERVAL_MS = 5000;  // re-probe when absent
constexpr uint32_t SENSOR_STALL_TIMEOUT_MS = 5000;   // no new sample = error
constexpr uint32_t SENSOR_STATUS_INTERVAL_MS = 10000;
constexpr uint8_t SENSOR_MAX_CONSECUTIVE_ERRORS = 3;
// NOx index needs ~11 s after start, CO2 ~6 s. Used for the warm-up bar.
constexpr uint32_t SENSOR_WARMUP_EXPECTED_MS = 12000;
// Leave the warm-up screen even if some value never becomes available, so a
// single failed sub-sensor does not hide the others.
constexpr uint32_t SENSOR_WARMUP_MAX_MS = 60000;

// ---------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------
constexpr bool DISPLAY_TEMP_FAHRENHEIT = false;
constexpr uint32_t DISPLAY_BOOT_SCREEN_MS = 2000;
constexpr bool DISPLAY_AUTO_ROTATE = true;
constexpr uint32_t DISPLAY_DASHBOARD_MS = 10000;  // main screen dwell time
constexpr uint32_t DISPLAY_SECONDARY_MS = 5000;   // AQI / PM / VOC+NOx pages
constexpr uint32_t DISPLAY_STATUS_MS = 30000;     // status page (button only)
constexpr uint32_t DISPLAY_REFRESH_MS = 500;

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
constexpr uint32_t BUTTON_LONG_PRESS_HINT_MS = 1000;  // show reset countdown
constexpr uint32_t BUTTON_FACTORY_RESET_MS = 5000;    // Zigbee factory reset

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

// Default reporting: at most every REPORT_MIN_S on change, at least every
// REPORT_MAX_S. ZHA and Zigbee2MQTT usually overwrite this during interview.
constexpr uint16_t ZB_REPORT_MIN_S = 10;
constexpr uint16_t ZB_REPORT_MAX_S = 300;
constexpr float ZB_REPORT_DELTA_TEMP_C = 0.2f;
constexpr float ZB_REPORT_DELTA_HUMIDITY = 1.0f;
constexpr uint16_t ZB_REPORT_DELTA_CO2_PPM = 25;
constexpr float ZB_REPORT_DELTA_PM = 1.0f;
constexpr float ZB_REPORT_DELTA_INDEX = 1.0f;
constexpr uint32_t ZB_UPDATE_INTERVAL_MS = 1000;
