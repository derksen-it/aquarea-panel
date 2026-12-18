# Connect your panel and room sensor

[Heisha Panel](../README.md) · [Install firmware](install.md) · [Use the controls](controls.md)

Have your Wi-Fi password and HeishaMon address ready. The panel reads pump
settings over HTTP and uses MQTT to exchange live readings, commands and
confirmations. Use a trusted network. The MQTT connection has no password
or encryption.

Using a [computer](desktop.md) or [tablet](android.md)? Use the device's
network connection and go straight to [HeishaMon and MQTT](#heishamon-and-mqtt).

## Set up Wi-Fi on the panel

On the S3 or P4, complete the three screens that appear at first start.

1. **Wi-Fi** — Tap **Scan** and choose your 2.4 GHz WPA2/WPA3 Personal
   network, or type the name. Enter the password and tap **Connect**.
   When an IP address appears, tap **Next**.
2. **HeishaMon** — Select the detected hostname or IP address, or enter it
   yourself. Tap **Connect**. The wizard advances once the panel can read
   HeishaMon. If `heishamon.local` fails, try its IP address.
3. **MQTT settings** — Choose **Internal broker** for a standalone panel.
   If HeishaMon already uses a broker, choose **External broker** and enter
   its address. **Use HeishaMon broker** copies the host and port configured
   in HeishaMon. Review them and tap **Finish setup**.

The panel saves Wi-Fi details only after it gets an IP address. If the
30-second connection attempt fails, check the password and signal. When
changing networks, the panel tries to reconnect to the last saved network.

## HeishaMon and MQTT

Open **Settings → MQTT** to review your choice. A broker is the server
that delivers messages between HeishaMon and your panels.

| Where the broker runs | What to configure |
| --- | --- |
| On the S3 or P4 | Choose **Internal broker**. In HeishaMon, enter the panel IP and port `1883`. |
| On the desktop | Choose **Internal broker**. In HeishaMon, enter the computer's LAN IP and port `1884`. Keep the app open. |
| On another device | Choose **External broker**. Enter the same host and port in HeishaMon and on every panel. Android always uses this option. |

Leave the username and password empty for the built-in broker. In HeishaMon,
enable MQTT publishing and the command subscription. Use the same topic
prefix on both sides. The default is `panasonic_heat_pump`.
[Check the prefix or connect more panels](mqtt.md).

### Set or change the HTTP address

Open **Settings** and enter the HeishaMon hostname or IP, for example
`heishamon.local` or `192.0.2.20:8080`. Press Enter, the keyboard checkmark
or **Back** to save. Invalid entries leave the saved address unchanged.
Clearing the field disables automatic HTTP reads. Tap **Reload** to read
the settings again.

## Check the connection

Look for **HeishaMon connected** and **MQTT connected** on the home screen.
The first confirms a recent HTTP read. The second confirms fresh MQTT data.
The wizard can finish while MQTT is still disconnected.

| Symptom | What to try |
| --- | --- |
| HeishaMon disconnected | Check the HTTP address. Try the IP instead of the hostname and tap **Reload**. |
| MQTT data is stale or missing | Check the broker, port and prefix. [Look for incoming messages](mqtt.md#internal-mqtt-broker). |
| No room temperature | Select a sensor below and wait for a live reading. |
| CV switch unavailable | Check that this panel is the [master](mqtt.md#multiple-panels) and that the pump is reporting its state. |

## Use a SwitchBot Meter Plus

1. Place the meter in the room you want to heat, within Bluetooth range of
   an S3 or P4. Scanning starts automatically. No pairing or hub is needed.
2. Open **Settings → Bluetooth**. Identify the meter by its Bluetooth address.
   A direct reading also shows humidity, signal strength and battery level
   when available.
3. Select **Use**. This chooses one room sensor for all panels on the same
   broker and prefix. Clearing **Use** selects **None**.
4. If another panel needs the reading over MQTT, enable **Share** on one
   panel that receives the meter directly. For a single panel, leave it off.

**Use** and **Share** are independent. Each panel remembers which meters it
shares. You can share several meters and use one for heating. A P4 whose
C6 firmware lacks Bluetooth over SDIO can receive another panel's shared
reading over MQTT.

A stored reading can appear immediately. Heating control waits for a live
reading. After 60 seconds without an update, the reading expires. If a
meter disappears, move it closer and check its battery. Selected or shared
meters stay listed. [See the MQTT topics for shared meters](mqtt.md#current-room-temperature).

## Use an MQTT room sensor or target

Have your home automation system publish temperatures in degrees Celsius.
Then open **Settings** and select the corresponding topics.

| Setting | Example topic | Example value |
| --- | --- | --- |
| **Room temperature sensor** | `sensors/living_room/temperature` | `19.6` |
| **Room target topic** | `sensors/living_room/target_temperature` | `20.0` |

Leave **Room target topic** at **None** to set the target on the panel.
If a topic is missing, publish a fresh reading. The panel hides unselected
topics after 15 minutes without an update. Selected topics stay visible.

Next, [set the room target](controls.md#room-target). To have the panel adjust
heating automatically, [enable Auto](curve.md).
