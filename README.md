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

> **The SEN66 runs on 3.3 V only** (3.15-3.6 V absolute maximum; it draws about 110 mA with 350 mA peaks).
> The Grove port supplies **5 V**, so you need a 3.3 V regulator rated for at least 500 mA (for example an AP2112K-3.3 or AMS1117-3.3 module).
> Power the OLED from the same 3.3 V rail. OLED modules pull SDA/SCL up to their supply voltage, and the ESP32-C6 pins are not 5 V tolerant.

| NanoC6 Grove wire | Signal | 3.3 V regulator | SEN66 (6-pin JST GH) | OLED (4-pin) |
| --- | --- | --- | --- | --- |
| Black | GND | GND | pin 2 (GND) | GND |
| Red | 5 V | IN | - | - |
| - | 3.3 V | OUT | pin 1 (VDD) | VCC |
| Yellow | G2 = SDA | - | pin 3 (SDA) | SDA |
| White | G1 = SCL | - | pin 4 (SCL) | SCL |

- SEN66 pins 5 (GND) and 6 (VDD) are bridged inside the sensor to pins 2 and 1, so you can leave them unconnected.
- The bus needs pull-up resistors to 3.3 V on SDA and SCL. Most OLED modules already have them (4.7-10 kOhm). If yours does not, add 10 kOhm from each line to 3.3 V.
- Keep the SEN66 cable under 50 cm (Sensirion's limit), and keep the sensor away from the NanoC6 and the regulator so their heat does not raise the temperature reading.
- The bus runs at 100 kHz because the SEN66 supports standard mode only.

Onboard parts used:

| Part | GPIO |
| --- | --- |
| Button | G9 (also the boot/download-mode button) |
| WS2812 RGB LED | data G20, power enable G19 |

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
2. The SEN66 is reset and starts measuring. While values are still missing, the display shows **Warming up** with a progress bar, and the LED breathes blue. Temperature and humidity appear after about 1 s, CO2 after about 6 s, and the NOx index after about 11 s. PM readings are within specification after 30 s. The VOC and NOx indices adapt to your room over the first hours, so read them as relative values.
3. Then the dashboard appears.

### Screens

A short button press shows the next screen. The first four screens also rotate automatically: the dashboard stays for 10 s, the others for 5 s. Settings are in `src/config.h`.

| Screen | Shows |
| --- | --- |
| Dashboard | Temperature and humidity header. CO2 (ppm) and PM2.5 (ug/m3) in large digits. VOC and NOx index on the side. |
| US AQI | US AQI from PM2.5 (EPA breakpoints, 2024 revision), its category, and a six-segment scale. |
| PM | PM1.0, PM2.5, PM4.0 and PM10 in ug/m3. |
| VOC / NOx | Both indices in large digits. 100 (VOC) and 1 (NOx) are the 24 h average of your room; higher values mean more than usual. |
| Status | Button only. Zigbee state, sensor state, sensor serial number, uptime or sensor faults. Returns to the dashboard after 30 s. |

| | |
| --- | --- |
| ![US AQI](docs/screens/05-aqi-moderate.png) | ![PM](docs/screens/07-particles.png) |
| ![VOC / NOx](docs/screens/08-gas.png) | ![Status](docs/screens/09-status.png) |
| ![Warm-up](docs/screens/11-warmup.png) | ![Sensor not found](docs/screens/13-sensor-not-found.png) |

When the device is not joined to a Zigbee network, the dashboard header shows `ZB?`. `ZB!` means the Zigbee stack failed to start (see the serial log). While joined, nothing is shown, as on the AirGradient display.

If the SEN66 does not answer, the display shows **Not found** and retries every 5 s. If it stops answering while measuring, the display shows **Sensor error** with the driver's message and restarts the sensor. Missing values are shown as `-` and are not sent over Zigbee.

These screenshots are rendered from the firmware's drawing code with the same U8g2 fonts (`tools/oled-preview/render.sh`), so they match the device pixel for pixel.

### RGB LED

| LED | Meaning |
| --- | --- |
| Green / yellow / orange / red / purple / dark red | Air quality: the worse of the PM2.5 AQI category and the CO2 band (<800, <1000, <1500, <2000, <3000, above 3000 ppm) |
| Blue, breathing | Sensor warming up |
| Red, blinking | SEN66 not found or failing |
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

Zigbee has no standard clusters for PM1.0, PM10 or the Sensirion indices, so those four values are sent as Analog Input endpoints. PM4.0 is shown on the display only.

The device reports a value at most every 10 s when it changes by at least 0.2 degC, 1 %RH, 25 ppm CO2, 1 ug/m3 PM, or 1 index point. It reports every 5 minutes regardless. ZHA and Zigbee2MQTT may replace these settings with their own when they configure the device.

A new device starts looking for a network as soon as it is powered. A device that was paired before stays on its network. To pair it again, hold the button for 5 s.

### ZHA

1. In Home Assistant, go to **Settings > Devices & services > Zigbee Home Automation > Add device**. This opens the network for joining.
2. Power the NanoC6, or hold its button for 5 s if it was paired before.
3. The device appears as `tinyAQ tinyAQ-SEN66`. Temperature, humidity, carbon dioxide and PM2.5 become normal sensor entities with units.
4. PM1.0, PM10, VOC index and NOx index appear as sensors named after their descriptions. ZHA cannot assign a unit to Analog Input values, so these show plain numbers. ZHA may also create an extra "Identify" button; pressing it blinks the LED white.

### Zigbee2MQTT

Zigbee2MQTT would detect the device without help, but it would name the four Analog Input values generically. The converter in `z2m/tinyaq.mjs` names them `pm1`, `pm10`, `voc_index` and `nox_index`, with units:

1. Copy `z2m/tinyaq.mjs` into the `external_converters` folder in your Zigbee2MQTT data directory (create the folder if it does not exist), then restart Zigbee2MQTT (2.x).
2. Click **Permit join** in the Zigbee2MQTT frontend.
3. Power the NanoC6, or hold its button for 5 s if it was paired before.
4. The device appears as model `tinyAQ-SEN66` with temperature, humidity, co2, pm25, pm1, pm10, voc_index and nox_index. If it was paired before you added the converter, open the device and click **Reconfigure**.

## Troubleshooting

| Symptom | Things to check |
| --- | --- |
| OLED stays dark | The serial log says `[display] no OLED found at 0x3C/0x3D`: check VCC/GND, swapped SDA/SCL, and that the OLED is on 3.3 V. |
| Image shifted, garbage column or noise on the OLED | Wrong controller; switch `TINYAQ_OLED_CONTROLLER` (see above). |
| `SEN66 Not found` | 3.3 V on SEN66 pin 1, SDA/SCL not swapped (pin 3 = SDA, pin 4 = SCL), pull-ups present. The serial log shows the exact I2C error. |
| `Sensor error` now and then | Long or thin cable, a weak 3.3 V supply (the SEN66 pulls 350 mA peaks), or missing pull-ups. |
| Status shows `FAULT` | The SEN66 device status reports a fan, RH/T, gas, CO2 or PM fault. A blocked fan is the common case. Power-cycle the device; replace the sensor if the fault persists. |
| Temperature reads high | The sensor is too close to the NanoC6, the regulator or a window in the sun. |
| `ZB?` never goes away | The coordinator is not in permit-join mode. Or the device is still paired to an old network: hold the button 5 s. Move it closer to the coordinator or a Zigbee router. |
| `ZB!` | The Zigbee stack did not start. Check the serial log. Erase the flash (`pio run -t erase`) and upload again. |
| Values in Home Assistant lag behind the display | Normal: Zigbee reports at most every 10 s, and only on change. |
| Upload fails | Enter download mode (hold the button while plugging in USB). |

Use `pio device monitor` for the serial log. It prints all readings every 10 s and every sensor or Zigbee state change.

## Code layout

| File | Purpose |
| --- | --- |
| `src/config.h` | Every user setting: OLED controller, pins, intervals, LED mode, Zigbee endpoints and reporting |
| `src/main.cpp` | Wires the modules together in `setup()` and `loop()` |
| `src/sensor.*` | SEN66 start-up, 1 Hz sampling, warm-up detection, error recovery, device status |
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
