# Heisha Panel

Monitor and control a **Panasonic Aquarea** heat pump through **HeishaMon**.
Set room and hot water temperatures, check power use and see what the pump
is doing on your local network. [View screenshots](https://heishapanel.net/).

A Waveshare touchscreen can run its own MQTT broker and read a SwitchBot
Meter Plus directly over Bluetooth. For this setup, you only need HeishaMon,
the panel and the sensor. You can also use an existing MQTT broker
and share control with the desktop and Android apps.

## Where to start

| I want to… | Start here |
| --- | --- |
| Install or update without compiling | [Installation and Wi-Fi updates](doc/install.md). **Public binary downloads are planned.** |
| Set up a panel that already runs Heisha Panel | [Connect Wi-Fi, HeishaMon and a room sensor](doc/setup.md) |
| Compile and flash a new board | [Build the firmware on Linux or macOS](doc/build.md) |
| Try the interface without a board | [Build the desktop app](doc/desktop.md) and [simulate a heat pump](doc/simulator.md) |
| Use an Android tablet | [Build, install and connect the app](doc/android.md) |

Heisha Panel is in development. A new board needs a full USB installation.
A single application file (`.bin`) is for updating a compatible installation
over Wi-Fi.

## Choose your board

| Board | Build profile | Screen | Firmware updates | Amazon (affiliate links) |
| --- | --- | --- | --- | --- |
| Waveshare ESP32-P4-WIFI6-Touch-LCD-4B (31416) | `p4` | 720 × 720 | USB and Wi-Fi | [Shop P4](https://link.amazon/B0f25p6a7) |
| Waveshare ESP32-S3-Touch-LCD-4B (32052) | `s3` | 480 × 480 | USB and Wi-Fi | [Shop S3](https://link.amazon/B0bBhgbmp) |

Both profiles compile successfully on macOS.

- **S3** — We tested the display, touchscreen, Wi-Fi, HeishaMon readings over
  HTTP and OTA firmware updates on the physical board.
- **P4** — We tested display and touchscreen initialization, Wi-Fi, USB
  and OTA firmware updates on the revision 1.3 board.

Use the profile that matches your board. Each board needs its own firmware.
The `p4` profile targets chip revision **1.x** at **360 MHz** with the
**ST7703** display controller. Check both before flashing. Revision 3.x
and the JD9365DA display variant are unsupported.

## Room sensors used for testing

For automatic heating control, place a temperature sensor in the room
you want to control.

Choose the SwitchBot for a standalone setup. The SONOFF sensor below is an
optional alternative if you already have a Zigbee hub that can publish to MQTT.

| Sensor | Wireless protocol | How the panel receives the temperature | Amazon (affiliate links) |
| --- | --- | --- | --- |
| SwitchBot Meter Plus | Bluetooth Low Energy (BLE) | [Connects directly over Bluetooth](doc/setup.md#use-a-switchbot-meter-plus) on the S3 and P4 without pairing or a hub. | [Shop SwitchBot](https://link.amazon/B07oia3e0) |
| SONOFF SNZB-02D | Zigbee | Use a Zigbee hub such as [Homey Pro (2026)](https://link.amazon/B0gAaNfcT) to [publish to MQTT](doc/setup.md#use-an-mqtt-room-sensor-or-target). | [Shop SONOFF](https://link.amazon/B07mCVgOZ) |

Purchases through the Amazon links above may earn the project maintainer a commission.

## Using the panel

- [Heating, hot water and pump readings](doc/controls.md)
- [Automatic curve shift, heating stops and restarts](doc/curve.md)
- [Connection checks and troubleshooting](doc/setup.md#check-the-connection)
- [MQTT topics, shared settings and multiple panels](doc/mqtt.md)

## Maintenance and deployment

- [S3 USB diagnostics, settings reset and partition layout](doc/s3.md)
- [Firmware uploads and release deployment with GitHub Actions](doc/deployment.md)

## License and credits

This project is based on Waveshare's
[P4 LVGL example](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/tree/642bb78010b6a5782d3ee88fefcb08206391db9e/examples/esp-idf/lvgl-v9)
and [S3 LVGL example](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4B/tree/main/examples/esp-idf/02_lvgl_demo_v9).
The firmware uses Waveshare's official board support packages for
[P4 3.0.2](https://components.espressif.com/components/waveshare/esp32_p4_wifi6_touch_lcd_4b/versions/3.0.2)
and [S3 2.0.0](https://components.espressif.com/components/waveshare/esp32_s3_touch_lcd_4b/versions/2.0.0).

See [LICENSE](LICENSE) for the Apache-2.0 license. Third-party components retain
their own licenses. Project documentation and application text are in English.
