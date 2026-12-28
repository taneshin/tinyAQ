# tinyAQ

Firmware, wiring and a 3D-printable enclosure for a small indoor air quality monitor:

- **M5Stack NanoC6** (ESP32-C6) as the controller
- **Sensirion SEN66**: PM1.0 / PM2.5 / PM4.0 / PM10, temperature, humidity, VOC index, NOx index, CO2
- **128x64 I2C OLED** (1.3" SSD1306 or SH1106, 4-pin) for the local display
- **Zigbee router** reporting to Home Assistant (ZHA or Zigbee2MQTT) and relaying for other Zigbee devices, or standalone with Zigbee off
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

![Wiring schematic](docs/schematic.svg)

The schematic shows a regulator module with an enable pin and separate input and output grounds. On a module with a single GND pin, connect that pin to ground; if there is no EN pin, leave that wire out. A buck converter also works, but its output is noisier than a low-dropout regulator's: check that it stays within the ripple limit above.

- SEN66 pins 5 (GND) and 6 (VDD) are bridged inside the sensor to pins 2 and 1, so you can leave them unconnected.
- The bus needs pull-up resistors to 3.3 V on SDA and SCL. Most OLED modules already have them (4.7-10 kOhm). If yours does not, add 4.7-10 kOhm from each line to 3.3 V (R1 and R2 in the schematic). The ESP32's internal pull-ups are too weak on their own.
- Keep the SEN66 cable as short as you can: ideally under 10 cm, never over 50 cm (Sensirion's limit). Use conductors no thinner than AWG26. Many ready-made JST-GH cables are AWG28 or AWG30, which is too thin. Use crimped connectors, not a breadboard.
- Keep the sensor away from the NanoC6 and the regulator, and below them, so their heat does not raise the temperature reading.
- The bus runs at 100 kHz because the SEN66 supports standard mode only.

Onboard parts used:

| Part | GPIO |
| --- | --- |
| Button | G9 (also the boot/download-mode button) |
| WS2812 RGB LED | data G20, power enable G19 |

## Enclosure

A two-part case of 58.8 x 26.5 x 65.1 mm that prints without supports. The print files, the Fusion script that generates them and the assembly steps are in [`enclosure/`](enclosure/README.md).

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

The build uses the `zigbee.csv` partition table (4 MB flash, with the `zb_storage` and `zb_fct` partitions the Zigbee stack needs). It sets `-DZIGBEE_MODE_ZCZR`, which links the router build of the Zigbee stack, and wraps one call of the Zigbee library (`-Wl,--wrap=esp_zb_bdb_start_top_level_commissioning`) so that an unpaired device keeps Zigbee off until you pair it, and so that it never forms a network of its own or, once joined, opens the network for new devices (see `src/zigbee_link.cpp`). Because that wrapper depends on how the Zigbee library of core 3.3.12 commissions, the build stops with an error on any other core version until it has been re-checked. The board definition is in `boards/m5stack-nanoc6.json`.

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

A short button press shows the next screen, in the order below, and the last one wraps back to the dashboard. The readings on screen refresh every 2 s (`DISPLAY_REFRESH_MS`); a button press, the hold countdown and a change of sensor or Zigbee state show at once. The screens do not change by themselves: each stays until the button is pressed. To rotate the first four automatically, set `DISPLAY_AUTO_ROTATE` to `true` in `src/config.h`: the dashboard then stays for 10 s and the others for 5 s (`DISPLAY_DASHBOARD_MS`, `DISPLAY_SECONDARY_MS`), and Status and Device return to the dashboard after 30 s (`DISPLAY_STATUS_MS`).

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

While the device is looking for a Zigbee network (see [Button](#button)), the dashboard header shows `ZB?`. `ZB!` means the Zigbee stack failed to start, or a paired device could not resume its network at power-on (see [Troubleshooting](#troubleshooting)). While joined, and while Zigbee is off, nothing is shown, as on the AirGradient display. The Status screen always says which: `off`, `pairing` with the time left, `joined` or `error`.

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
| White, fast blink | Zigbee identify request, or the button is being held for Zigbee pairing or reset |

`LED_MODE` in `src/config.h` selects PM2.5 only, CO2 only, the worse of both (default), or off. `LED_BRIGHTNESS` sets the brightness.

### Button

- **Short press**: next screen.
- **Hold 5 s**: Zigbee. After 1 s the display counts down; releasing before the end cancels.
  - **Not paired** (countdown titled **Zigbee pair**): the device looks for a network for up to 3 minutes. `ZB?` shows in the dashboard header and the Status screen counts the time down. Once it joins, `ZB?` disappears. If no network takes it in time, Zigbee turns off again; hold the button again to retry. Holding again while it is looking restarts the 3 minutes.
  - **Paired** (countdown titled **Zigbee reset**): the device leaves the network, forgets it, and restarts with Zigbee off. It does not look for a network again until you hold the button.

A device that has never been paired, or whose pairing was reset, keeps Zigbee off: it never searches and its radio stays quiet. Nothing needs to be done to use tinyAQ standalone. A paired device returns to its network by itself at every power-on, even while the coordinator is down.

| | |
| --- | --- |
| ![Hold to pair](docs/screens/28-pair-countdown.png) | ![Status while pairing](docs/screens/29-status-pairing.png) |
| ![Hold to reset](docs/screens/15-reset-countdown.png) | ![Pairing forgotten](docs/screens/16-resetting.png) |

## Home Assistant via Zigbee

The NanoC6 joins as a mains-powered Zigbee router: ZHA and Zigbee2MQTT list it as a router, and other Zigbee devices can join and send their messages through it, which extends the mesh. It needs a Zigbee coordinator, for example a ZBT-1, SkyConnect, Sonoff dongle or SLZB-06, used by either ZHA or Zigbee2MQTT.

Keep a paired tinyAQ powered: devices that route through it lose that route while it is off, until the mesh finds another (which can take some minutes, and an end device whose parent it was has to rejoin elsewhere). It joins only an existing network and never forms one. It does not open the network for new devices by itself: it accepts them only while the coordinator has opened the network (**Add device** / **Permit join**), as any router does. The one exception is set by the Zigbee standard: right after you pair it, it keeps the network open for up to 3 minutes more. A coordinator that is down does not make it leave or forget its network; it carries on as soon as the coordinator is back.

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

Zigbee has no standard clusters for PM1.0, PM10 or the Sensirion indices, so those four values are sent as Analog Input endpoints, with their unit in the Engineering Units attribute (ug/m3 for PM, none for the indices). PM4.0 is shown on the display only.

Temperature and humidity are sent in steps of 0.1. CO2, the PM values and the indices are sent as whole numbers: a decimal of PM is well below the sensor's accuracy, and a whole number is also the only kind of value Zigbee's floating-point PM2.5 attribute carries exactly (12.3 would show up in ZHA as 12.300000190734863).

When a value is not available (warm-up, a sensor fault, a sensor failure), the device reports Zigbee's "invalid" value for it, and Home Assistant shows the sensor as unknown instead of keeping the last number. PM values are held back for the first 30 s after the sensor starts. "Readings suspect" is on while the sensor reports a fault, while a fan speed warning lasts, or at 95+ %RH.

A value that changes by at least 0.2 degC, 1 %RH, 10 ppm CO2, 1 ug/m3 PM or 1 index point reaches Home Assistant within 5 s, and every value is reported at least every 5 minutes (the `ZB_REPORT_*` settings in `src/config.h`). The device takes a new sample every second.

The coordinator may change these reporting settings when it configures the device, but only towards more frequent reports. During pairing, ZHA asks for each measurement to be reported at most every 30 s and at least every 15 minutes (ZHA has no setting for this): the device keeps its own 5 s minimum and ZHA's 15-minute maximum, and logs `configured reporting raised to the device's floor` on the serial port. A coordinator asking for smaller changes (ZHA wants every 1 ppm of CO2 and 0.1 ug/m3 of PM2.5) gets them. The Zigbee2MQTT converter below uses the device's settings.

Zigbee is off until you pair the device: hold its button for 5 s while the coordinator accepts new devices. A paired device stays on its network across power cycles. To move it to another network, hold the button 5 s to forget the current one, then hold 5 s again to pair.

### ZHA

1. In Home Assistant, go to **Settings > Devices & services > Zigbee Home Automation > Add device**. This opens the network for joining.
2. Hold the NanoC6's button for 5 s, until the countdown titled **Zigbee pair** ends. The device then looks for the network for up to 3 minutes (`ZB?` in the header). If the countdown says **Zigbee reset** instead, the device is still paired to another network: let the reset finish, then hold the button 5 s again.
3. The device appears as `tinyAQ tinyAQ-SEN66`. Temperature, humidity, carbon dioxide and PM2.5 become normal sensor entities with units.
4. PM1.0, PM10, VOC index and NOx index appear as sensors named after their descriptions (Home Assistant 2025.6 or later; older versions do not show Analog Input values at all). PM1.0 and PM10 are in ug/m3; the indices have no unit. "Readings suspect" appears as a binary sensor. ZHA may also create an extra "Identify" button; pressing it blinks the LED white.

Nothing needs to be set in ZHA for 5 s updates. ZHA reads the Analog Input attributes once, while pairing, and keeps them. A device paired before this update told ZHA that PM1.0 and PM10 had no unit, and ZHA keeps showing them without one after the update; **Reconfigure** does not read the attributes again. To get the units, remove the device in ZHA (**Settings > Devices & services > Zigbee Home Automation**, open the device, **Delete**) and pair it again as above. Removing it normally resets the device's pairing; if its Status screen still says `joined`, hold the button 5 s to reset it, then 5 s again to pair.

### Zigbee2MQTT

Zigbee2MQTT would detect the device without help, but it would name the four Analog Input values generically. The converter in `z2m/tinyaq.mjs` names them `pm1`, `pm10`, `voc_index` and `nox_index`, with units, sets up 5 s reporting, and gives the Home Assistant entities their device class, state class and number of decimals:

1. Copy `z2m/tinyaq.mjs` into the `external_converters` folder in your Zigbee2MQTT data directory (create the folder if it does not exist), then restart Zigbee2MQTT (2.x).
2. Click **Permit join** in the Zigbee2MQTT frontend.
3. Hold the NanoC6's button for 5 s, as in step 2 for ZHA above.
4. The device appears as model `tinyAQ-SEN66` with temperature, humidity, co2, pm25, pm1, pm10, voc_index, nox_index and readings_suspect. Unavailable values are published as `null`, which Home Assistant shows as unknown. If it was paired before you added the converter, or before this version of it, open the device and click **Reconfigure** so the 5 s reporting is set up.

To update the converter, copy the new `z2m/tinyaq.mjs` over the old one and restart Zigbee2MQTT; it updates the Home Assistant entities in place. Reporting changed in the device's **Reporting** tab in Zigbee2MQTT can make reports more frequent, but not less frequent than the device's own settings (see above).

A device paired with an older firmware stays paired after the update. If that firmware had no endpoint 17 yet, remove the device from ZHA or Zigbee2MQTT and pair it again so the coordinator sees the new endpoint: removing it normally resets its pairing; if the Status screen still says `joined`, hold the button 5 s to reset it yourself. Then hold 5 s again to pair.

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
| `ZB?` disappears but the device never joins (Status: `off`) | No network took it within 3 minutes. Put the coordinator in permit-join mode, then hold the button 5 s again. Move the device closer to the coordinator or a Zigbee router. |
| `ZB!` | The Zigbee stack did not start, or a paired device could not resume its stored network at power-on (a router does not need the coordinator for that, so a coordinator outage alone does not cause it). The device keeps trying, and `ZB!` clears once it is back. If it stays, check the serial log; hold the button 5 s to forget the network, or erase the flash (`pio run -t erase`) and upload again. |
| Values in Home Assistant lag behind the display | A value is reported within 5 s once it has changed by the amount in [Home Assistant via Zigbee](#home-assistant-via-zigbee), so a smaller change shows on the display first. If updates take longer, check the serial log for `[zigbee]` lines and, with Zigbee2MQTT, that the converter is installed and the device was reconfigured. |
| PM1.0 / PM10 without unit in ZHA | The device was paired before the firmware update that added the units; remove it in ZHA and pair it again (see [ZHA](#zha)). |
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
| `src/zigbee_link.*` | Zigbee endpoints, reporting, identify, pairing on request, forgetting the network |
| `z2m/tinyaq.mjs` | Zigbee2MQTT external converter |
| `docs/schematic.svg` | Wiring schematic |
| `enclosure/` | 3D-printable case: print files and the Fusion script that generates them |
| `tools/oled-preview/` | Renders the screens to PNG on a computer (`tools/oled-preview/render.sh <dir>`; needs a C++ compiler and zlib) |

## License

tinyAQ is free to use, change and share for **noncommercial** purposes. Selling it, or devices made from it, is not permitted without the author's permission.

- **Code** (the firmware, tools, Zigbee2MQTT converter and Fusion script): [PolyForm Noncommercial 1.0.0](LICENSE.md)
- **Everything else** (enclosure design and print files, schematic, documentation and images): [CC BY-NC-SA 4.0](LICENSE-HARDWARE.txt)

## Credits

- The OLED screen design follows AirGradient's open-source firmware [firmware-one-openair](https://github.com/Open-Air-Foundation/firmware-one-openair) (`src/AgOledDisplay.cpp`), licensed **CC BY-SA 4.0**. The layout was reimplemented for this project; no AirGradient code is included.
- [Sensirion arduino-i2c-sen66](https://github.com/Sensirion/arduino-i2c-sen66) and Sensirion Core: BSD-3-Clause.
- [U8g2](https://github.com/olikraus/u8g2): BSD-2-Clause (fonts have their own licenses listed in the U8g2 repository).
- [Arduino-ESP32](https://github.com/espressif/arduino-esp32), including its Zigbee library: LGPL-2.1 and Apache-2.0.
- The enclosure is designed around Sensirion's SEN6x CAD model, which is not included here.
