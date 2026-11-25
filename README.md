# tinyAQ

Firmware for a small indoor air quality monitor:

- **M5Stack NanoC6** (ESP32-C6) as the controller
- **Sensirion SEN66**: PM1.0 / PM2.5 / PM4.0 / PM10, temperature, humidity, VOC index, NOx index, CO2
- **128x64 I2C OLED** (1.3" SSD1306 or SH1106, 4-pin) for the local display
- **Zigbee end device** reporting to Home Assistant (ZHA or Zigbee2MQTT)
- The NanoC6's RGB LED shows the air quality colour

The screen layout is modelled on the AirGradient ONE (OneOpenAir) OLED dashboard.

![Dashboard](docs/screens/02-dashboard.png)

## Hardware and wiring

The NanoC6 has a single Grove port (HY2.0-4P). The SEN66 and the OLED share its I2C bus.

> **The SEN66 runs on 3.3 V only.** Its supply must stay between 3.15 V and 3.6 V including ripple, and 3.6 V is also its absolute maximum: 5 V can destroy it.
> Keep the ripple under 30 mV peak-to-peak. The sensor draws about 110 mA, with 350 mA peaks.
> The Grove port supplies **5 V**, so you need a 3.3 V low-dropout regulator rated for at least 500 mA, for example an AP2112K-3.3 module. An AMS1117-3.3 drops about 1.1 V, which leaves little margin from a 5 V USB rail during the 350 mA peaks.
> Put a 10 uF (or larger) ceramic capacitor across VDD and GND at the sensor, and check with a multimeter that VDD at the sensor's connector stays between 3.15 V and 3.6 V while it runs.
> Power the OLED from the same 3.3 V rail. OLED modules pull SDA/SCL up to their supply voltage, and the ESP32-C6 pins are not 5 V tolerant.

| NanoC6 Grove wire | Signal | 3.3 V regulator | SEN66 (6-pin JST GH) | OLED (4-pin) |
| --- | --- | --- | --- | --- |
| Black | GND | GND | pin 2 (GND) | GND |
| Red | 5 V | IN | - | - |
| - | 3.3 V | OUT | pin 1 (VDD) | VCC |
| Yellow | G2 = SDA | - | pin 3 (SDA) | SDA |
| White | G1 = SCL | - | pin 4 (SCL) | SCL |

- SEN66 pins 5 (GND) and 6 (VDD) are bridged inside the sensor to pins 2 and 1, so you can leave them unconnected.
- The bus needs pull-up resistors to 3.3 V on SDA and SCL. Most OLED modules already have them (4.7-10 kOhm). If yours does not, add 10 kOhm from each line to 3.3 V. The ESP32's internal pull-ups are too weak on their own.
- Keep the SEN66 cable as short as you can: ideally under 10 cm, never over 50 cm (Sensirion's limit). Use conductors no thinner than AWG26. Many ready-made JST-GH cables are AWG28 or AWG30, which is too thin. Use crimped connectors, not a breadboard.
- Keep the sensor away from the NanoC6 and the regulator, and below them, so their heat does not raise the temperature reading.
- The bus runs at 100 kHz because the SEN66 supports standard mode only.

Onboard parts used:

| Part | GPIO |
| --- | --- |
| Button | G9 (also the boot/download-mode button) |
| WS2812 RGB LED | data G20, power enable G19 |

## Placing and looking after the sensor

The SEN66 is the expensive part. The firmware cannot protect it from these, so check them when you build and place the device:

- **Orientation.** The air openings must face sideways. Openings facing up or down collect dust inside the sensor and age it faster (Sensirion). The inlets and the outlet each need free access to the room air, apart from each other so the sensor does not breathe its own exhaust, and sealed off from the inside of the case.
- **Airflow and sun.** Keep it out of fan and air-con streams (anything above about 1 m/s) and out of direct sun.
- **Humidity.** Sensirion recommends 20-80 %RH. 90 %RH is the short-term limit, and the sensor **must never get wet from condensation**: that can drift the VOC and NOx readings for good or destroy the sensor. In a tropical climate:
  - Keep the device in an air-conditioned or well-ventilated living space. Not a bathroom, a balcony, next to a window, a kettle, a rice cooker or cooking steam.
  - Condensation happens when the device is colder than the air's dew point, for example after sitting in an air-con draft when the air-con stops and humid air comes in, or when a cold device is carried outdoors. Let a cold device warm up in a closed bag before it meets humid air.
  - Leave it powered all the time; the sensor is made for 24 h operation.
  - The device counts the time spent above 80 and 90 %RH and warns you (see [Warnings](#warnings)). Above 95 %RH it marks all readings as suspect.
  - Store a spare SEN66 in its sealed bag in an air-conditioned room or a dry cabinet (20-60 %RH, below 30 degC).
- **Chemicals.** Solvents (alcohol, acetone), bleach, ammonia and other cleaners, mould sprays, ozone generators and "ionizer" purifiers can damage the gas sensors permanently. Never clean the sensor, and never blow compressed air into it. Let 3D-printed parts and glue air out for some days before you fit the sensor, and keep tape and hot glue away from it.
- **Handling.** Do not touch the filter in the round inlet or put anything into the openings. Replace a sensor that fell more than 1 m onto a hard floor.
- **CO2 calibration.** The CO2 sensor recalibrates itself against fresh air (about 400 ppm). Air the room out fully at least once a week.

Pins are taken from M5Stack's NanoC6 page (<https://docs.m5stack.com/en/core/M5NanoC6>) and the `m5stack_nanoc6` variant of the Arduino-ESP32 core.

## Build and upload

You need [PlatformIO Core](https://platformio.org/install/cli) (`pip install platformio` or `uv tool install platformio`).
Everything else (toolchain, Arduino-ESP32 core, libraries) is pinned in `platformio.ini` and downloaded on the first build:

| Component | Version |
| --- | --- |
| pioarduino platform-espressif32 | 55.03.312-1 (Arduino-ESP32 core 3.3.12, ESP-IDF 5.5.5) |
| Sensirion I2C SEN66 | 1.3.1 (with Sensirion Core 0.7.3) |
| U8g2 | 2.36.18 |

Zigbee on the ESP32-C6 needs Arduino-ESP32 core 3.x. The project uses the community [pioarduino](https://github.com/pioarduino/platform-espressif32) platform, which tracks core 3.x; M5Stack's own NanoC6 PlatformIO instructions use it too.

```sh
pio run                 # build the firmware (env nanoc6)
pio run -t upload       # build and flash over USB-C
pio device monitor      # serial log at 115200 baud
```

If the upload cannot find the board, put the NanoC6 into download mode: unplug USB, hold the button (G9), plug USB back in, release, and upload again.

The build uses the `zigbee.csv` partition table (4 MB flash, with the `zb_storage` and `zb_fct` partitions the Zigbee stack needs). It sets `-DZIGBEE_MODE_ED`, which links the end-device build of the Zigbee stack. The board definition is in `boards/m5stack-nanoc6.json`.

## OLED controller: SSD1306 or SH1106

The controller is a single line in `src/config.h`:

```c
#define TINYAQ_OLED_CONTROLLER TINYAQ_OLED_SSD1306   // or TINYAQ_OLED_SH1106
```

Most 1.3" modules are SH1106, even when the listing says SSD1306. Most 0.96" modules are SSD1306. To tell which one you have, flash once and look at the screen:

- **Correct**: the frame lines touch both side edges evenly, and the text is crisp.
- **Wrong** (SH1106 driven as SSD1306): the image is shifted by 2 pixels, and you see a column of random pixels on one edge. Sometimes only part of the screen updates. Switch to `TINYAQ_OLED_SH1106`.
- **Wrong** (SSD1306 driven as SH1106): the image is shifted the other way, or the screen stays dark or garbled. Switch to `TINYAQ_OLED_SSD1306`.

Set `TINYAQ_OLED_FLIP` in the same file to `true` to rotate the picture by 180 degrees. The OLED is found at I2C address 0x3C or 0x3D automatically.

## Hardware test

Before flashing the firmware, you can check the OLED and the button with a small test program. It uses the same pins and the same `TINYAQ_OLED_CONTROLLER` / `TINYAQ_OLED_FLIP` settings from `src/config.h`, but has no sensor or Zigbee code.

```sh
pio run -e oled-button-test -t upload   # build and flash the test
pio device monitor                      # serial log at 115200 baud
```

What you should see:

1. **Start screen**: "tinyAQ OLED test", "Press the button", and the controller and I2C address in use. A 1-pixel frame runs along all four edges, with a filled square in the top-left corner and an empty one in the bottom-right. If the frame is missing on one side, or a column of noise appears, switch the controller (see above). If the filled square is bottom-right, the picture is rotated; change `TINYAQ_OLED_FLIP`.
2. **Press and hold**: "Button down" with a bar that fills over 1 s.
3. **Short press** (release before the bar is full): "Button pressed" with a counter. Each press adds one and swaps between white-on-black and black-on-white.
4. **Long press** (hold until the bar is full): a checkerboard over the whole panel with "Long press". Look for dead pixels.

| | |
| --- | --- |
| ![Start](docs/screens/test-1-start.png) | ![Button down](docs/screens/test-2-button-down.png) |
| ![Short press 1](docs/screens/test-3-short-press-1.png) | ![Short press 2](docs/screens/test-4-short-press-2.png) |
| ![Long press](docs/screens/test-5-long-press.png) | |

The serial log shows every event, so you can tell a dead screen from a dead button:

```
[test] tinyAQ OLED + button test
[test] SDA G2, SCL G1, button G9, controller SSD1306
[test] OLED found at 0x3C, driving it as SSD1306
[test] button down
[test] short press #1 (142 ms)
[test] button down
[test] long press #1
[test] button up after long press (1630 ms)
```

If no OLED answers, the log says `ERROR: no OLED found at 0x3C/0x3D`, lists every I2C address that does answer, and keeps looking every 3 s, so you can fix the wiring with the test running. Button events are still logged.

When the test passes, flash the firmware with `pio run -e nanoc6 -t upload`.

## Using it

### Start-up

1. A boot screen with the firmware version appears.
2. The SEN66 starts measuring. While values are still missing, the display shows **Warming up** with a progress bar, and the LED breathes blue. Temperature and humidity appear after about 1 s, CO2 after about 6 s, and the NOx index after about 11 s.
3. Then the dashboard appears.

How long until each value is trustworthy:

- PM: 30 s. PM values reach Home Assistant only after that.
- VOC index: about 1 hour. NOx index: about 6 hours. Both indices adapt to your room and are relative values.
- CO2: after about 2 days of operation that include fresh air (see [Placing and looking after the sensor](#placing-and-looking-after-the-sensor)).

A restart of the NanoC6 (crash, update, Zigbee reset) does not restart this learning: the firmware stops and restarts the measurement instead of resetting the sensor. Only if that fails does it reset the sensor. A power cut restarts the learning, because the sensor loses it too.

### Screens

A short button press shows the next screen, in the order below, and the last one wraps back to the dashboard. The screens do not change by themselves: each stays until the button is pressed. To rotate the first four automatically, set `DISPLAY_AUTO_ROTATE` to `true` in `src/config.h`: the dashboard then stays for 10 s and the others for 5 s (`DISPLAY_DASHBOARD_MS`, `DISPLAY_SECONDARY_MS`), and Status and Device return to the dashboard after 30 s (`DISPLAY_STATUS_MS`).

| Screen | Shows |
| --- | --- |
| Dashboard | Temperature and humidity header. CO2 (ppm) and PM2.5 (ug/m3) in large digits. VOC and NOx index on the side. |
| US AQI | US AQI from PM2.5 (EPA breakpoints, 2024 revision), its category, and a six-segment scale. |
| PM | PM1.0, PM2.5, PM4.0 and PM10 in ug/m3. |
| VOC / NOx | Both indices in large digits. 100 (VOC) and 1 (NOx) are the 24 h average of your room; higher values mean more than usual. |
| Status | Zigbee state, sensor state, sensor faults, and the time spent at 80+ and 90+ %RH. |
| Device | Uptime, sensor serial number, sensor firmware version, tinyAQ firmware version. |

| | |
| --- | --- |
| ![US AQI](docs/screens/05-aqi-moderate.png) | ![PM](docs/screens/07-particles.png) |
| ![VOC / NOx](docs/screens/08-gas.png) | ![Status](docs/screens/09-status.png) |
| ![Device](docs/screens/26-device.png) | ![Warm-up](docs/screens/11-warmup.png) |
| ![Sensor not found](docs/screens/13-sensor-not-found.png) | |

When the device is not joined to a Zigbee network, the dashboard header shows `ZB?`. `ZB!` means the Zigbee stack failed to start (see the serial log). While joined, nothing is shown, as on the AirGradient display.

If the SEN66 does not answer, the display shows **Not found** and tries again. If it stops answering while measuring, the display shows **Sensor error** with the driver's message and restarts the sensor. While it keeps failing, the wait between attempts doubles from 5 s up to 5 minutes, and **Retry in N s** counts it down. Missing values are shown as `-` and reported to Home Assistant as unknown.

### Warnings

The SEN66 reports faults of its fan, its PM, CO2, gas (VOC and NOx) and temperature/humidity parts. Sensirion says the values of a faulty part are most likely wrong, and a fan fault makes all of them wrong. So while a fault is reported:

- the affected values show as `-` and Home Assistant shows them as unknown (a fan fault blanks every value);
- a warning sign appears in the header of every screen, the LED flashes red twice every 3 s over the air-quality colour, and Home Assistant's "readings suspect" sensor turns on;
- the Status screen shows `FAULT`, and its **Faults** row (label inverted) lists the faulty parts. Once the fault is gone, the same row counts how often each kind has occurred (`fan`, `pwr`, `pm`, `co2`, `gas`, `rht`), so a brief fault is not lost.

A fan speed warning that lasts more than a minute usually means a weak power supply or a failing fan. The Status screen then shows `check power/fan`, counted as `pwr`. Check the supply voltage at the sensor (see [Hardware and wiring](#hardware-and-wiring)).

High humidity shows on the humidity value in the dashboard header:

| Header | Meaning |
| --- | --- |
| Humidity in a frame | At or above 80 %RH for more than an hour: outside Sensirion's recommended range. |
| Humidity inverted | At or above 90 %RH: beyond the sensor's short-term limit. Move the device somewhere drier. |
| Inverted, with the warning sign | At or above 95 %RH: condensation is possible, and every reading is marked as suspect, on the screen and in Home Assistant. |

The Status screen shows the total time spent at 80+ and at 90+ %RH (minutes, then hours, then days), with the active threshold inverted. These counters and the fault counts are kept in flash and survive restarts; they are saved once an hour, or 10 minutes after a new fault. A full flash erase (`pio run -t erase`) clears them.

| | |
| --- | --- |
| ![Fan fault](docs/screens/17-dashboard-fan-fault.png) | ![Fault list](docs/screens/10-status-faults.png) |
| ![Humidity above 80 % for an hour](docs/screens/20-dashboard-humidity-high.png) | ![Humidity above 90 %](docs/screens/21-dashboard-humidity-very-high.png) |
| ![Condensing humidity](docs/screens/22-dashboard-condensing.png) | ![Status with counters](docs/screens/23-status-counters.png) |

These screenshots are rendered from the firmware's drawing code with the same U8g2 fonts (`tools/oled-preview/render.sh`), so they match the device pixel for pixel.

### RGB LED

| LED | Meaning |
| --- | --- |
| Green / yellow / orange / red / purple / dark red | Air quality: the worse of the PM2.5 AQI category and the CO2 band (<800, <1000, <1500, <2000, <3000, above 3000 ppm) |
| Blue, breathing | Sensor warming up |
| Red, blinking | SEN66 not found or failing |
| Air-quality colour with two short red flashes every 3 s | The SEN66 reports a fault, or a lasting fan speed warning (see [Warnings](#warnings)) |
| White, fast blink | Zigbee identify request, or the button is being held for a reset |

`LED_MODE` in `src/config.h` selects PM2.5 only, CO2 only, the worse of both (default), or off. `LED_BRIGHTNESS` sets the brightness.

### Button

- **Short press**: next screen.
- **Hold 5 s**: Zigbee factory reset. After 1 s the display counts down. Releasing before the end cancels. At the end, the device leaves the network, erases its Zigbee settings, reboots, and starts pairing again.

## Home Assistant via Zigbee

The NanoC6 joins as a mains-powered Zigbee end device (receiver always on). It needs a Zigbee coordinator, for example a ZBT-1, SkyConnect, Sonoff dongle or SLZB-06, used by either ZHA or Zigbee2MQTT.

| Endpoint | Cluster | Value |
| --- | --- | --- |
| 10 | Temperature Measurement (0x0402) and Relative Humidity (0x0405) | degC, %RH |
| 11 | Carbon Dioxide (0x040D) | ppm |
| 12 | PM2.5 Measurement (0x042A) | ug/m3 |
| 13 | Analog Input (0x000C), description "PM1.0" | ug/m3 |
| 14 | Analog Input, description "PM10" | ug/m3 |
| 15 | Analog Input, description "VOC index" | index |
| 16 | Analog Input, description "NOx index" | index |
| 17 | Binary Input (0x000F), description "Readings suspect" | on / off |

Zigbee has no standard clusters for PM1.0, PM10 or the Sensirion indices, so those four values are sent as Analog Input endpoints. PM4.0 is shown on the display only.

When a value is not available (warm-up, a sensor fault, a sensor failure), the device reports Zigbee's "invalid" value for it, and Home Assistant shows the sensor as unknown instead of keeping the last number. PM values are held back for the first 30 s after the sensor starts. "Readings suspect" is on while the sensor reports a fault, while a fan speed warning lasts, or at 95+ %RH.

The device reports a value at most every 10 s when it changes by at least 0.2 degC, 1 %RH, 25 ppm CO2, 1 ug/m3 PM, or 1 index point. It reports every 5 minutes regardless. ZHA and Zigbee2MQTT may replace these settings with their own when they configure the device.

A new device starts looking for a network as soon as it is powered. A device that was paired before stays on its network. To pair it again, hold the button for 5 s.

### ZHA

1. In Home Assistant, go to **Settings > Devices & services > Zigbee Home Automation > Add device**. This opens the network for joining.
2. Power the NanoC6, or hold its button for 5 s if it was paired before.
3. The device appears as `tinyAQ tinyAQ-SEN66`. Temperature, humidity, carbon dioxide and PM2.5 become normal sensor entities with units.
4. PM1.0, PM10, VOC index and NOx index appear as sensors named after their descriptions. ZHA cannot assign a unit to Analog Input values, so these show plain numbers. "Readings suspect" appears as a binary sensor. ZHA may also create an extra "Identify" button; pressing it blinks the LED white.

### Zigbee2MQTT

Zigbee2MQTT would detect the device without help, but it would name the four Analog Input values generically. The converter in `z2m/tinyaq.mjs` names them `pm1`, `pm10`, `voc_index` and `nox_index`, with units:

1. Copy `z2m/tinyaq.mjs` into the `external_converters` folder in your Zigbee2MQTT data directory (create the folder if it does not exist), then restart Zigbee2MQTT (2.x).
2. Click **Permit join** in the Zigbee2MQTT frontend.
3. Power the NanoC6, or hold its button for 5 s if it was paired before.
4. The device appears as model `tinyAQ-SEN66` with temperature, humidity, co2, pm25, pm1, pm10, voc_index, nox_index and readings_suspect. Unavailable values are published as `null`, which Home Assistant shows as unknown. If it was paired before you added the converter, open the device and click **Reconfigure**.

A device paired with an older firmware has no endpoint 17 yet. Remove it from ZHA or Zigbee2MQTT and pair it again (hold the button for 5 s) so the coordinator sees the new endpoint.

## Troubleshooting

| Symptom | Things to check |
| --- | --- |
| OLED stays dark | The serial log says `[display] no OLED found at 0x3C/0x3D`: check VCC/GND, swapped SDA/SCL, and that the OLED is on 3.3 V. |
| Image shifted, garbage column or noise on the OLED | Wrong controller; switch `TINYAQ_OLED_CONTROLLER` (see above). |
| `SEN66 Not found` | 3.3 V on SEN66 pin 1, SDA/SCL not swapped (pin 3 = SDA, pin 4 = SCL), pull-ups present. The serial log shows the exact I2C error. |
| `Sensor error` now and then | Long or thin cable, a weak 3.3 V supply (the SEN66 pulls 350 mA peaks), or missing pull-ups. |
| Status shows `FAULT` | The SEN66 device status reports a fan, RH/T, gas, CO2 or PM fault; the **Faults** row says which. A blocked fan is the common case. Power-cycle the device; replace the sensor if the fault persists. Never blow compressed air into the sensor: Sensirion warns that it can cause drift or break it. |
| Status shows `check power/fan` | The fan speed warning has lasted over a minute. Measure VDD at the sensor while it runs (3.15-3.6 V), and use a shorter or thicker cable or a better regulator. |
| Temperature reads high | The sensor is too close to the NanoC6, the regulator or a window in the sun. Check it against a reference thermometer (below). |
| `ZB?` never goes away | The coordinator is not in permit-join mode. Or the device is still paired to an old network: hold the button 5 s. Move it closer to the coordinator or a Zigbee router. |
| `ZB!` | The Zigbee stack did not start. Check the serial log. Erase the flash (`pio run -t erase`) and upload again. |
| Values in Home Assistant lag behind the display | Normal: Zigbee reports at most every 10 s, and only on change. |
| Upload fails | Enter download mode (hold the button while plugging in USB). |

Use `pio device monitor` for the serial log. It prints all readings every 10 s and every sensor or Zigbee state change, fault and humidity warning. At start it logs the sensor's product type (`00085300` for a SEN66), firmware version and serial number.

### Checking the temperature against a reference

The humidity reading is computed from the temperature, so a temperature error also moves humidity: at 30 degC, 1 degC too warm reads about 5 %RH too dry. With the sensor in free air below the electronics, Sensirion's defaults should be right, but check once after final assembly:

1. Place a good digital thermo-hygrometer at the height of the sensor's inlets, at least 20 cm from the device and not in its outlet air. Use a room without air-con or fans running, for example at night.
2. Leave the device unpowered for at least 3 hours, then power it with the screen on and Zigbee joined, as it will normally run.
3. Log for at least 3 hours. Each `[data]` line shows the temperature and, in brackets, the raw temperature without the offset below.
4. Offset = average of (reference - tinyAQ) over the last 30 minutes. If it is within 0.5 degC, change nothing. Otherwise set `SENSOR_TEMP_OFFSET_C` in `src/config.h` to it (negative if tinyAQ reads warm), and `SENSOR_TEMP_TIME_CONSTANT_S` to the seconds the reading took to cover 63 % of the way to its final value. Humidity follows automatically; do not correct it separately.

## Code layout

| File | Purpose |
| --- | --- |
| `src/config.h` | Every user setting: OLED controller, pins, intervals, LED mode, Zigbee endpoints and reporting |
| `src/main.cpp` | Wires the modules together in `setup()` and `loop()` |
| `src/sensor.*` | SEN66 start-up, 1 Hz sampling, warm-up detection, error recovery with backoff, device status and fault handling |
| `src/health.*` | High-humidity exposure and warnings, fault counters, kept in flash |
| `src/screens.*` | All screen layouts, drawn with the U8g2 C API |
| `src/display.*` | OLED driver selection, screen rotation, frame flushing |
| `src/air_quality.*` | US AQI from PM2.5, CO2 bands, category names and colours |
| `src/led.*` | RGB LED patterns |
| `src/button.*` | Debounced short and long press |
| `src/zigbee_link.*` | Zigbee endpoints, reporting, identify, factory reset |
| `src/oled_button_test/` | Standalone OLED + button test, built only by `pio run -e oled-button-test` (see Hardware test) |
| `z2m/tinyaq.mjs` | Zigbee2MQTT external converter |
| `tools/oled-preview/` | Renders the screens to PNG on a computer (`tools/oled-preview/render.sh <dir>`; needs a C++ compiler and zlib) |

## Credits and licenses

- The OLED screen design follows AirGradient's open-source firmware [firmware-one-openair](https://github.com/Open-Air-Foundation/firmware-one-openair) (`src/AgOledDisplay.cpp`), licensed **CC BY-SA 4.0**. The layout was reimplemented for this project; no AirGradient code is included.
- [Sensirion arduino-i2c-sen66](https://github.com/Sensirion/arduino-i2c-sen66) and Sensirion Core: BSD-3-Clause.
- [U8g2](https://github.com/olikraus/u8g2): BSD-2-Clause (fonts have their own licenses listed in the U8g2 repository).
- [Arduino-ESP32](https://github.com/espressif/arduino-esp32), including its Zigbee library: LGPL-2.1 and Apache-2.0.

This project has no license file of its own yet.
