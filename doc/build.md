# Build and flash the firmware

[Heisha Panel](../README.md)

Build Heisha Panel on Linux or macOS with ESP-IDF. You can compile without
a connected board. You need the board and a USB data cable for the first
installation. If you already have a compatible application file and an installed
panel, use the [browser update guide](install.md#update-over-wi-fi).

Check the [supported boards](../README.md#choose-your-board), especially
the P4 chip revision and display controller. For other platforms, follow the
[desktop](desktop.md) or [Android](android.md) guide.

[macOS](#macos) · [Ubuntu or Debian](#ubuntu-or-debian-linux) ·
[Rocky Linux](#rocky-linux-9) · [USB installation](#install-on-your-board-over-usb) ·
[Common questions](#common-questions)

## 1. Prepare your computer

You need an internet connection and **ESP-IDF v6.1.1**, Espressif's firmware build
tools. Python **3.10 or later** is required. Python 3.13 has been tested.

Follow the instructions for your operating system below. If you already have
ESP-IDF v6.1.1 installed, you can use that installation and skip its download.

### macOS

Install Apple's command-line tools if they are not already installed.

```bash
xcode-select --install
```

Use [Homebrew](https://brew.sh/) to install the remaining tools.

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

Install Python 3.13 alongside the system Python, plus the build tools.

```bash
sudo dnf install dnf-plugins-core epel-release
sudo dnf config-manager --set-enabled crb
sudo dnf install python3.13 python3.13-pip git wget gcc gcc-c++ make flex bison \
  gperf cmake ninja-build ccache libffi-devel openssl-devel dfu-util libusb1 curl
```

Check with `python3.13 --version`. The regular `python` command can remain on 3.9.
If the ESP-IDF scripts offer to install Python 3.11 or 3.12, answer **N**. They
will continue looking for 3.13. To suppress those prompts in the current Bash
session, run `unset -f command_not_found_handle`.

For other Linux distributions, follow
[Espressif's Linux and macOS setup guide](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/get-started/linux-macos-setup-legacy.html).
Python 3.13 for Rocky Linux 9 is provided by
[EPEL](https://developers.redhat.com/articles/2025/09/22/install-python-313-red-hat-enterprise-linux-epel).

## 2. Get the project and ESP-IDF

If you already have the project, use your existing checkout. Otherwise run
these commands or download [Heisha Panel](https://github.com/derksen-it/heisha-panel)
as a ZIP and extract it to `~/esp/heisha-panel`.

```bash
mkdir -p "$HOME/esp"
cd "$HOME/esp"
git clone https://github.com/derksen-it/heisha-panel.git
```

If you already have ESP-IDF v6.1.1 installed, activate it with
`source /path/to/esp-idf/export.sh` and continue with step 3.
Otherwise download ESP-IDF next to the project.

```bash
mkdir -p "$HOME/esp"
cd "$HOME/esp"
git clone --branch v6.1.1 --recursive https://github.com/espressif/esp-idf.git
```

Check that both directories are inside `~/esp`.

```text
esp/
├── heisha-panel/
└── esp-idf/
```

You can use any folder location. Keeping these two folders next to each other
lets the build script find ESP-IDF automatically. If ESP-IDF is elsewhere,
activate that installation before building.

Install the tools for both boards once.

```bash
cd "$HOME/esp/esp-idf"
./install.sh esp32p4,esp32s3
source ./export.sh
```

This downloads the tools for your computer and creates a local Python environment.
You do not need to replace your system Python or install Python packages with sudo.

## 3. Choose a build profile

Choose **one** profile for your board. The example uses P4. For S3,
replace the last line with `profile=s3`.

```bash
cd "$HOME/esp/heisha-panel"
profile=p4
```

Keep using the same terminal for the following steps.

ESP-IDF downloads the Waveshare board support package automatically for
either profile. You will set up Wi-Fi on the panel after installation.

## 4. Build the firmware

```bash
./build.sh "$profile"
```

The first build takes longer because it downloads and compiles dependencies.
When it finishes, look for **Project build complete**.

The build produces a board-specific application file.

| Profile | Application firmware |
| --- | --- |
| P4 revision 1.x | `build/p4/heisha_panel.bin` |
| S3 | `build/s3/heisha_panel_s3.bin` |

If the P4 build reports an incompatible revision or clock, move
`targets/p4/sdkconfig` outside the project as a backup. Run `./build.sh p4`
again to generate a fresh configuration at 360 MHz.

For later builds, use `./build.sh p4` or `./build.sh s3`.
Running `./build.sh` without an argument builds the desktop version.

### Resume work in a new terminal

If you opened a new terminal, activate ESP-IDF again and set your profile.
Use `profile=s3` on the last line for the S3.

```bash
source "$HOME/esp/esp-idf/export.sh"
cd "$HOME/esp/heisha-panel"
profile=p4
```

Change the paths and profile if needed. The build script accepts an activated
ESP-IDF installation through `IDF_PATH`. It does not depend on these example paths.

### Optional custom MQTT prefix

If your HeishaMon installation uses a custom prefix, set it in
[menuconfig](mqtt.md#topic-prefix-and-expiry) before flashing.

```bash
idf.py -C "targets/$profile" -B "$PWD/build/$profile" menuconfig
./build.sh "$profile"
```

## Install on your board over USB

The first installation requires USB. Connect the correct board with a USB data
cable, then list the available serial ports.

```bash
python -m serial.tools.list_ports
```

Typical names are `/dev/cu.usbmodem...` on macOS and `/dev/ttyACM0` or
`/dev/ttyUSB0` on Linux. Unplug and reconnect the board to identify its port.

With `profile` set to your board, replace `YOUR_PORT` below with the actual port.

```bash
idf.py -C "targets/$profile" -B "$PWD/build/$profile" -p YOUR_PORT flash monitor
```

This installs the matching application, bootloader, and partition table, then
shows the device logs. Flashing replaces the existing firmware. Exit the log
monitor with **Ctrl+]**.

Next, [set up Wi-Fi, HeishaMon and your room sensor](setup.md). For later
updates, use the [browser](install.md#update-over-wi-fi) or
[command line](deployment.md). For S3 diagnostics and migration, see the
[S3 maintenance guide](s3.md).

## Common questions

**ESP-IDF cannot be found**

Run `source /path/to/esp-idf/export.sh`, using your own installation path.
Check `idf.py --version`. It should report v6.1.1.

**Linux reports “permission denied” for the USB port**

Your account needs access to the serial port. On Ubuntu, Debian, and Rocky Linux,
this is usually the `dialout` group.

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
