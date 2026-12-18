# Desktop app for Linux and macOS

[Heisha Panel](../README.md)

The desktop target runs the shared LVGL thermostat interface in a window. Use the mouse
as a touchscreen. It also runs the same MQTT broker on port 1884. ESP-IDF and a
connected board are not required. The computer supplies networking. This target
does not emulate ESP32 hardware or provide firmware OTA updates.

## Build and run

Install CMake, Git, a C/C++ compiler, SDL2 and libcurl development files.

- Ubuntu/Debian: `sudo apt install build-essential cmake git libsdl2-dev libcurl4-openssl-dev`
- Rocky Linux 9 (with EPEL enabled): `sudo dnf install gcc gcc-c++ cmake git SDL2-devel libcurl-devel`
- macOS (with Apple's command-line tools installed): `brew install cmake sdl2`

macOS supplies libcurl through Apple's developer tools. The desktop build also
downloads a pinned cJSON source archive. Its upstream license is retained.

If you need a copy of the source, clone the repository and enter its directory.
Skip this step if you already have a checkout.

```bash
git clone https://github.com/derksen-it/heisha-panel.git
cd heisha-panel
```

Build and launch the app from the project directory.

```bash
./build.sh desktop
./build/desktop/heisha_panel_desktop --p4
```

You can also build with `./build.sh` (desktop is the default).

Use `--s3` instead of `--p4` for a 480 × 480 window. The default is 720 × 720.
Close the window to exit. Both sizes use LVGL 9.3.0, matching the P4. The S3
firmware uses LVGL 9.5.0, so its appearance still needs checking on the board.

The first configuration downloads pinned LVGL and Espressif Mosquitto sources
into `build/desktop/`. No separate Mosquitto service needs to be installed.
SDL2 must already be installed. The build never downloads SDL2.
A graphical desktop session is required for an interactive window.

The home screen updates from HeishaMon messages on the configured prefix.
Missing, invalid, offline, or expired readings remain unknown. The settings button
opens the HeishaMon address and room-topic settings. Tap CV for heating controls.

[Connect to HeishaMon](setup.md#heishamon-and-mqtt) or
[send simulated measurements](simulator.md). The desktop app can become the
[CV master](mqtt.md#multiple-panels) on a live broker. For an isolated
configuration, see [local storage](mqtt.md#local-storage).

## Automatic step intervals

To change the automatic curve shift intervals, pass either or both options
in whole minutes (1–1440). This example changes the wait to 20 minutes for
+1 K and 8 minutes for −1 K.

```bash
./build/desktop/heisha_panel_desktop --offset-up-minutes 20 --offset-down-minutes 8
```

These settings have no UI controls. An explicit argument overrides the
retained value at startup, even when the desktop is a follower. Each panel
saves the new value locally and the broker retains it for future starts.
Omit either option to keep that direction's shared setting.

## Set the offset once

To set the absolute zone 1 curve shift once at startup, use an integer
from −5 to +5 K. For example, this requests −5 K from the connected pump.

```bash
./build/desktop/heisha_panel_desktop --offset -5
```

The desktop app waits up to 30 seconds for MQTT and valid feedback showing
weather-compensated water control. If the reported shift already matches,
it skips the command. Otherwise it sends one non-retained request and checks
for fresh MQTT confirmation. Check the terminal for the result. The option
works with either window size and the selected HeishaMon prefix. It leaves
Auto enabled if it was already on, so Auto may change the shift again.
Closing the app does not undo the command.

## Test rendering and take screenshots

Use the dummy video driver for a three-second check without a graphical session.

```bash
SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
  ./build/desktop/heisha_panel_desktop --p4 --smoke-test
```

This checks startup and rendering, not real touch input or board performance.
The broker also runs during smoke tests and screenshots.
Use `--screenshot output.bmp` to save a preview and exit.
