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

// Warning sign (filled triangle with a dark "!"), kWarningIconW x 10 px,
// top-left at (x, y).
constexpr int kWarningIconW = 11;
void drawWarningIcon(u8g2_t *g, int x, int y) {
  for (int row = 0; row < 10; row++) {
    int half = (row + 1) / 2;  // rows 1,1 / 3,3 / 5,5 ... wide; 11 at the base
    u8g2_DrawHLine(g, x + 5 - half, y + row, 2 * half + 1);
  }
  u8g2_SetDrawColor(g, 0);
  u8g2_DrawVLine(g, x + 5, y + 3, 4);
  u8g2_DrawPixel(g, x + 5, y + 8);
  u8g2_SetDrawColor(g, 1);
}

// Draws `s` white-on-black in a box reaching 1 px beyond the text on each
// side; rows `top`..`bottom` of the box are given by the caller so it stays
// clear of neighbouring lines.
void textInverted(u8g2_t *g, int x, int y, int top, int bottom, const char *s) {
  u8g2_DrawBox(g, x - 1, top, textWidth(g, s) + 1, bottom - top + 1);
  u8g2_SetDrawColor(g, 0);
  u8g2_SetFontMode(g, 1);  // transparent, so only the glyph pixels change
  text(g, x, y, s);
  u8g2_SetFontMode(g, 0);
  u8g2_SetDrawColor(g, 1);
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

// Dashboard header: temperature left, humidity right, problems between them.
// Like AirGradient, connectivity is only shown when it needs attention:
// `ZB?` while pairing, `ZB!` when the stack failed; nothing when joined or off.
// Humidity after more than an hour at 80+ %RH is framed; at 90+ %RH it is
// shown inverted. A warning sign marks faults and condensing humidity.
void drawClimateHeader(u8g2_t *g, const DisplayModel &m) {
  char temp[16], rh[8];
  formatTemperature(temp, sizeof(temp), m.readings.temperature);
  formatHumidity(rh, sizeof(rh), m.readings.humidity);

  u8g2_SetFont(g, kFontMedium);
  text(g, 1, 10, temp);
  int tempEnd = 1 + textWidth(g, temp);

  int rhStart = 0;
  if (m.humidityWarning == HumidityWarning::None) {
    rhStart = kRight + 1 - textWidth(g, rh);
    textRight(g, kRight, 10, rh);
  } else {
    // A badge in the bold small font over rows 0..11 (row 12 stays clear
    // above the rule). The glyphs (rows 2..9) keep at least 1 px from the
    // frame on every side.
    u8g2_SetFont(g, kFontSmallBold);
    int w = textWidth(g, rh);  // includes 1 px spacing after the last glyph
    int boxW = w + 4;
    rhStart = kRight + 1 - boxW;
    if (m.humidityWarning == HumidityWarning::High) {
      u8g2_DrawFrame(g, rhStart, 0, boxW, 12);
      text(g, rhStart + 2, 10, rh);
    } else {
      u8g2_DrawBox(g, rhStart, 0, boxW, 12);
      u8g2_SetDrawColor(g, 0);
      u8g2_SetFontMode(g, 1);
      text(g, rhStart + 2, 10, rh);
      u8g2_SetFontMode(g, 0);
      u8g2_SetDrawColor(g, 1);
    }
  }

  const char *zigbee = nullptr;
  if (m.zigbee == ZigbeeState::Pairing) {
    zigbee = "ZB?";
  } else if (m.zigbee == ZigbeeState::Failed) {
    zigbee = "ZB!";
  }
  u8g2_SetFont(g, kFontSmall);
  constexpr int kGap = 4;
  int groupW = (zigbee ? textWidth(g, zigbee) : 0) + (m.suspect ? kWarningIconW : 0) +
               (zigbee && m.suspect ? kGap : 0);
  int x = tempEnd + (rhStart - tempEnd + 1 - groupW) / 2;
  if (m.suspect) {
    drawWarningIcon(g, x, 1);
    x += kWarningIconW + kGap;
  }
  if (zigbee != nullptr) {
    text(g, x, 9, zigbee);
  }
  u8g2_DrawHLine(g, 0, 13, kWidth);
}

// Other pages: title left, page position dots right, and the warning sign
// left of the dots while readings are suspect.
void drawTitleHeader(u8g2_t *g, const char *title, Page page, const DisplayModel &m) {
  u8g2_SetFont(g, kFontMedium);
  text(g, 1, 10, title);

  constexpr int kDot = 4, kGap = 3;
  int x = kRight + 1 - (kPageCount * (kDot + kGap) - kGap);
  if (m.suspect) {
    drawWarningIcon(g, x - kWarningIconW - kGap, 1);
  }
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
  drawTitleHeader(g, "US AQI", Page::Aqi, m);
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
  // The unit in the small font: the medium font's descenders under "\xC2\xB5g"
  // would touch the rule below the title.
  drawTitleHeader(g, "PM", Page::Particles, m);
  u8g2_SetFont(g, kFontSmall);
  text(g, 21, 10, "\xC2\xB5g/m\xC2\xB3");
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
  drawTitleHeader(g, "VOC / NOx", Page::Gas, m);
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

// Status pages: label column, value column, four rows.
constexpr int kValueX = 43;
constexpr int kRowY[] = {25, 37, 49, 61};

// The small font's glyphs reach 8 rows above the baseline and 1 below. An
// inverted box spans rows baseline-9 .. baseline+1, which touches nothing
// only where the row above has no descenders: use it on the fixed labels
// ("Faults", "RH>80%") and on the last row.
constexpr int kBoxAbove = 9, kBoxBelow = 1;

// Draws `s` in the small font, or in the 5 px font if it would run past the
// right edge.
void textFitted(u8g2_t *g, int x, int y, const char *s) {
  u8g2_SetFont(g, kFontSmall);
  if (x + textWidth(g, s) - 1 > kRight) {
    u8g2_SetFont(g, kFontSerial);
    y -= 1;  // centre the smaller glyphs on the row
  }
  text(g, x, y, s);
  u8g2_SetFont(g, kFontSmall);
}

void textMaybeInverted(u8g2_t *g, int x, int y, bool inverted, const char *s) {
  if (inverted) {
    textInverted(g, x, y, y - kBoxAbove, y + kBoxBelow, s);
  } else {
    text(g, x, y, s);
  }
}

// Exposure time: minutes below an hour, hours below 1000 h, days above.
void formatDuration(char *buf, size_t len, uint32_t seconds) {
  if (seconds < 3600) {
    snprintf(buf, len, "%lum", (unsigned long)(seconds / 60));
  } else if (seconds < 1000UL * 3600) {
    snprintf(buf, len, "%luh", (unsigned long)(seconds / 3600));
  } else {
    snprintf(buf, len, "%lud", (unsigned long)(seconds / 86400));
  }
}

const char *zigbeeStateText(const DisplayModel &m, char *buf, size_t len) {
  switch (m.zigbee) {
    case ZigbeeState::Off: return "off";
    case ZigbeeState::Pairing:
      snprintf(buf, len, "pairing %lu:%02lu", (unsigned long)(m.zigbeePairingSeconds / 60),
               (unsigned long)(m.zigbeePairingSeconds % 60));
      return buf;
    case ZigbeeState::Joined: return "joined";
    case ZigbeeState::Failed: return "error";
  }
  return "";
}

const char *sensorStateText(const DisplayModel &m, char *buf, size_t len) {
  switch (m.sensorState) {
    case SensorState::Starting: return "starting";
    case SensorState::NotFound: return "not found";
    case SensorState::Error: return "error";
    case SensorState::WarmingUp:
      snprintf(buf, len, "warm-up %u%%", m.warmupPercent);
      return buf;
    case SensorState::Measuring:
      if (m.faults.any()) return "FAULT";
      if (m.faults.checkPowerFan) return "check power/fan";
      if (m.humidityWarning == HumidityWarning::Condensing) return "RH>95% suspect";
      return "ok";
  }
  return "";
}

// The fault row. While faults are active: which ones, with the "Faults" label
// inverted. Otherwise: how often each kind has occurred, e.g. "fan 2  pm 1",
// so a brief fault is not lost.
void drawFaults(u8g2_t *g, int y, const DisplayModel &m) {
  static const char *const kLabels[kFaultKindCount] = {"fan", "pwr", "pm",
                                                       "co2", "gas", "rht"};
  char entries[kFaultKindCount][12];
  int n = 0;
  bool anyActive = false;
  for (uint8_t i = 0; i < kFaultKindCount; i++) {
    anyActive |= faultActive(m.faults, (FaultKind)i);
  }
  for (uint8_t i = 0; i < kFaultKindCount; i++) {
    uint16_t count = m.health.faultCounts[i];
    if (anyActive) {
      if (!faultActive(m.faults, (FaultKind)i)) continue;
      snprintf(entries[n++], sizeof(entries[0]), "%s", kLabels[i]);
    } else if (count > 999) {
      snprintf(entries[n++], sizeof(entries[0]), "%s 999+", kLabels[i]);
    } else if (count > 0) {
      snprintf(entries[n++], sizeof(entries[0]), "%s %u", kLabels[i], count);
    }
  }
  textMaybeInverted(g, 1, y, anyActive, "Faults");
  if (n == 0) {
    text(g, kValueX, y, "none");
    return;
  }

  // All entries in the small font if they fit, else in the 5 px font, else
  // as many as fit followed by "+".
  constexpr int kEntryGap = 5;
  auto width = [&](int shown) {
    int w = 0;
    for (int i = 0; i < shown; i++) w += textWidth(g, entries[i]) + kEntryGap;
    return shown < n ? w + textWidth(g, "+") : w - kEntryGap;
  };
  constexpr int kAvailable = kRight - kValueX + 1;
  int shown = n;
  int ty = y;
  if (width(n) > kAvailable) {
    u8g2_SetFont(g, kFontSerial);
    ty = y - 1;  // centre the smaller glyphs on the row
    while (shown > 1 && width(shown) > kAvailable) shown--;
  }
  int x = kValueX;
  for (int i = 0; i < shown; i++) {
    text(g, x, ty, entries[i]);
    x += textWidth(g, entries[i]) + kEntryGap;
  }
  if (shown < n) text(g, x, ty, "+");
  u8g2_SetFont(g, kFontSmall);
}

// Time at 80+ and 90+ %RH, e.g. "12h  >90% 3m"; the threshold of a warning
// that is active right now is shown inverted.
void drawHumidityExposure(u8g2_t *g, int y, const DisplayModel &m) {
  char high[8], veryHigh[8];
  formatDuration(high, sizeof(high), m.health.secondsHighRh);
  formatDuration(veryHigh, sizeof(veryHigh), m.health.secondsVeryHighRh);
  bool highWarning = m.humidityWarning == HumidityWarning::High;
  bool veryHighWarning = m.humidityWarning == HumidityWarning::VeryHigh ||
                         m.humidityWarning == HumidityWarning::Condensing;

  textMaybeInverted(g, 1, y, highWarning, "RH>80%");
  int x = kValueX;
  text(g, x, y, high);
  x += textWidth(g, high) + 6;
  textMaybeInverted(g, x, y, veryHighWarning, ">90%");
  x += textWidth(g, ">90%") + 6;
  text(g, x, y, veryHigh);
}

void drawStatus(u8g2_t *g, const DisplayModel &m) {
  drawTitleHeader(g, "Status", Page::Status, m);
  u8g2_SetFont(g, kFontSmall);

  char buf[24];
  text(g, 1, kRowY[0], "Zigbee");
  text(g, kValueX, kRowY[0], zigbeeStateText(m, buf, sizeof(buf)));

  text(g, 1, kRowY[1], "SEN66");
  textFitted(g, kValueX, kRowY[1], sensorStateText(m, buf, sizeof(buf)));

  drawFaults(g, kRowY[2], m);

  drawHumidityExposure(g, kRowY[3], m);
}

void drawDevice(u8g2_t *g, const DisplayModel &m) {
  drawTitleHeader(g, "Device", Page::Device, m);
  char buf[24];
  u8g2_SetFont(g, kFontSmall);

  uint32_t s = m.uptimeSeconds;
  snprintf(buf, sizeof(buf), "%lud %02lu:%02lu", (unsigned long)(s / 86400),
           (unsigned long)(s / 3600 % 24), (unsigned long)(s / 60 % 60));
  text(g, 1, kRowY[0], "Uptime");
  text(g, kValueX, kRowY[0], buf);

  text(g, 1, kRowY[1], "Serial");
  // Serial numbers are up to 16 characters; a 5 px font fits them.
  u8g2_SetFont(g, kFontSerial);
  text(g, kValueX, kRowY[1] - 1, m.sensorSerial[0] ? m.sensorSerial : "-");
  u8g2_SetFont(g, kFontSmall);

  text(g, 1, kRowY[2], "SEN66");
  if (m.sensorFirmware[0]) {
    snprintf(buf, sizeof(buf), "firmware %s", m.sensorFirmware);
    text(g, kValueX, kRowY[2], buf);
  } else {
    text(g, kValueX, kRowY[2], "-");
  }

  text(g, 1, kRowY[3], "tinyAQ");
  text(g, kValueX, kRowY[3], "v" TINYAQ_FIRMWARE_VERSION);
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
  drawTitleHeader(g, "SEN66", page, m);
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

void drawHoldCountdown(u8g2_t *g, const DisplayModel &m) {
  u8g2_SetFont(g, kFontMedium);
  textCentered(g, 10, m.holdAction == ZigbeeHoldAction::Pair ? "Zigbee pair" : "Zigbee reset");
  // One row lower than the other pages' rule: the "g" reaches row 12.
  u8g2_DrawHLine(g, 0, 14, kWidth);

  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 27, "Keep holding");
  char buf[8];
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)screens::holdSecondsLeft(m.buttonHeldMs));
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
  textCentered(g, 26, "tinyAQ");
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 42, "SEN66 + NanoC6");
  textCentered(g, 56, "v" TINYAQ_FIRMWARE_VERSION);
}

void drawForgetting(u8g2_t *g) {
  u8g2_ClearBuffer(g);
  u8g2_SetFont(g, kFontMedium);
  textCentered(g, 26, "Zigbee reset");
  u8g2_SetFont(g, kFontSmall);
  textCentered(g, 42, "Pairing forgotten");
  char buf[24];
  snprintf(buf, sizeof(buf), "Hold %lu s to pair", (unsigned long)(BUTTON_HOLD_MS / 1000));
  textCentered(g, 56, buf);
}

void drawPage(u8g2_t *g, Page page, const DisplayModel &m) {
  u8g2_ClearBuffer(g);
  if (m.buttonHeldMs >= BUTTON_LONG_PRESS_HINT_MS) {
    drawHoldCountdown(g, m);
    return;
  }
  if (page != Page::Status && page != Page::Device) {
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
    case Page::Device: drawDevice(g, m); break;
  }
}

uint32_t holdSecondsLeft(uint32_t heldMs) {
  uint32_t remainingMs = heldMs >= BUTTON_HOLD_MS ? 0 : BUTTON_HOLD_MS - heldMs;
  return (remainingMs + 999) / 1000;
}

}  // namespace screens
