// Renders every screen of src/screens.cpp into PNG files, so the UI can be
// checked pixel by pixel without hardware. Run tools/oled-preview/render.sh.

#include <zlib.h>

#include <string>
#include <vector>

#include "screens.h"

namespace {

constexpr int kScale = 4;

void put32(std::vector<uint8_t> &v, uint32_t x) {
  for (int s = 24; s >= 0; s -= 8) v.push_back((uint8_t)(x >> s));
}

void chunk(FILE *f, const char *type, const std::vector<uint8_t> &data) {
  std::vector<uint8_t> buf;
  put32(buf, (uint32_t)data.size());
  buf.insert(buf.end(), type, type + 4);
  buf.insert(buf.end(), data.begin(), data.end());
  uint32_t crc = crc32(0, buf.data() + 4, (uInt)(buf.size() - 4));
  put32(buf, crc);
  fwrite(buf.data(), 1, buf.size(), f);
}

// Writes the frame buffer as an 8-bit greyscale PNG, scaled up, lit pixels
// white on black like the real panel.
bool writePng(u8g2_t *g, const std::string &path) {
  const int w = u8g2_GetDisplayWidth(g), h = u8g2_GetDisplayHeight(g);
  const uint8_t *fb = u8g2_GetBufferPtr(g);
  const int tileWidth = u8g2_GetBufferTileWidth(g);

  std::vector<uint8_t> raw;
  for (int y = 0; y < h * kScale; y++) {
    raw.push_back(0);  // filter: none
    for (int x = 0; x < w * kScale; x++) {
      int px = x / kScale, py = y / kScale;
      // SSD1306-style vertical byte layout: 8 rows per byte, LSB on top.
      bool on = fb[(py / 8) * tileWidth * 8 + px] & (1 << (py % 8));
      raw.push_back(on ? 0xFF : 0x00);
    }
  }
  uLongf zlen = compressBound((uLong)raw.size());
  std::vector<uint8_t> z(zlen);
  if (compress(z.data(), &zlen, raw.data(), (uLong)raw.size()) != Z_OK) return false;
  z.resize(zlen);

  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return false;
  static const uint8_t sig[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  fwrite(sig, 1, sizeof(sig), f);
  std::vector<uint8_t> ihdr;
  put32(ihdr, (uint32_t)(w * kScale));
  put32(ihdr, (uint32_t)(h * kScale));
  ihdr.insert(ihdr.end(), {8, 0, 0, 0, 0});  // 8-bit greyscale
  chunk(f, "IHDR", ihdr);
  chunk(f, "IDAT", z);
  chunk(f, "IEND", {});
  fclose(f);
  return true;
}

DisplayModel typical() {
  DisplayModel m;
  m.sensorState = SensorState::Measuring;
  m.readings.pm1 = 2.1f;
  m.readings.pm25 = 3.4f;
  m.readings.pm4 = 4.0f;
  m.readings.pm10 = 4.4f;
  m.readings.temperature = 23.4f;
  m.readings.humidity = 45.2f;
  m.readings.vocIndex = 102;
  m.readings.noxIndex = 1;
  m.readings.co2 = 612;
  m.zigbee = ZigbeeState::Joined;
  m.sensorSerial = "8D2A6F1C7B3E0459";
  m.sensorFirmware = "4.0";
  m.uptimeSeconds = 2 * 86400 + 3 * 3600 + 25 * 60;
  m.health.secondsHighRh = 12 * 3600 + 40 * 60;
  m.health.secondsVeryHighRh = 25 * 60;
  return m;
}

// Humid tropical room: `rh` with the matching warning.
DisplayModel humid(float rh, HumidityWarning warning) {
  DisplayModel m = typical();
  m.readings.temperature = 29.6f;
  m.readings.humidity = rh;
  m.humidityWarning = warning;
  m.suspect = warning == HumidityWarning::Condensing;
  return m;
}

}  // namespace

int main(int argc, char **argv) {
  std::string out = argc > 1 ? argv[1] : ".";
  u8g2_t g;
  u8g2_Setup_ssd1306_128x64_noname_f(&g, U8G2_R0, u8x8_byte_empty, u8x8_dummy_cb);
  u8g2_InitDisplay(&g);

  int failures = 0;
  auto save = [&](const char *name) {
    std::string path = out + "/" + name + ".png";
    if (!writePng(&g, path)) {
      fprintf(stderr, "failed to write %s\n", path.c_str());
      failures++;
    }
  };
  auto page = [&](const char *name, Page p, const DisplayModel &m) {
    screens::drawPage(&g, p, m);
    save(name);
  };

  screens::drawBoot(&g);
  save("01-boot");

  DisplayModel m = typical();
  page("02-dashboard", Page::Dashboard, m);

  DisplayModel busy = typical();
  busy.readings.temperature = -12.3f;
  busy.readings.humidity = 100;
  busy.readings.co2 = 12345;
  busy.readings.pm25 = 1234.5f;
  busy.readings.vocIndex = 500;
  busy.readings.noxIndex = 500;
  busy.zigbee = ZigbeeState::Pairing;
  page("03-dashboard-extremes-pairing", Page::Dashboard, busy);

  DisplayModel missing = typical();
  missing.readings.co2 = NAN;
  missing.readings.noxIndex = NAN;
  missing.zigbee = ZigbeeState::Failed;
  page("04-dashboard-missing-values", Page::Dashboard, missing);

  DisplayModel moderate = typical();
  moderate.readings.pm25 = 23.0f;
  page("05-aqi-moderate", Page::Aqi, moderate);
  DisplayModel hazardous = typical();
  hazardous.readings.pm25 = 312.0f;
  page("06-aqi-hazardous", Page::Aqi, hazardous);

  page("07-particles", Page::Particles, moderate);
  page("08-gas", Page::Gas, m);
  page("09-status", Page::Status, m);

  // Every fault at once, with counts: the longest the fault row can get.
  DisplayModel faulty = typical();
  faulty.faults.fan = faulty.faults.rht = faulty.faults.gas = true;
  faulty.faults.co2 = faulty.faults.pm = faulty.faults.checkPowerFan = true;
  for (uint16_t &count : faulty.health.faultCounts) count = 3;
  faulty.health.faultCounts[0] = 12;
  faulty.suspect = true;
  faulty.zigbee = ZigbeeState::Pairing;
  faulty.zigbeePairingSeconds = 154;
  page("10-status-faults", Page::Status, faulty);

  DisplayModel warm;
  warm.sensorState = SensorState::WarmingUp;
  warm.warmupPercent = 42;
  warm.readings.temperature = 23.4f;
  warm.readings.humidity = 45.2f;
  page("11-warmup", Page::Dashboard, warm);

  DisplayModel starting;
  page("12-sensor-starting", Page::Dashboard, starting);

  DisplayModel notFound;
  notFound.sensorState = SensorState::NotFound;
  notFound.sensorRetryInSeconds = 4;
  page("13-sensor-not-found", Page::Dashboard, notFound);

  DisplayModel error;
  error.sensorState = SensorState::Error;
  error.sensorError = "read: Received NACK on transmit of data";
  error.sensorRetryInSeconds = 5;
  page("14-sensor-error", Page::Aqi, error);

  DisplayModel holding = typical();
  holding.buttonHeldMs = 2300;
  holding.holdAction = ZigbeeHoldAction::Forget;
  page("15-reset-countdown", Page::Dashboard, holding);

  screens::drawForgetting(&g);
  save("16-resetting");

  // A fan fault blanks every value (Sensirion: all values most likely wrong).
  DisplayModel fanFault = typical();
  fanFault.readings = Readings();
  fanFault.faults.fan = true;
  fanFault.suspect = true;
  page("17-dashboard-fan-fault", Page::Dashboard, fanFault);

  // A PM fault blanks PM only; with Zigbee pairing the header holds both marks.
  DisplayModel pmFault = typical();
  pmFault.readings.pm1 = pmFault.readings.pm25 = NAN;
  pmFault.readings.pm4 = pmFault.readings.pm10 = NAN;
  pmFault.faults.pm = true;
  pmFault.suspect = true;
  pmFault.zigbee = ZigbeeState::Pairing;
  page("18-dashboard-pm-fault-pairing", Page::Dashboard, pmFault);
  page("19-particles-fault", Page::Particles, pmFault);

  page("20-dashboard-humidity-high", Page::Dashboard, humid(84, HumidityWarning::High));
  page("21-dashboard-humidity-very-high", Page::Dashboard,
       humid(92, HumidityWarning::VeryHigh));
  DisplayModel condensing = humid(97, HumidityWarning::Condensing);
  page("22-dashboard-condensing", Page::Dashboard, condensing);

  // Past faults (not active now) while the 80 %RH warning is on.
  DisplayModel counters = humid(84, HumidityWarning::High);
  counters.health.secondsHighRh = 140 * 3600;
  counters.health.secondsVeryHighRh = 6 * 3600;
  counters.health.faultCounts[(int)FaultKind::Fan] = 1;
  counters.health.faultCounts[(int)FaultKind::Pm] = 2;
  page("23-status-counters", Page::Status, counters);

  DisplayModel power = typical();
  power.faults.fanSpeedWarning = power.faults.checkPowerFan = true;
  power.health.faultCounts[(int)FaultKind::Power] = 1;
  power.suspect = true;
  page("24-status-check-power", Page::Status, power);

  page("25-status-condensing", Page::Status, condensing);
  page("26-device", Page::Device, m);

  // Zigbee by button: not paired (standalone; the dashboard shows nothing,
  // like 02), holding to pair, looking for a network (dashboard: see 03),
  // and a stack failure.
  DisplayModel standalone = typical();
  standalone.zigbee = ZigbeeState::Off;
  page("27-status-zigbee-off", Page::Status, standalone);
  DisplayModel holdPair = standalone;
  holdPair.buttonHeldMs = 2300;
  holdPair.holdAction = ZigbeeHoldAction::Pair;
  page("28-pair-countdown", Page::Dashboard, holdPair);
  DisplayModel pairing = typical();
  pairing.zigbee = ZigbeeState::Pairing;
  pairing.zigbeePairingSeconds = 180;
  page("29-status-pairing", Page::Status, pairing);
  DisplayModel failed = typical();
  failed.zigbee = ZigbeeState::Failed;
  page("30-status-zigbee-error", Page::Status, failed);

  printf("wrote previews to %s\n", out.c_str());
  return failures == 0 ? 0 : 1;
}
