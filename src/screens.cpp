#include "screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "air_quality.h"
#include "config.h"

namespace {

constexpr int kWidth = 128;
constexpr int kRight = kWidth - 2;  // keep a 1 px margin like the left edge
constexpr const char *kDegree = "\xC2\xB0";  // UTF-8 for the degree sign

const uint8_t *const kFontSmall = u8g2_font_t0_12_tf;
const uint8_t *const kFontSmallBold = u8g2_font_t0_12b_tf;
const uint8_t *const kFontMedium = u8g2_font_t0_16_tf;
const uint8_t *const kFontMediumBold = u8g2_font_t0_16b_tf;
const uint8_t *const kFontLarge = u8g2_font_t0_22b_tf;
const uint8_t *const kFontTiny = u8g2_font_4x6_tf;
const uint8_t *const kFontSerial = u8g2_font_5x8_tf;

// ---- drawing helpers -------------------------------------------------------

int textWidth(u8g2_t *g, const char *s) { return u8g2_GetUTF8Width(g, s); }

void text(u8g2_t *g, int x, int y, const char *s) { u8g2_DrawUTF8(g, x, y, s); }

void textCentered(u8g2_t *g, int left, int right, int y, const char *s) {
  text(g, left + (right - left + 1 - textWidth(g, s)) / 2, y, s);
}

void textCentered(u8g2_t *g, int y, const char *s) { textCentered(g, 0, kWidth - 1, y, s); }

void textRight(u8g2_t *g, int right, int y, const char *s) {
  text(g, right - textWidth(g, s) + 1, y, s);
}

// Word-wraps `s` into at most `maxLines` centred lines in the current font;
// the last line is cut off if the text is longer.
void drawWrapped(u8g2_t *g, int y, int lineHeight, int maxLines, const char *s) {
  char line[32];
  for (int n = 0; n < maxLines && *s; n++, y += lineHeight) {
    while (*s == ' ') s++;
    size_t len = 0, fit = 0;
    while (s[len] && len < sizeof(line) - 1) {
      line[len] = s[len];
      line[len + 1] = '\0';
      if (textWidth(g, line) > kWidth - 2) break;
      len++;
      if (s[len] == ' ' || s[len] == '\0') fit = len;
    }
    if (fit == 0 || n == maxLines - 1) fit = len;  // no space or last line: hard cut
    memcpy(line, s, fit);
    line[fit] = '\0';
    textCentered(g, y, line);
    s += fit;
  }
}

// Selects `large`, or `fallback` if `s` would not fit into `maxWidth`.
void fitFont(u8g2_t *g, const char *s, int maxWidth, const uint8_t *large,
             const uint8_t *fallback) {
  u8g2_SetFont(g, large);
  if (textWidth(g, s) > maxWidth) {
    u8g2_SetFont(g, fallback);
  }
}

// ---- value formatting ------------------------------------------------------

void formatInt(char *buf, size_t len, float v) {
  if (isValid(v)) {
    snprintf(buf, len, "%ld", lroundf(v));
  } else {
    snprintf(buf, len, "-");
  }
}

// PM with one decimal while small, integer otherwise (keeps 3-4 characters).
void formatPm(char *buf, size_t len, float v) {
  if (!isValid(v)) {
    snprintf(buf, len, "-");
  } else if (v < 10.0f) {
    snprintf(buf, len, "%.1f", v);
  } else {
    snprintf(buf, len, "%ld", lroundf(v));
  }
}

void formatTemperature(char *buf, size_t len, float celsius) {
  const char *unit = DISPLAY_TEMP_FAHRENHEIT ? "F" : "C";
  if (!isValid(celsius)) {
    snprintf(buf, len, "-%s%s", kDegree, unit);
    return;
  }
  float v = DISPLAY_TEMP_FAHRENHEIT ? celsius * 9.0f / 5.0f + 32.0f : celsius;
  snprintf(buf, len, "%.1f%s%s", v, kDegree, unit);
}

void formatHumidity(char *buf, size_t len, float rh) {
  if (isValid(rh)) {
    snprintf(buf, len, "%ld%%", lroundf(rh));
  } else {
    snprintf(buf, len, "-%%");
  }
}

// ---- headers ---------------------------------------------------------------

// Dashboard header: temperature left, humidity right, Zigbee problems between
// them. Like AirGradient, connectivity is only shown when something is wrong.
void drawClimateHeader(u8g2_t *g, const DisplayModel &m) {
  char temp[16], rh[8];
  formatTemperature(temp, sizeof(temp), m.readings.temperature);
  formatHumidity(rh, sizeof(rh), m.readings.humidity);

  u8g2_SetFont(g, kFontMedium);
  text(g, 1, 10, temp);
  int tempEnd = 1 + textWidth(g, temp);
  int rhStart = kRight + 1 - textWidth(g, rh);
  textRight(g, kRight, 10, rh);

  const char *zigbee = nullptr;
  if (m.zigbee == ZigbeeState::Searching) {
    zigbee = "ZB?";
  } else if (m.zigbee == ZigbeeState::Failed) {
    zigbee = "ZB!";
  }
  if (zigbee != nullptr) {
    u8g2_SetFont(g, kFontSmall);
    textCentered(g, tempEnd, rhStart, 9, zigbee);
  }
  u8g2_DrawHLine(g, 0, 13, kWidth);
}

// Other pages: title left, page position dots right.
void drawTitleHeader(u8g2_t *g, const char *title, Page page) {
  u8g2_SetFont(g, kFontMedium);
  text(g, 1, 10, title);

  constexpr int kDot = 4, kGap = 3;
  int x = kRight + 1 - (kPageCount * (kDot + kGap) - kGap);
  for (uint8_t i = 0; i < kPageCount; i++, x += kDot + kGap) {
    if (i == (uint8_t)page) {
      u8g2_DrawBox(g, x, 4, kDot, kDot);
    } else {
      u8g2_DrawFrame(g, x, 4, kDot, kDot);
    }
  }
  u8g2_DrawHLine(g, 0, 13, kWidth);
}

// ---- pages -----------------------------------------------------------------

void drawDashboard(u8g2_t *g, const DisplayModel &m) {
  const Readings &r = m.readings;
  char buf[16];
  drawClimateHeader(g, m);

  // Column 1: CO2
  u8g2_SetFont(g, kFontSmall);
  text(g, 1, 27, "CO2");
  formatInt(buf, sizeof(buf), r.co2);
  fitFont(g, buf, 50, kFontLarge, kFontMediumBold);
  text(g, 1, 48, buf);
  u8g2_SetFont(g, kFontSmall);
  text(g, 1, 61, "ppm");

  u8g2_DrawVLine(g, 52, 14, 50);
  u8g2_DrawVLine(g, 97, 14, 50);

  // Column 2: PM2.5
  u8g2_SetFont(g, kFontSmall);
  text(g, 55, 27, "PM2.5");
  formatPm(buf, sizeof(buf), r.pm25);
  fitFont(g, buf, 41, kFontLarge, kFontMediumBold);
  text(g, 55, 48, buf);
  u8g2_SetFont(g, kFontSmall);
  text(g, 55, 61, "\xC2\xB5g/m\xC2\xB3");  // ug/m3 with micro and superscript 3

  // Column 3: VOC and NOx index
  text(g, 100, 27, "VOC:");
  formatInt(buf, sizeof(buf), r.vocIndex);
  text(g, 100, 39, buf);
  text(g, 100, 53, "NOx:");
  formatInt(buf, sizeof(buf), r.noxIndex);
  text(g, 100, 63, buf);
}

void drawAqi(u8g2_t *g, const DisplayModel &m) {
  drawTitleHeader(g, "US AQI", Page::Aqi);
  int aqi = usAqiFromPm25(m.readings.pm25);
  char buf[16];

  // Big number centred left of the text block, which starts at x=46.
  u8g2_SetFont(g, kFontLarge);
  if (aqi < 0) {
    textCentered(g, 0, 43, 38, "-");
    u8g2_SetFont(g, kFontSmall);
    text(g, 46, 33, "No PM2.5 data");
    return;
  }
  AqLevel level = levelFromAqi(aqi);
  snprintf(buf, sizeof(buf), "%d", aqi);
  textCentered(g, 0, 43, 38, buf);

  u8g2_SetFont(g, kFontSmallBold);
  text(g, 46, 27, levelName(level));
  u8g2_SetFont(g, kFontSmall);
  formatPm(buf, sizeof(buf), m.readings.pm25);
  strncat(buf, " \xC2\xB5g/m\xC2\xB3", sizeof(buf) - strlen(buf) - 1);
  text(g, 46, 39, buf);

  // Scale: one segment per category, the current one filled.
  static const char *const kLabels[] = {"0", "51", "101", "151", "201", "301"};
  constexpr int kSegment = 21;
  u8g2_SetFont(g, kFontTiny);
  for (int i = 0; i < 6; i++) {
    int x = i * kSegment;
    int w = kSegment - 1 + (i == 5 ? 2 : 0);  // last segment reaches x=127
    if (i == (int)level) {
      u8g2_DrawBox(g, x, 45, w, 8);
    } else {
      u8g2_DrawFrame(g, x, 45, w, 8);
    }
    text(g, x, 63, kLabels[i]);
  }
}

void drawParticles(u8g2_t *g, const DisplayModel &m) {
  drawTitleHeader(g, "PM \xC2\xB5g/m\xC2\xB3", Page::Particles);
  u8g2_DrawVLine(g, 63, 14, 50);
  u8g2_DrawHLine(g, 0, 39, kWidth);

  struct Cell {
    const char *label;
    float value;
    int left, top;
  };
  const Cell cells[] = {
      {"PM1.0", m.readings.pm1, 0, 14},
      {"PM2.5", m.readings.pm25, 64, 14},
      {"PM4.0", m.readings.pm4, 0, 40},
      {"PM10", m.readings.pm10, 64, 40},
  };
  char buf[16];
  for (const Cell &c : cells) {
    u8g2_SetFont(g, kFontSmall);
    text(g, c.left + 2, c.top + 11, c.label);
    formatPm(buf, sizeof(buf), c.value);
    u8g2_SetFont(g, kFontMediumBold);
    textRight(g, c.left + 61, c.top + 23, buf);
  }
}

void drawGas(u8g2_t *g, const DisplayModel &m) {
  drawTitleHeader(g, "VOC / NOx", Page::Gas);
  u8g2_DrawVLine(g, 63, 14, 50);

  struct Column {
    const char *label;
    float value;
    const char *baseline;
    int left, right;
  };
  // Both are relative indices: Sensirion's algorithms map the 24 h average to
  // 100 (VOC) and 1 (NOx); higher means more than usual.
  const Column columns[] = {
      {"VOC index", m.readings.vocIndex, "avg 100", 0, 62},
      {"NOx index", m.readings.noxIndex, "avg 1", 64, 127},
  };
  char buf[16];
  for (const Column &c : columns) {
    u8g2_SetFont(g, kFontSmall);
    textCentered(g, c.left, c.right, 26, c.label);
    formatInt(buf, sizeof(buf), c.value);
    u8g2_SetFont(g, kFontLarge);
    textCentered(g, c.left, c.right, 47, buf);
    u8g2_SetFont(g, kFontSmall);
    textCentered(g, c.left, c.right, 61, c.baseline);
  }
}

const char *zigbeeStateText(ZigbeeState s) {
  switch (s) {
    case ZigbeeState::Joined: return "joined";
    case ZigbeeState::Searching: return "pairing...";
    case ZigbeeState::Failed: return "error";
  }
  return "";
}

void drawStatus(u8g2_t *g, const DisplayModel &m) {
  drawTitleHeader(g, "Status", Page::Status);
  char buf[32];
  constexpr int kValueX = 43;
  u8g2_SetFont(g, kFontSmall);

  text(g, 1, 25, "Zigbee");
  text(g, kValueX, 25, zigbeeStateText(m.zigbee));

  text(g, 1, 37, "SEN66");
  switch (m.sensorState) {
    case SensorState::Starting: snprintf(buf, sizeof(buf), "starting"); break;
    case SensorState::NotFound: snprintf(buf, sizeof(buf), "not found"); break;
    case SensorState::Error: snprintf(buf, sizeof(buf), "error"); break;
    case SensorState::WarmingUp:
      snprintf(buf, sizeof(buf), "warm-up %u%%", m.warmupPercent);
      break;
    case SensorState::Measuring:
      snprintf(buf, sizeof(buf), m.faults.any() ? "FAULT" : "ok");
      break;
  }
  text(g, kValueX, 37, buf);

  text(g, 1, 49, "Serial");
  // Serial numbers are up to 16 characters; a 5 px font fits them.
  u8g2_SetFont(g, kFontSerial);
  text(g, kValueX, 48, m.sensorSerial[0] ? m.sensorSerial : "-");
  u8g2_SetFont(g, kFontSmall);

  if (m.faults.any()) {
    snprintf(buf, sizeof(buf), "%s%s%s%s%s", m.faults.fan ? "fan " : "",
             m.faults.rht ? "rht " : "", m.faults.gas ? "gas " : "",
             m.faults.co2 ? "co2 " : "", m.faults.pm ? "pm" : "");
    text(g, 1, 61, "Fault");
  } else {
    uint32_t s = m.uptimeSeconds;
    snprintf(buf, sizeof(buf), "%lud %02lu:%02lu", (unsigned long)(s / 86400),
             (unsigned long)(s / 3600 % 24), (unsigned long)(s / 60 % 60));
    text(g, 1, 61, "Uptime");
  }
  text(g, kValueX, 61, buf);
}

// ---- overlays --------------------------------------------------------------

void drawWarmup(u8g2_t *g, const DisplayModel &m) {
  drawClimateHeader(g, m);
  u8g2_SetFont(g, kFontMedium);
  textCentered(g, 31, "Warming up");

  constexpr int kBarX = 14, kBarW = 100;
  u8g2_DrawFrame(g, kBarX, 37, kBarW, 9);
  int fill = (kBarW - 4) * m.warmupPercent / 100;
  u8g2_DrawBox(g, kBarX + 2, 39, fill, 5);

  char buf[24];
  snprintf(buf, sizeof(buf), "%u%%", m.warmupPercent);
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 59, buf);
}

void drawSensorProblem(u8g2_t *g, const DisplayModel &m, Page page) {
  drawTitleHeader(g, "SEN66", page);
  char buf[32];
  if (m.sensorState == SensorState::Starting) {
    u8g2_SetFont(g, kFontMedium);
    textCentered(g, 36, "Starting...");
    return;
  }
  snprintf(buf, sizeof(buf), "Retry in %lu s", (unsigned long)m.sensorRetryInSeconds);
  if (m.sensorState == SensorState::NotFound) {
    u8g2_SetFont(g, kFontMedium);
    textCentered(g, 31, "Not found");
    u8g2_SetFont(g, kFontSmall);
    textCentered(g, 45, "Check Grove cable");
    textCentered(g, 59, buf);
    return;
  }
  u8g2_SetFont(g, kFontMedium);
  textCentered(g, 28, "Sensor error");
  u8g2_SetFont(g, kFontSmall);
  drawWrapped(g, 39, 11, 2, m.sensorError);
  textCentered(g, 61, buf);
}

void drawResetCountdown(u8g2_t *g, const DisplayModel &m) {
  u8g2_SetFont(g, kFontMedium);
  textCentered(g, 11, "Zigbee reset");
  u8g2_DrawHLine(g, 0, 13, kWidth);

  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 27, "Keep holding");
  uint32_t remainingMs =
      m.resetHeldMs >= BUTTON_FACTORY_RESET_MS ? 0 : BUTTON_FACTORY_RESET_MS - m.resetHeldMs;
  char buf[8];
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)((remainingMs + 999) / 1000));
  u8g2_SetFont(g, kFontLarge);
  textCentered(g, 48, buf);
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 61, "Release to cancel");
}

}  // namespace

namespace screens {

void drawBoot(u8g2_t *g) {
  u8g2_ClearBuffer(g);
  u8g2_SetFont(g, kFontLarge);
  textCentered(g, 26, "AirMon");
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 42, "SEN66 + NanoC6");
  textCentered(g, 56, "v" AIRMON_FIRMWARE_VERSION);
}

void drawResetting(u8g2_t *g) {
  u8g2_ClearBuffer(g);
  u8g2_SetFont(g, kFontMedium);
  textCentered(g, 26, "Resetting");
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 42, "Pair again from");
  textCentered(g, 56, "Home Assistant");
}

void drawPage(u8g2_t *g, Page page, const DisplayModel &m) {
  u8g2_ClearBuffer(g);
  if (m.resetHeldMs >= BUTTON_LONG_PRESS_HINT_MS) {
    drawResetCountdown(g, m);
    return;
  }
  if (page != Page::Status) {
    switch (m.sensorState) {
      case SensorState::Starting:
      case SensorState::NotFound:
      case SensorState::Error:
        drawSensorProblem(g, m, page);
        return;
      case SensorState::WarmingUp:
        drawWarmup(g, m);
        return;
      case SensorState::Measuring:
        break;
    }
  }
  switch (page) {
    case Page::Dashboard: drawDashboard(g, m); break;
    case Page::Aqi: drawAqi(g, m); break;
    case Page::Particles: drawParticles(g, m); break;
    case Page::Gas: drawGas(g, m); break;
    case Page::Status: drawStatus(g, m); break;
  }
}

}  // namespace screens
