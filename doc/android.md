# Android tablet

[Heisha Panel](../README.md)

The Android app runs the same controls and master election as the desktop
app. It fits the square panel to the shorter side of the screen and centres it
between black bars in portrait and landscape. The display stays awake while
the panel is visible. Android 8.0 (API 26) or later is required.

If the app is already installed, [connect the tablet](#connect-the-tablet).
To build it yourself, download and extract the [project source](https://github.com/derksen-it/heisha-panel)
or use an existing checkout. The Android build does not require ESP-IDF.

## Build and install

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

## Wireless installation

Pair the tablet once with ADB on each installing machine. Create
`~/Projects/etc/heisha-panel/tablet` with one line containing the wireless
debugging address and the device serial separated by a space, for example
`192.0.2.10:40000 EXAMPLE123`. Use the connection port shown on the
Wireless debugging screen. The pairing dialog uses a temporary port.
If the configured connection fails, the installer looks for another ADB
connection port advertised for the same IP address and serial via mDNS.
Run `./tools/deploy-android.sh` to build, verify the
device serial, install and launch the app.

## Connect the tablet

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

Next, [set the HeishaMon address](setup.md#set-or-change-the-http-address)
and [check the connections](setup.md#check-the-connection).
