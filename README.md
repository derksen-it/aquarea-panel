# Heisha Panel

**Heisha Panel is designed to monitor and control Panasonic Aquarea heat pumps through HeishaMon.**
Adjust room and hot water temperatures and check power use on your local network.

**Heisha Panel is designed to work independently, without Homey or any other
home automation hub.** For a heat pump equipped with HeishaMon, the goal is
to control room heating with just a Waveshare touchscreen board and a Bluetooth
room temperature sensor. Heisha Panel currently supports the
[SwitchBot Meter Plus](#use-a-switchbot-meter-plus). Support for other Bluetooth
sensors is planned. The board reads the room temperature directly over Bluetooth
and communicates with HeishaMon over Wi-Fi
using either its built-in MQTT broker or an external MQTT broker.

Build your own firmware for a Waveshare touchscreen panel on **Linux or macOS**.
You can build the firmware without connecting a board.

This project is still in development. It currently shows a thermostat home screen for space heating (CV) and hot water
(TANK), with Wi-Fi, a built-in MQTT broker and wireless firmware updates on both boards.
HeishaMon readings update the interface. Tap CV to open its live readings and heating controls.

[View screenshots of Heisha Panel](https://heishapanel.net/)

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

Use the profile that matches your board. The firmware files are not interchangeable.
The `p4` profile targets chip revision **1.x** at **360 MHz** with the
**ST7703** display controller. Check both before flashing. Revision 3.x
and the JD9365DA display variant are unsupported.

## Room sensors used for testing

**Heisha Panel works best with a dedicated room temperature sensor.**
Place it in the room you want to control so the panel can adjust heating
based on the temperature there.

Choose the SwitchBot for a standalone setup. The SONOFF sensor below is an
optional alternative if you already have a Zigbee hub that can publish to MQTT.

| Sensor | Wireless protocol | How the panel receives the temperature | Amazon (affiliate links) |
| --- | --- | --- | --- |
| SwitchBot Meter Plus | Bluetooth Low Energy (BLE) | **Very easy to set up.** [Connects directly over Bluetooth](#use-a-switchbot-meter-plus) on the S3 and P4 without pairing or a hub. | [Shop SwitchBot](https://link.amazon/B07oia3e0) |
| SONOFF SNZB-02D | Zigbee | Via a home automation system such as [Homey Pro (2026)](https://link.amazon/B0gAaNfcT), configured to publish the temperature to MQTT on a topic such as `sensors/living_room/temperature` | [Shop SONOFF](https://link.amazon/B07mCVgOZ) |

Purchases through the Amazon links above may earn the project maintainer a commission.

## 1. Prepare your computer

You need an internet connection and **ESP-IDF v6.1.1**, Espressif's firmware build
tools. Python **3.10 or later** is required; Python 3.13 has been tested.

Follow the instructions for your operating system below. If you already have
ESP-IDF v6.1.1 installed, you can use that installation and skip its download.

### macOS

Install Apple's command-line tools if they are not already installed:

```bash
xcode-select --install
```

Install [Homebrew](https://brew.sh/) if needed, then run:

```bash
brew install python@3.13 cmake ninja dfu-util
```

### Ubuntu or Debian Linux

```bash
sudo apt update
sudo apt install git wget build-essential flex bison gperf python3 python3-pip \
  python3-venv cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0 curl
```

Check that `python3 --version` reports 3.10 or later. Older distributions may
need a newer Python installed separately.

### Rocky Linux 9

Install Python 3.13 alongside the system Python, plus the build tools:

```bash
sudo dnf install dnf-plugins-core epel-release
sudo dnf config-manager --set-enabled crb
sudo dnf install python3.13 python3.13-pip git wget gcc gcc-c++ make flex bison \
  gperf cmake ninja-build ccache libffi-devel openssl-devel dfu-util libusb1 curl
```

Check with `python3.13 --version`. The regular `python` command can remain on 3.9.
If the ESP-IDF scripts offer to install Python 3.11 or 3.12, answer **N**; they
will continue looking for 3.13. To suppress those prompts in the current Bash
session, run `unset -f command_not_found_handle`.

For other Linux distributions, follow
[Espressif's Linux and macOS setup guide](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/get-started/linux-macos-setup-legacy.html).
Python 3.13 for Rocky Linux 9 is provided by
[EPEL](https://developers.redhat.com/articles/2025/09/22/install-python-313-red-hat-enterprise-linux-epel).

## 2. Get the project and ESP-IDF

Clone or download [Heisha Panel](https://github.com/derksen-it/heisha-panel) into a folder named `heisha-panel`.
The examples below place it at `~/esp/heisha-panel`. If you download a ZIP,
extract it and rename the extracted folder to `heisha-panel`.

Download ESP-IDF next to it:

```bash
mkdir -p "$HOME/esp"
cd "$HOME/esp"
git clone --branch v6.1.1 --recursive https://github.com/espressif/esp-idf.git
```

Your folders should now look like this:

```text
esp/
├── heisha-panel/
└── esp-idf/
```

You can use any folder location. Keeping these two folders next to each other
lets the build script find ESP-IDF automatically. If ESP-IDF is elsewhere,
activate that installation before building.

Install the tools for both boards once:

```bash
cd "$HOME/esp/esp-idf"
./install.sh esp32p4,esp32s3
source ./export.sh
```

This downloads the tools for your computer and creates a local Python environment.
You do not need to replace your system Python or install Python packages with sudo.

## 3. Choose a build profile

Go to the project folder and choose **one** profile:

```bash
cd "$HOME/esp/heisha-panel"
profile=p4
```

For the S3, use `profile=s3` instead. Keep using the same terminal for the
following steps.

ESP-IDF downloads the Waveshare board support package automatically for
either profile. You will set up Wi-Fi on the panel after installation.

## 4. Build the firmware

```bash
./build.sh "$profile"
```

The first build takes longer because it downloads and compiles dependencies.
When it finishes, look for **Project build complete**.

Your firmware is here:

| Profile | Application firmware |
| --- | --- |
| P4 revision 1.x | `build/p4/heisha_panel.bin` |
| S3 | `build/s3/heisha_panel_s3.bin` |

If the P4 build reports an incompatible revision or clock, move
`targets/p4/sdkconfig` outside the project as a backup. Run `./build.sh p4`
again to generate a fresh configuration at 360 MHz.

For later builds, use `./build.sh p4` or `./build.sh s3`.
Running `./build.sh` without an argument builds the desktop version.

In a new terminal, activate ESP-IDF again before using `idf.py` or `menuconfig`:

```bash
source "$HOME/esp/esp-idf/export.sh"
cd "$HOME/esp/heisha-panel"
profile=p4
```

Change the paths and profile if needed. The build script accepts an activated
ESP-IDF installation through `IDF_PATH`; it does not depend on these example paths.

## Install on your board over USB

The first installation requires USB. Connect the correct board with a USB data
cable, then list the available serial ports:

```bash
python -m serial.tools.list_ports
```

Typical names are `/dev/cu.usbmodem...` on macOS and `/dev/ttyACM0` or
`/dev/ttyUSB0` on Linux. Unplug and reconnect the board to identify its port.

With `profile` set to your board, replace `YOUR_PORT` below with the actual port:

```bash
idf.py -C "targets/$profile" -B "$PWD/build/$profile" -p YOUR_PORT flash monitor
```

This installs the matching application, bootloader, and partition table, then
shows the device logs. Flashing replaces the existing firmware. Exit the log
monitor with **Ctrl+]**.

### S3 memory diagnostics over USB

Open the S3 serial monitor at 115200 baud and filter for `panel_memory`.
The main task reports its stack margin before it exits. After startup checks
pass, the S3 logs a snapshot every minute. All sizes are in bytes.

- The internal and PSRAM lines cover byte-addressable heaps. They show
  current free and allocated space, the largest contiguous free block and
  the sum of the individual heap regions' minimum free sizes since boot.
  Those minima can occur at different times. Allocated space excludes static
  storage and PSRAM reserved for code and read-only data.
- Each periodic task line shows its name, ID and stack location.
  `stack_min_free` is the
  smallest unused stack space observed during that task's lifetime. A value
  near zero warrants investigation under load.

The supervisor uses temporary PSRAM for the task list. If the allocation
fails, heap statistics still appear and the next report retries automatically.

The S3 keeps room and target models, UI snapshots, selection lists, the
Wi-Fi scan buffer and preference data in PSRAM. ESP-IDF also places eligible
network and Bluetooth buffers there. With both instructions and read-only
data in PSRAM, the LVGL task, settings worker and internal broker use PSRAM
stacks. This preserves internal RAM for DMA, radio tasks and OTA without
reducing stack sizes. The broker task runs only in internal broker mode.

## Set up Wi-Fi on the panel

On first start, the S3 and P4 guide you through three steps before opening
the home screen. Desktop and Android use the system network and skip the wizard.

1. **Wi-Fi**. Choose a 2.4 GHz WPA2/WPA3 Personal network or type its name.
   Tap **Scan** to refresh the list. Enter the password and tap **Connect**.
   The 30-second connection trial starts when you tap **Connect**. Once the
   panel has an IP address and saves the network, tap **Next**.
2. **HeishaMon**. The panel looks up `heishamon.local` using mDNS. If found,
   tap the hostname or the displayed IP address to fill in the address field.
   You can also type an address at any time. Tap **Connect** to save it.
   The panel advances after it reads HeishaMon data over HTTP.
   If the connection fails, the panel retries automatically. Tap **Connect**
   to retry immediately, edit the address, or use **Back** to change networks.
3. **MQTT settings**. Choose **Internal broker** to run the broker on the
   panel or **External broker** to enter a broker address and optional port.
   Tap **Use HeishaMon broker** to copy the broker IP address or hostname
   and port from HeishaMon. This selects **External broker** on success.
   You can edit the result. The panel only supports plain MQTT and does
   not import credentials. If the lookup fails, your entry stays unchanged.
   Tap **Finish setup** to save the choice and open the home screen.
   The panel starts MQTT in the background. You can change these settings later
   under **Settings**.

If Wi-Fi setup fails, the panel retries the previously saved network, if any.
It also reconnects automatically after a connection loss. Each panel keeps
its own Wi-Fi details across restarts and normal firmware updates.

## Reset S3 panel settings and keep Wi-Fi

Close the serial monitor, connect the S3 over USB and run these commands
from the repository root with ESP-IDF installed. The first command previews
the keys. The second clears all saved panel preferences except Wi-Fi,
including Bluetooth sharing permissions. Both commands restart the panel.

```bash
./tools/reset-settings.sh s3 --keep-wifi --dry-run
./tools/reset-settings.sh s3 --keep-wifi
```

Append `--port YOUR_PORT` if multiple USB serial devices are connected.
The tool checks the S3 partition layout and saved Wi-Fi record. It keeps
the NVS image in memory, rewrites only changed NVS pages and verifies the
result. Keep power and USB connected throughout. Losing power during a page
write can also lose Wi-Fi. Firmware and OTA slots are unchanged.

When Wi-Fi reconnects, tap **Next** in the wizard. Retained preferences on
an external MQTT broker can return once you reconnect to it.

## S3 OTA partition layout

The S3 uses two alternating OTA slots and **1 MiB of reserved SPIFFS storage**.
The application slots are the largest equal slots that fit this 16 MiB layout.

| Partition | Offset | Size |
| --- | --- | --- |
| `nvs` | `0x9000` | 24 KiB |
| `phy_init` | `0xf000` | 4 KiB |
| `otadata` | `0x10000` | 8 KiB |
| `ota_0` | `0x20000` | 7.4375 MiB |
| `ota_1` | `0x790000` | 7.4375 MiB |
| `storage` | `0xf00000` | 1 MiB |

**Upgrading an older USB-only S3 build requires a full USB installation first**,
including the newly built bootloader, partition table, OTA selection data and
application. Use the `idf.py ... flash` command above, not an application-only
upload. An OTA upload cannot change the partition layout. Normal Wi-Fi updates
then write only the inactive slot and retain rollback to the previous confirmed
firmware. First USB installation has no previous OTA image to roll back to.

SPIFFS remains reserved and unused; it is not history storage. This change does
not add historical logging, energy integration, or a database.

## Use a SwitchBot Meter Plus

**One room sensor can serve all your panels.** For best results, place it
in the room you want to control and select **Use** on one panel.

The S3 and P4 scan automatically for nearby SwitchBot Meter Plus sensors.
No pairing or SwitchBot Hub is needed. The P4 requires C6 firmware that
reports BLE over SDIO. If that capability is missing, the P4 can still
receive temperatures via MQTT from another panel.

Open **Settings → Bluetooth** to see meters found locally or through MQTT.
Each row shows the sensor's Bluetooth address and temperature. Direct reception
also shows humidity (RH), battery level (Bat) and signal strength in dBm.

- **Share** publishes the individual meter topic from this panel. It is off
  by default and saved locally for each meter. Check it on just one panel
  in Bluetooth range of that meter. You can share several meters.
- **Use** selects one meter as the room temperature sensor on all panels
  sharing the broker and HeishaMon prefix. It updates **Room temperature
  sensor** in Settings. Uncheck it to select **None**. The Share checkboxes
  stay unchanged.

For panels outside Bluetooth range, enable **Share** on a panel that receives
the meter directly. For example, a meter with address `AA:BB:CC:DD:EE:FF`
publishes `21.7` for 21.7 °C on `sensors/switchbot_AABBCCDDEEFF/temperature`.
The panel publishes at most once every 10 seconds per shared meter.
The broker retains the last shared temperature for each meter. A newly connected
panel displays that value immediately in the usual format. The value may be old.
Only a live MQTT or Bluetooth reading can drive automatic control or update
the master's separate retained room temperature topic. The master publishes
that topic even with **Share** off.

Turning off **Share** stops new publications from this panel. The broker keeps
the last retained value until another publication replaces or clears it.
Without a live reading, the initial display expires after 60 seconds. Live
meter readings also expire after 60 seconds without an update. The meter then disappears
from the list unless **Share** or **Use** is checked. If MQTT disconnects,
a direct Bluetooth reading remains valid for up to 60 seconds from reception.

## Connect HeishaMon to the panel

On P4, S3 and desktop, open **Settings > MQTT** to choose **Internal broker** (the default) or
**External broker**. The choice and external address persist across restarts.
Choose External broker, enter an IP address or hostname (optionally `:port`,
default `1883`), then finish editing with Enter, the keyboard checkmark, or Back.
The valid address is saved automatically and the internal listener stops before
connecting to that server. Choosing Internal broker applies immediately, stops
the external client and starts the panel's listener again. No application restart
is needed for normal mode changes.

On Android, enter the external broker address directly under **Settings > MQTT**.
The Android app has no internal broker.

Both modes receive HeishaMon readings, room sensors and shared room targets,
and send the same control commands. In external mode, HeishaMon and the panel
must use the same broker and topic prefix. The panel subscribes directly; it
does not forward traffic between brokers. External connections currently use
plain TCP without authentication or TLS. No credentials or URL paths belong in
the address field.

When multiple panels control the same heat pump, connect them to **the same
MQTT broker** and use the same HeishaMon prefix. The newest panel to join becomes
**CV master**. Only that panel can switch space heating on or off
and send automatic curve corrections. All other UI controls remain available on followers.
The master shows both the details and settings icons in orange. On other
panels both icons are white. When two or more panels are online, a small
number in the upper-right corner of the settings button shows the total,
including this panel. The count includes up to 16 panels running versions
that announce their presence. A disconnected panel drops out after about
seven seconds.

An ordinary reconnect does not take control from a healthy master. If the master disappears, a follower takes over after about 12–15 seconds.

The common broker may be an external server, or one panel's internal broker with
the other panels connecting to it in External broker mode. Separate internal
brokers linked by forwarding do not share the broker's ownership session.
Master announcements use retained `heisha_panel/<prefix>/cv_master` messages and
a two-second heartbeat. Losing broker connectivity disables CV switching.

### Current room temperature

Subscribe to `heisha_panel/panasonic_heat_pump/room_temperature` to read the
temperature shown on the master panel. If you changed the HeishaMon topic
prefix, replace `panasonic_heat_pump` with that prefix.

The master publishes the selected sensor reading in °C, for example `20.4`,
when the displayed value changes or a new master takes over. The topic stays
the same when you switch between Bluetooth and MQTT sensors. It works with
Curve shift Auto on or off. Bluetooth **Share** only controls the individual
meter topic.

The broker retains the last value for new subscribers. The master clears it
when the reading becomes invalid, expires or you select **None**. While no
master is connected, the broker may still hold an older reading.

### Shared settings

Each panel keeps its own Wi-Fi credentials, MQTT broker mode and address,
and Bluetooth **Share** checkboxes. Panels share the settings below under
`heisha_panel/<prefix>/` on that broker.

| Topic suffix | Value |
|---|---|
| `heishamon` | HTTP hostname or IP address, optional port, or `None` |
| `room_sensor` | Room temperature topic or `None` |
| `target_topic` | External room target topic or `None` |
| `room_target` | Panel room target in °C, e.g. `20.5` |
| `cv_step_up` | Minimum wait before an automatic +1 K step, 1–1440 whole minutes, default `15`. |
| `cv_step_down` | Minimum wait before an automatic −1 K step, 1–1440 whole minutes, default `10`. |
| `cv_margin` | Auto stop and restart margin in °C, 0.1–30.0, default `0.2`. |
| `powerful_start_on` | Automatic Powerful start, 1 for On or 0 for Off |
| `powerful_stop_on` | Automatic Powerful stop, 1 for On or 0 for Off |
| `curve_auto` | Automatic curve shift and CV switching, 1 for On or 0 for Off |
| `cv_offsets` | Saved restart shifts by room target, default 0 K. Ten comma-separated thresholds in tenths of a degree. |
| `flow_min` | Learned minimum in tenths of °C and Unix time of the last decrease, separated by a comma. Default `0,0` means unlearned. |
| `powerful_delta` | Powerful start threshold in °C, e.g. `1.0` |
| `powerful_stop` | Powerful stop threshold in °C, e.g. `0.5` |
| `tank_target` | Tank goal in whole °C |
| `prevent_tank_heating` | `1` for On or `0` for Off |

At startup, each valid retained value takes precedence over the local copy.
If a value is missing, empty or invalid, the panel uses its saved preference.
After two seconds the master fills any gaps with available values.
You can change visible shared settings on any panel. It saves the change locally and
publishes it as a retained message. Other panels save the change too.
Use `None` to explicitly clear a sensor selection or the HTTP address.

### Internal MQTT broker

P4, S3 and desktop include the same Espressif Mosquitto MQTT broker. In internal mode it listens on TCP
port **1883** on firmware and **1884** on desktop, without a username, password,
or TLS. No external broker is required.
On P4 and S3 it starts once Wi-Fi has an IP address. On desktop it starts with the
application and uses your computer's existing network connection.

In HeishaMon's MQTT settings, enter the panel's IP address as the server, use
port `1883` for firmware or `1884` for desktop, and leave the username and
password empty. Other MQTT clients can
connect to the same address. A DHCP reservation on your router keeps the panel's
address stable. On desktop, use the computer's LAN IP address instead of the
panel's address; local MQTT clients can use `127.0.0.1`. Allow incoming TCP port
1884 in the computer's firewall if HeishaMon connects over the LAN.

The device logs show `Starting internal MQTT broker` followed by Mosquitto's
`mosquitto version ... running` when the listener has started. You can check
incoming messages from a computer with the Mosquitto command-line clients:

```bash
mosquitto_sub -h PANEL_IP -p 1883 -t 'panasonic_heat_pump/#' -v
```

Replace `PANEL_IP` with the panel's address and adjust the topic prefix if your
HeishaMon configuration uses a different one. The broker routes MQTT messages between clients and processes HeishaMon sensor
publications for the thermostat display. Manual controls and automatic curve
corrections publish commands through the selected MQTT transport. Internal retained
values are held in RAM and lost when that broker stops. External retained values
are managed by the selected external broker.

Every incoming MQTT publication is logged, including topics outside the configured
HeishaMon prefix. Each line contains client ID, topic, QoS, retain flag, payload
length, and escaped payload. Desktop writes to its terminal; P4/S3 use the serial
ESP-IDF log (`panel_mqtt`). Connection attempts are logged without passwords.
`RX PUBLISH` means received data; `TX COMMAND` and `TX TARGET` mean outgoing
control requests and room targets. A retained startup snapshot is received once
per subscription; it does not mean the panel is republishing those readings.
Payload previews are limited to 128 bytes, topic previews to 128 bytes, and client
IDs to 64 bytes; longer values are marked as truncated. These are console logs,
not persistent history or an MQTT packet capture. Broker-generated Last Wills
are not passed to this incoming-publication callback.

The home screen shows the selected external room temperature and room target in
CV, alongside tank temperatures, outdoor temperature, water flow and instantaneous
COP when available. Missing room readings stay unknown. Flow temperature, reported
water target and other pump readings are available in **Heat pump details**.
Heating, DHW, standby, defrost and reported faults follow received feedback.

In **Settings**, choose the measured temperature under **Room temperature sensor**
and the desired temperature under **Room target topic**. For example, publish
the reading to `sensors/living_room/temperature` and the target to
`sensors/living_room/target_temperature`. The panel keeps the room name from
older `thermostat/` selections. Update external publishers and subscribers to
use the new `sensors/` prefix.

Both lists hide unselected topics more than 15 minutes after the last valid
update received by the panel. Each selected topic stays visible, even after
a restart. A new valid update makes a hidden topic available again.

Tap **CV** for a full-screen layout with live room temperature, room target and
all heating controls visible together, without scrolling. Room target +/- applies
and saves changes immediately. **Room target topic** selects a shared MQTT topic:
the panel receives values there and publishes local +/- edits back to that same
topic. Publications use decimal Celsius, QoS 0 and retain enabled so subscribers
can obtain the latest target. Received values never trigger an echo publication.
With **None** selected, all panels use the shared `room_target`. With a
target topic selected, manual edits update both `room_target` and that topic.
If MQTT is unavailable, the running panel keeps your latest unsent edit
through reconnect attempts. A newer live target or a change of topic
cancels the pending edit.
The panel saves the last valid target together with its selected topic.
The master restores that topic if the broker has no valid retained value. After a restart it uses that target until another value
arrives. The measured room temperature is never saved. Room control waits
for a reading from the selected sensor and valid pump feedback.

Use **CV → Curve shift → Auto** for room-based curve corrections and automatic
space heating stops and restarts with Zone 1
water control and weather compensation. The panel leaves the Panasonic
installer settings unchanged. With an internal thermostat the reported
**Panasonic room target** remains visible and the panel leaves it unchanged.

Powerful has separate start and stop rules. They work with Auto on or off.

Use the **On/Off** switches on the left of the two Powerful rows in Settings
to enable automatic start and stop independently. Both default to **On**.
Switching a rule off keeps its threshold and leaves manual controls available.
Re-enabling automatic start waits for the next target change. Re-enabling
automatic stop checks the current room temperature, even during an active run.

Under **Settings → Powerful (90 min)**, use **−** and **+** to set the
temperature difference in 0.5 °C steps from 0 to 30 °C. The panel saves the
setting automatically. The default is 1 °C.

When you change the CV target on the panel or through the selected MQTT topic,
the panel requests 90 minutes of Powerful if the new target exceeds the measured
room temperature by **more than** the configured difference. At 19 °C with the
default setting, changing the target to 20 °C leaves Powerful off. Changing it
to 20.5 °C starts Powerful. A falling room temperature, a repeated target or
a change to the threshold alone cannot start it.

**Settings → Powerful off** sets how far below the CV target Powerful stops.
The default is **0.5 °C**. With a target of 21 °C, the master switches Powerful
off at 20.5 °C or above. Set the difference to 0 °C to wait until the room
reaches the target. You can adjust it from 0 to 30 °C in 0.1 °C steps.

In Heat and Heat + Tank modes this applies to all three durations (30, 60 and
90 minutes), including Powerful started on the Panasonic controller. The
stop command leaves the pump and heating mode unchanged. If both thresholds
apply, the panel keeps Powerful off. If Powerful and space heating both need
to stop, the panel requests Powerful Off first. It waits up to 15 seconds
for confirmation and checks the room temperature again before stopping heating.

Use the CV power button to turn space heating off or back on. Check the
heating state after upgrading, especially if a previous version switched
heating off. The panel will leave it off until you or another controller
enable it.

The controller needs fresh MQTT feedback, a supported operating mode, known
power and defrost states, and no active defrost or known fault. Missing room
readings or targets suspend automatic commands. Ordinary MQTT room readings can remain
unchanged indefinitely. SwitchBot readings expire after 60 seconds. Each change in demand or room configuration permits
one automatic request. Unchanged readings and timeouts do not trigger retries.

In Tank details, **Prevent unnecessary tank heating** enables independent tank
regulation. It is off by default. You can change it on any panel. Panels on
the same broker and HeishaMon prefix share this setting on
`heisha_panel/<prefix>/prevent_tank_heating` and save it locally. The retained
payload is `1` for On or `0` for Off. If the broker has no saved value, the
master shares its local setting after two seconds. An offline edit is sent
on reconnect if the panel has stayed powered on.

The UI tank target is a separate, saved preference, initially 55 °C when
no valid preference exists. Pump feedback never
overwrites it. Tank +/- changes it in 1 °C steps, including offline or while a
command is pending. Values stay within 40–75 °C.

With a UI goal of 55 °C and a DHW delta of -8 K, the resting pump target is
**47 °C**. When the measured tank reaches **47 °C or lower**, the panel requests
**55 °C**. During heating, +/- changes update the requested temperature.
The panel returns to the resting target only when both conditions hold together.

- The measured tank temperature is at or above the current UI goal.
- The heat pump has stopped heating the tank. The compressor reads 0 Hz or the
  three-way valve has switched to the space circuit in a combined operating mode.

The panel waits for valid, current compressor and valve readings. While the tank
is at the goal and heating continues, Tank details shows **Waiting for tank
heating to stop**. If the temperature drops below the goal before heating stops,
the panel waits until both conditions hold again.

The pump command is limited to 40–75 °C. The reheat threshold still uses the
full received delta. CV changes have no tank
preparation, timer, temperature adjustment or dependency on tank data.

Only the current master sends autonomous tank targets. If DHW is externally Off,
the regulation sends no pump commands and never enables DHW. The UI goal remains
editable. Missing/stale data, faults, defrost or no master suspend automatic
writes. An unconfirmed target is not repeatedly sent with unchanged inputs.
Disabling the setting returns the pump target to the UI goal when DHW is enabled.
This also waits for defrost to end and any reported fault to clear.

Tap **CV** or **TANK** for its control screen. The round power buttons on
the home screen light up orange for CV and blue for TANK when enabled.
The corresponding switches on the control screens are green when on and
gray when off. Both show the confirmed pump state. A dimmed control is
unavailable. **Back** stays at the upper right of each
secondary screen. CV switching requires the master. Tank switching also
works on followers. Switching Tank Off preserves heating/cooling. When both
functions are Off, the pump is powered off; enabling one selects its operating
mode before powering on. Each step waits for fresh MQTT confirmation. These
manual switches are separate from automatic tank regulation. Heat pump details
shows **Pump tank target** and **Tank reheat delta** separately from the UI goal.

UI tank goals are saved locally and exchanged as retained integer state on
`heisha_panel/<prefix>/tank_target`. Incoming goals never echo back. Followers
can edit the shared goal. Only the master applies automatic temperatures.
If you edit the goal offline, the panel keeps your pending change when MQTT
reconnects and publishes it as soon as the broker is ready. An older retained
message cannot replace it. Later live changes from other panels apply normally.
The saved goal survives a restart. Pending publication state lasts only until
the panel exits or restarts.

Pump controls use Panasonic names: **Comfort**, **Efficiency**, **Powerful**
(Off, 30, 60 or 90 minutes) and **Quiet** (Off, Level 1, 2 or 3).
**Space heating** preserves the current Tank enable state; Off stops only space
heating. Cooling/Auto modes are left to the pump controller. **Curve shift** is
available from -5 to +5 K with confirmed water control and weather compensation.
Unavailable or unknown settings have disabled controls.

**CV → Curve shift → Auto** adjusts the heating curve using room temperature.
Auto defaults to Off and is shared across panels. The master adjusts the heating curve while the pump
is heating the house or waiting for the compressor to start in Heat or
Heat + Tank mode. Corrections pause during tank heating and defrost.

The next automatic step determines the minimum wait. By default, the master waits
15 minutes to raise the shift by 1 K and 10 minutes to lower it by 1 K.
Time runs from the last automatic step, or from the moment control becomes
eligible for the first step. Changing direction or editing either interval
keeps the elapsed time.

Auto can lower the shift but cannot raise it for 30 minutes after space
heating starts, manually or automatically. Each compressor restart while
space heating is enabled starts a fresh 30-minute wait, even if an earlier
wait is still running. The panel detects a restart when compressor frequency
(TOP8) changes from 0 Hz to a positive value. A first positive reading,
retained replay and changes between positive frequencies do not start a wait.
The saved shift is still restored before an automatic CV restart.

The master shares the end of this wait as a retained UTC timestamp in
milliseconds on `heisha_panel/<prefix>/cv_warmup_until`. A new master
uses the remaining time. The master clears the topic when heating stops
or the wait ends. A panel that starts with heating already on and no shared
deadline follows the configured wait for each direction. Sharing requires a
synchronized clock. A locally observed start always starts the timer,
even while the clock is synchronizing.

While space heating is enabled, the master uses the following rules.

| Room temperature | Automatic action |
| --- | --- |
| Rising to target or less than 0.1 °C below it | Decrease once toward −5 K |
| Below target with no pending rise | Increase toward +5 K after the 30-minute wait |
| At target with no pending rise | Hold the current shift |
| Above target by up to and including the margin | Decrease toward −5 K |
| Above target by more than the margin | Stop space heating without waiting for the next step |

With the default 0.2 °C margin and a 19 °C target, heating stays on at
19.2 °C and stops above 19.2 °C. It restarts at 18.8 °C or below. In
Heat + Tank mode the panel switches to Tank only during the pause. In Heat
mode it switches pump power off.

After the pump confirms the stop, the panel saves the last confirmed shift
for that room target. Higher targets always have equal or higher saved shifts.
Saving a shift adjusts only conflicting entries. All targets start at 0 K.

While Auto is on, the current master resumes space heating when the room
reaches the restart threshold, including after a manual CV stop, a reboot,
a reconnect or a master change. **Turn Auto off to keep CV off manually.**
Saved shifts survive restarts.

Before restarting, the master checks live pump feedback and restores the
shift for the **current** target. This
adjustment can exceed 1 K.

If a switch or restore request goes unconfirmed, the master checks demand
and the reported pump state again. It can repeat the same request after
30 seconds. Only fresh feedback confirms a change. The master verifies the
current shift before enabling heating. After a CV restart, decreases can
resume after the configured downward interval. Increases require both the
upward interval and 30 minutes since the latest CV or compressor start. Each step uses the last reported correction.

With a 19.0 °C target, a rise from 18.8 to 18.9 °C leaves the normal
upward rule in effect. Only readings strictly above 18.9 °C can trigger
a decrease. A rise to 18.91 °C qualifies even if the display rounds it
to 18.9 °C. With a sensor reporting tenths, the first qualifying reading
is 19.0 °C. The master remembers a qualifying rise until the downward
interval expires. Equal readings keep it pending. Additional rises count
as one, and a drop or a change of target cancels it.

The master uses live MQTT feedback and never sends catch-up steps.
A new master starts a fresh wait for its first step. The same rules apply
day and night.

**Learned flow minimum** in **Heat pump details → Water temperatures** shows
the saved value or `--` if none exists. Desktop, Android, P4 and S3 still
synchronize this value. Learning and applying the minimum are temporarily
disabled on all four platforms, including when heating restarts.

Turn Auto off to use **−1 K** and **+1 K** again. The last offset is kept.
Manual adjustment stays available during pending requests, within the -5 to +5 K
bounds. Rapid clicks accumulate from the last chosen value. The first change is
sent immediately; further edits are combined and the final value is sent after
400 ms without another click. A newer final curve request replaces an older
curve request awaiting feedback; edits during other commands wait for their
completion. The display shows received correction and `set` correction separately
until the final value is confirmed. Connection loss cancels buffered edits.


Connect HeishaMon's MQTT publications and command subscription to the selected
broker before using pump controls. The panel sends pump commands under
`<prefix>/commands/`, with QoS 0 and retain disabled. The panel needs no proxy
configuration. The saved HTTP address
is only used for the existing measurement refresh, not for commands.
The panel waits for newer matching MQTT feedback before reporting confirmation.
Failed or unconfirmed requests are never retried automatically.
Startup, reconnect and Reload do not replay old commands. Automatic room control
can issue a new request once its current inputs and pump status are valid.
Hardware acceptance of these controls still needs validation on the installation.

Use the same topic prefix on HeishaMon and the panel. Firmware settings are under
**Heisha Panel > HeishaMon MQTT topic prefix** and **HeishaMon value expiry** in
menuconfig. Desktop accepts `--prefix TOPIC` and `--stale-seconds SECONDS`.
The default prefix is `panasonic_heat_pump`, with an expiry of 360 seconds. This
allows HeishaMon's normal 300-second full-data republish interval. For the
five-second simulator, `--stale-seconds 30` gives faster loss detection.

Each measurement expires independently; malformed values become unknown instead
of retaining an old number. Explicit `LWT Offline` publications hide readings
immediately; Online does not revive cleared readings without new measurements.
In internal mode, the port's message callback does not include broker-generated
Last Wills, so abrupt publisher loss is detected through expiry. In external
mode, the subscription also receives Last Wills and retained readings from the
external broker. Transport loss or a mode/address change invalidates MQTT data
and pending controls. Reconnection does not resend old commands.

COP uses the current operating mode's power readings. Extra-data-block power
readings take precedence once observed; legacy readings are not mixed with them.
COP stays unknown for missing/invalid/zero input power, idle or defrost operation,
or power values carried over from a previous operating mode/valve cycle.
Unchanged power readings may be older than their counterpart, as HeishaMon
publishes on change; each must remain within its expiry. These are current
values, not stored history or control feedback confirmation.

Open the list button next to Settings for **Heat pump details**. It shows reported
operating hours, heat pump starts, CV/tank backup heater hours, return temperature,
delta T, water pressure, controller sensor temperature, heating control strategy,
curve correction, and the selected power source. Scroll for additional readings.
The **Installation settings** section groups the fetched zone 1 sensor, heating
control mode and current curve correction. These update from the settings
snapshot and fresh MQTT feedback; missing values remain unknown.

Counters are the latest totals reported by the heat pump, stored only in RAM.
The panel does not increment them, derive daily totals, save history, or log to an
SD card/database. A reported counter reset is displayed as received. Expired,
invalid or offline counters show unknown, including distinguishing a real zero
from missing data. No energy total is inferred by integrating power.

The controller sensor is labelled separately; `Z1_Temp` is not treated as a room
temperature because it can contain water temperature. Temperature sentinel values
such as 127, -128 and -78 are rejected by sensor-specific ranges. A curve correction
is shown only in weather-compensation mode and within -5 to +5 K; direct water
temperature requests are never presented as a curve correction.

The listener stays active across Wi-Fi reconnects. If broker startup fails, the
interface stays available and the log reports the failure; restart the panel to
retry. On desktop, closing the window or pressing Ctrl+C stops the broker and
releases its port. If port 1884 is already in use, the application logs the error
and keeps the interface open. Authentication is intentionally disabled for now.

The desktop listener uses port **1884**; firmware uses **1883**. When sending
simulated data to the desktop app, pass `--port 1884`.

## Send simulated HeishaMon data

Start the desktop application or use a panel running the broker, then open a
second terminal in the project directory. Install the simulator dependency once:

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r scripts/requirements.txt
```

Publish a CV heating simulation to the local desktop broker:

```bash
python scripts/heishamon_simulator.py 127.0.0.1 --port 1884
```

Replace `127.0.0.1` with a panel or another MQTT server's address as needed. The
script defaults to plain TCP port 1883 for firmware; use `--port 1884` for
the desktop app. It uses no authentication and publishes every five
seconds until Ctrl+C. Temperatures, water flow, and compressor frequency vary
slowly. Sensor values are retained; availability uses `LWT` with `Online` and
`Offline`, including a Last Will for an interrupted connection.

Other examples:

```bash
python scripts/heishamon_simulator.py 192.168.1.50 --mode dhw
python scripts/heishamon_simulator.py --mode standby --once
python scripts/heishamon_simulator.py --interval 2 --count 10
python scripts/heishamon_simulator.py --prefix test_heat_pump --port 1884
python scripts/heishamon_simulator.py --dry-run
```

`--dry-run` prints one snapshot without connecting or requiring Paho MQTT.
`--once` sends one snapshot, marks the simulator Offline, and exits. Continuous
runs and finite `--count` runs also mark it Offline when they stop normally.

If the broker is unavailable, rejects the connection, or disconnects, the script
keeps retrying with a 1–30 second backoff until Ctrl+C. Publishing resumes after
reconnection. Interrupted updates are retried and do not consume `--count`;
`--once` also waits for a successful update rather than exiting after a connection
failure.

The simulator follows the [official HeishaMon topics](https://github.com/Egyras/HeishaMon/blob/master/MQTT-Topics.md)
under the default prefix `panasonic_heat_pump`. It models one zone with weather
compensation, water temperature control, and a DHW tank. Power readings use the
legacy `main/Heat_Power_*` and `main/DHW_Power_*` topics in watts; this is not a
profile for every Aquarea model. COP is derived from power values rather than
published as an invented sensor topic. The script sends sensor data only, with
no commands or command handling.

Use a separate test broker or `--prefix` when a real HeishaMon already publishes
to the same server, so test values do not replace its readings. The panel's GUI
updates while the simulator is running. It returns to unknown values when the
simulator publishes Offline on exit, or when readings expire.

## Update over Wi-Fi (P4 and S3)

After the first USB installation with Wi-Fi configured:

1. Find `Update page: http://.../` in the device logs.
2. Open that address in a browser on the same local network.
3. Wait until the page says it is ready.
4. Select the application from the matching build directory and click
   **Install update**. For P4, choose `build/p4/heisha_panel.bin`.
5. Keep the panel powered until it restarts, then reopen the page to check its version.

The update page has no password. Use it on a trusted local network. Upload only
the application for the matching board, not a bootloader or partition table.
The server validates the chip type and project before selecting the inactive slot.

Alternatively, upload an already built image from the terminal:

```bash
./tools/upload.sh p4 192.168.1.50
./tools/upload.sh s3 192.168.1.51
```

Replace the address with your panel's address and choose its profile. Omitting
the profile defaults to P4 for existing scripts. This command uploads the existing
firmware; it does not build it. If an upload is interrupted, reconnect and check
the firmware version before trying again.

### Automatic Android, S3 and P4 updates with GitHub Actions

Pushes and manual runs on `main` run desktop tests and build both panel
firmware images. To deploy a commit already on `main`, push a release tag
in the form `vMAJOR.MINOR.PATCH` (for example, `v0.2.0`) or select that tag
for a manual run.

The self-hosted Linux runner verifies that the tag points to the checked-out
commit and that the commit belongs to the history of `main`. Once the desktop
tests and both firmware builds pass, the runner builds, installs and launches
the Android app and updates the S3 and P4 one at a time. An offline tablet
does not block panel updates. If one panel is offline, the workflow still
attempts the other update.

On the runner, put each panel's IPv4 address on one line in its own file.

| Panel | Address file | Example |
| --- | --- | --- |
| S3 | `~/Projects/etc/heisha-panel/s3` | `192.168.1.51` |
| P4 | `~/Projects/etc/heisha-panel/p4` | `192.168.1.50` |

Keep these files outside Git and reserve the addresses on your DHCP server.
The runner needs `curl`, `jq` and HTTP access to both panels on the trusted LAN.
To deploy an existing build manually, use `./tools/deploy-panel.sh s3` or
`./tools/deploy-panel.sh p4`.

Each job checks the panel type and readiness, uploads once, then waits up
to two minutes for the other OTA slot to report a successful startup. If a
job fails, check that panel before rerunning the failed job.

## Common questions

**ESP-IDF cannot be found**

Run `source /path/to/esp-idf/export.sh`, using your own installation path.
Check `idf.py --version`; it should report v6.1.1.

**Linux reports “permission denied” for the USB port**

Your account needs access to the serial port. On Ubuntu, Debian, and Rocky Linux,
this is usually the `dialout` group:

```bash
sudo usermod -aG dialout "$USER"
```

Log out and back in before trying again. See
[Espressif's serial connection guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/establish-serial-connection.html)
if your distribution uses a different group or the port does not appear.

**Can I build on both a Mac and a Linux computer?**

Yes. Install ESP-IDF's tools separately on each computer. Share the source files,
configuration defaults, and `dependencies.lock` files, but keep `build/`,
`managed_components/`, and local `sdkconfig` files separate.

## License and credits

This project is based on Waveshare's
[P4 LVGL example](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/tree/642bb78010b6a5782d3ee88fefcb08206391db9e/examples/esp-idf/lvgl-v9)
and [S3 LVGL example](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4B/tree/main/examples/esp-idf/02_lvgl_demo_v9).
The firmware uses Waveshare's official board support packages for
[P4 3.0.2](https://components.espressif.com/components/waveshare/esp32_p4_wifi6_touch_lcd_4b/versions/3.0.2)
and [S3 2.0.0](https://components.espressif.com/components/waveshare/esp32_s3_touch_lcd_4b/versions/2.0.0).

See [LICENSE](LICENSE) for the Apache-2.0 license. Third-party components retain
their own licenses. Project documentation and application text are in English.

## Run on an Android tablet

The Android app runs the same controls and master election as the desktop
app. It fits the square panel to the shorter side of the screen and centres it
between black bars in portrait and landscape. The display stays awake while
the panel is visible. Android 8.0 (API 26) or later is required.

### Build and install

On Linux or macOS, install JDK 17, CMake 3.24 or newer, Ninja, zip and the
Android SDK command-line tools. Set `ANDROID_HOME` to your SDK directory
if it differs from `~/Android/Sdk` or `~/Library/Android/sdk`. With
`sdkmanager` on your PATH, run these commands from the project root.

```bash
sdkmanager "platform-tools" "platforms;android-36" "build-tools;36.0.0" "ndk;28.2.13676358"
./build.sh android
```

The first build downloads the pinned native dependencies. You can copy
`build/android/heisha-panel-arm64-v8a.apk` to an ARM64 tablet and open it
there, or use ADB with USB debugging enabled.

```bash
adb install -r build/android/heisha-panel-arm64-v8a.apk
```

The default build targets ARM64. For a 32-bit ARM tablet, run
`ANDROID_ABI=armeabi-v7a ./build.sh android`. For an x86-64 emulator,
use `ANDROID_ABI=x86_64`. Each APK name includes its ABI.

This is a locally signed debug APK. Keep a private backup of
`~/Projects/etc/heisha-panel/debug.keystore` outside the repository.
Updates must use the same signing key to keep the existing installation
and its app-private settings. The tablet uses Android app updates instead
of the ESP32 firmware uploader.

### Wireless installation

Pair the tablet once with ADB on each installing machine. Create
`~/Projects/etc/heisha-panel/tablet` with one line containing the wireless
debugging address and the device serial separated by a space, for example
`192.0.2.10:40000 EXAMPLE123`. Use the connection port shown on the
Wireless debugging screen. The pairing dialog uses a temporary port.
If the configured connection fails, the installer looks for another ADB
connection port advertised for the same IP address and serial via mDNS.
Run `./tools/deploy-android.sh` to build, verify the
device serial, install and launch the app.

### Connect the tablet

Android connects only to an external MQTT broker. Open **Settings → MQTT**
and enter the same broker address as the other panels. The default port is
`1883`. You can also use a P4 or S3 running its own broker, or a desktop
panel on port `1884`. The tablet can become CV master on that broker.

An upgrade keeps the saved external address. If you previously used the
tablet's internal broker, choose a broker on another device and point
HeishaMon and your other panels to it too. Until you enter a valid address,
the tablet stays disconnected from MQTT. To disconnect later, clear the
address and tap the checkmark or **Back**. The address stays empty after
restarting the app.

Press Home to leave the panel running. A foreground service keeps the
network workers active while the interface is hidden. Remove Heisha Panel
from Recents to stop it. Android power management and network interruptions
can still suspend communication. Keep a wall tablet powered and the panel
visible for continuous operation. Open the app again after a tablet restart.

## Run the interface on your computer

The desktop target runs the shared LVGL thermostat interface in a window. Use the mouse
as a touchscreen. It also runs the same MQTT broker on port 1884. ESP-IDF and a
connected board are not required. The computer supplies networking; this target
does not emulate ESP32 hardware or provide firmware OTA updates.

Install CMake, Git, a C/C++ compiler, SDL2 and libcurl development files:

- Ubuntu/Debian: `sudo apt install build-essential cmake git libsdl2-dev libcurl4-openssl-dev`
- Rocky Linux 9 (with EPEL enabled): `sudo dnf install gcc gcc-c++ cmake git SDL2-devel libcurl-devel`
- macOS (with Apple's command-line tools installed): `brew install cmake sdl2`

macOS supplies libcurl through Apple's developer tools. The desktop build also
downloads a pinned cJSON source archive; its upstream license is retained.

From the project directory:

```bash
./build.sh desktop
./build/desktop/heisha_panel_desktop --p4
```

You can also build with `./build.sh` (desktop is the default).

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

Use `--s3` instead of `--p4` for a 480 × 480 window; the default is 720 × 720.
Close the window to exit. Both sizes use LVGL 9.3.0, matching the P4; the S3
firmware uses LVGL 9.5.0, so its appearance still needs checking on the board.

The first configuration downloads pinned LVGL and Espressif Mosquitto sources
into `build/desktop/`. No separate Mosquitto service needs to be installed.
SDL2 must already be installed; the build never downloads SDL2.
A graphical desktop session is required for an interactive window.

For a three-second rendering check without a graphical session:

```bash
SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
  ./build/desktop/heisha_panel_desktop --p4 --smoke-test
```

This checks startup and rendering, not real touch input or board performance.
The broker also runs during smoke tests and screenshots.
Use `--screenshot output.bmp` to save a preview and exit.

The home screen updates from HeishaMon messages on the configured prefix.
Missing, invalid, offline, or expired readings remain unknown. The settings button
opens the HeishaMon address and room-topic settings. Tap CV for heating controls.

## Configure the HeishaMon address

Open **Settings**, enter an IP address or hostname such as `heishamon.local`,
and finish editing with Enter, the keyboard checkmark, or Back. Text fields
save automatically when editing finishes; switches and topic selections save
immediately. There are no Save buttons or unsaved-change dialogs. Invalid text
shows an error and keeps the previous saved setting. Both the on-screen keyboard
and desktop keyboard can be used. An optional HTTP port is accepted, for example `192.0.2.20:8080`.
Leaving the address empty disables automatic reads.

After saving, at startup and when selecting **Reload**, the panel reads the data
used by the application in the background. A read-only GET to `/json` retrieves
the available readings together. Used parameters missing from that response,
such as `Z1_Sensor_Settings` (TOP111), are requested individually through
`/json?topic=TOP111`. Unused parameters are ignored. An absent extra-power block
is treated as unsupported rather than probing every extra-power channel.

HTTP and MQTT update the same current values in RAM. A slow HTTP response cannot
overwrite MQTT values received after that request started. If a value receives
no update within the freshness interval (360 seconds by default, configurable
with desktop `--stale-seconds`), the panel requests it again over HTTP. Several
due values share one JSON request; a single due value uses its individual
endpoint. Missing parameters are retried at that interval, while network
failures use a 5–30 s backoff without blocking the interface. Unsupported or
invalid readings remain unknown. HeishaMon's HTTP response contains its latest
decoded values; it does not force a new measurement by the heat pump.

Every HTTP request appears in the console log, followed by its HTTP status (or
failure) and elapsed time, for example:

```text
HeishaMon HTTP: GET http://heishamon.local/json
HeishaMon HTTP: GET http://heishamon.local/json -> HTTP 200 (34 ms)
```

These reads do not enable topic groups or change the pump configuration.
`.local` names require working mDNS on the LAN.

The home screen shows two independent connection indicators. **MQTT connected**
means fresh MQTT feedback has arrived. **HeishaMon connected** means an HTTP
refresh succeeded within the freshness interval. HTTP failures and MQTT outages
affect their own indicators. Heat pump faults appear separately below the title.

The address persists across restarts. On ESP32 it is stored in NVS; downloaded
values remain in RAM only. Desktop stores the address in:

- macOS: `~/Library/Application Support/Heisha Panel/settings.conf`
- Linux: `$XDG_CONFIG_HOME/heisha-panel/settings.conf`, falling back to
  `~/.config/heisha-panel/settings.conf` when that variable is unset.

Use `HEISHA_SETTINGS_FILE=/path/to/settings.conf` to select an isolated desktop
configuration, for example during testing. The desktop saves by atomically
replacing a private configuration file. MQTT command-line options are
not persisted by this settings screen.
