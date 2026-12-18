# Set up Heisha Panel

[Heisha Panel](../README.md)

Start here when Heisha Panel is installed. For a new board, see
[Installation](install.md). Desktop and Android users can skip to
[HeishaMon and MQTT](#heishamon-and-mqtt).

[Wi-Fi setup](#set-up-wi-fi-on-the-panel) · [Connection checks](#check-the-connection) ·
[SwitchBot](#use-a-switchbot-meter-plus) · [MQTT room sensor](#use-an-mqtt-room-sensor-or-target)

## Before you start

Have your 2.4 GHz Wi-Fi password and HeishaMon address ready. Decide where
the MQTT broker will run. For one standalone panel, choose **Internal broker**.
If HeishaMon already uses a broker, connect the panel to that same broker.
Use a trusted network because MQTT connections are unencrypted and unauthenticated.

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

## HeishaMon and MQTT

The HTTP address lets the panel read settings and measurements. Pump commands
and confirmations use MQTT. Configure both connections.

| Your setup | What to enter |
| --- | --- |
| P4 or S3 runs the broker | In HeishaMon, use the panel IP address and port `1883`. Leave username and password empty. |
| Desktop runs the broker | In HeishaMon, use the computer's LAN IP and port `1884`. Leave username and password empty. |
| Existing broker or another panel | In **Settings → MQTT**, enter the broker host and port. Use the same broker in HeishaMon. Android always uses an external broker. |

Enable HeishaMon's MQTT publications and command subscription. The panel
defaults to the prefix `panasonic_heat_pump`. Use the same prefix on both
sides. For a custom prefix, multiple panels or broker logs, see the
[MQTT guide](mqtt.md).

### Set or change the HTTP address

Open **Settings**, enter an IP address or hostname such as `heishamon.local`,
and finish editing with Enter, the keyboard checkmark, or Back. Text fields
save automatically when editing finishes. Switches and topic selections save
immediately. There are no Save buttons or unsaved-change dialogs. Invalid text
shows an error and keeps the previous saved setting. Both the on-screen keyboard
and desktop keyboard can be used. An optional HTTP port is accepted, for example `192.0.2.20:8080`.
Leaving the address empty disables automatic reads.

## Check the connection

The home screen shows two independent connection indicators. **MQTT connected**
means fresh MQTT feedback has arrived. **HeishaMon connected** means an HTTP
refresh succeeded within the freshness interval. HTTP failures and MQTT outages
affect their own indicators. Heat pump faults appear separately below the title.

| What you see | What to check |
| --- | --- |
| HeishaMon disconnected | Check the HTTP address, try the IP instead of `heishamon.local` and tap **Reload**. |
| MQTT disconnected | Verify broker address, port and topic prefix, then check for [incoming messages](mqtt.md#internal-mqtt-broker). |
| No room temperature | Select a sensor below and wait for a live reading. |
| CV switch unavailable | Check that this panel is the [master](mqtt.md#multiple-panels) and has fresh pump feedback. |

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

## Use an MQTT room sensor or target

In **Settings**, choose the measured temperature under **Room temperature sensor**
and the desired temperature under **Room target topic**. For example, publish
the reading to `sensors/living_room/temperature` and the target to
`sensors/living_room/target_temperature`. The panel keeps the room name from
older `thermostat/` selections. Update external publishers and subscribers to
use the new `sensors/` prefix.

Both lists hide unselected topics more than 15 minutes after the last valid
update received by the panel. Each selected topic stays visible, even after
a restart. A new valid update makes a hidden topic available again.

Choose **None** under **Room target topic** to set the target directly on
the panel. Open [Heating and hot water](controls.md) to check readings and
adjust the target. [Automatic curve shift](curve.md) is optional and starts off.
