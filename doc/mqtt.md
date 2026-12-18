# MQTT and HeishaMon reference

[Heisha Panel](../README.md)

For a first installation, follow [Set up Heisha Panel](setup.md).
This reference covers broker configuration, control messages, shared settings
and the interaction between MQTT and HTTP.

[Broker](#internal-mqtt-broker) · [Multiple panels](#multiple-panels) ·
[Shared settings](#shared-settings) · [Commands](#pump-commands) ·
[HTTP refresh](#http-refresh)

## Choose a broker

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
must use the same broker and topic prefix. The panel subscribes directly. It
does not forward traffic between brokers. External connections currently use
plain TCP without authentication or TLS. No credentials or URL paths belong in
the address field.

## Internal MQTT broker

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
panel's address. Local MQTT clients can use `127.0.0.1`. Allow incoming TCP port
1884 in the computer's firewall if HeishaMon connects over the LAN.

The device logs show `Starting internal MQTT broker` followed by Mosquitto's
`mosquitto version ... running` when the listener has started. You can check
incoming messages with `mosquitto_sub` from the Mosquitto command-line clients.

```bash
mosquitto_sub -h PANEL_IP -p 1883 -t 'panasonic_heat_pump/#' -v
```

Replace `PANEL_IP` with the panel's address and adjust the topic prefix if your
HeishaMon configuration uses a different one. The broker routes MQTT messages between clients and processes HeishaMon sensor
publications for the thermostat display. Manual controls and automatic curve
corrections publish commands through the selected MQTT transport. Internal retained
values are held in RAM and lost when that broker stops. External retained values
are managed by the selected external broker.

The listener stays active across Wi-Fi reconnects. If broker startup fails, the
interface stays available and the log reports the failure. Restart the panel to
retry. On desktop, closing the window or pressing Ctrl+C stops the broker and
releases its port. If port 1884 is already in use, the application logs the error
and keeps the interface open. Authentication is intentionally disabled for now.

For [simulated data](simulator.md) on desktop, pass `--port 1884`.

## Multiple panels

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

## Current room temperature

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

## Shared settings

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

## Pump commands

Connect HeishaMon's MQTT publications and command subscription to the selected
broker before using pump controls. The panel sends pump commands under
`<prefix>/commands/`, with QoS 0 and retain disabled. HeishaMon receives commands directly through the
broker. The HTTP connection refreshes measurements.
The panel waits for newer matching MQTT feedback before reporting confirmation.
[Automatic heating](curve.md#stops-and-restarts)
can retry a switch or restore after checking demand and feedback again.
Startup, reconnect and Reload do not replay old commands. Automatic room control
can issue a new request once its current inputs and pump status are valid.
Verify the reported pump state after a change.

## Topic prefix and expiry

Use the same topic prefix on HeishaMon and the panel. Firmware settings are under
**Heisha Panel > HeishaMon MQTT topic prefix** and **HeishaMon value expiry** in
menuconfig. Desktop accepts `--prefix TOPIC` and `--stale-seconds SECONDS`.
The default prefix is `panasonic_heat_pump`, with an expiry of 360 seconds. This
allows HeishaMon's normal 300-second full-data republish interval. For the
five-second simulator, `--stale-seconds 30` gives faster loss detection.

Each measurement expires independently. Malformed values become unknown instead
of retaining an old number. Explicit `LWT Offline` publications hide readings
immediately. Online does not revive cleared readings without new measurements.
In internal mode, the port's message callback does not include broker-generated
Last Wills, so abrupt publisher loss is detected through expiry. In external
mode, the subscription also receives Last Wills and retained readings from the
external broker. Transport loss or a mode/address change invalidates MQTT data
and pending controls. Reconnection does not resend old commands.

## MQTT logs

Every incoming MQTT publication is logged, including topics outside the configured
HeishaMon prefix. Each line contains client ID, topic, QoS, retain flag, payload
length, and escaped payload. Desktop writes to its terminal. P4/S3 use the serial
ESP-IDF log (`panel_mqtt`). Connection attempts are logged without passwords.
`RX PUBLISH` means received data. `TX COMMAND` and `TX TARGET` mean outgoing
control requests and room targets. A retained startup snapshot is received once
per subscription. It does not mean the panel is republishing those readings.
Payload previews are limited to 128 bytes, topic previews to 128 bytes, and client
IDs to 64 bytes. Longer values are marked as truncated. These are console logs,
not persistent history or an MQTT packet capture. Broker-generated Last Wills
are not passed to this incoming-publication callback.

## HTTP refresh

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
due values share one JSON request. A single due value uses its individual
endpoint. Missing parameters are retried at that interval, while network
failures use a 5–30 s backoff without blocking the interface. Unsupported or
invalid readings remain unknown. HeishaMon's HTTP response contains its latest
decoded values. It does not force a new measurement by the heat pump.

Every HTTP request appears in the console log, followed by its HTTP status (or
failure) and elapsed time. A successful request looks like this.

```text
HeishaMon HTTP: GET http://heishamon.local/json
HeishaMon HTTP: GET http://heishamon.local/json -> HTTP 200 (34 ms)
```

These reads do not enable topic groups or change the pump configuration.
`.local` names require working mDNS on the LAN.

## Local storage

The [HeishaMon HTTP address](setup.md#set-or-change-the-http-address)
persists across restarts. ESP32 boards save it in NVS. Downloaded values
remain in RAM only. The desktop file location depends on the operating system.

- macOS: `~/Library/Application Support/Heisha Panel/settings.conf`
- Linux: `$XDG_CONFIG_HOME/heisha-panel/settings.conf`, falling back to
  `~/.config/heisha-panel/settings.conf` when that variable is unset.

Use `HEISHA_SETTINGS_FILE=/path/to/settings.conf` to select an isolated desktop
configuration, for example during testing. The desktop saves by atomically
replacing a private configuration file. MQTT command-line options are
not persisted by this settings screen.
