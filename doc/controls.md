# Heating, hot water and pump readings

[Heisha Panel](../README.md)

After [setup](setup.md), tap **CV** for space heating or **TANK** for
domestic hot water (DHW). For troubleshooting, [check the connections](setup.md#check-the-connection)
and [which panel is master](mqtt.md#multiple-panels).

[Room target](#room-target) · [Powerful mode](#powerful-mode) ·
[Hot water](#hot-water-and-tank-regulation) · [Heat pump details](#heat-pump-details)

## Home screen and power buttons

The home screen shows the selected external room temperature and room target in
CV, alongside tank temperatures, outdoor temperature, water flow and instantaneous
COP when available. Missing room readings stay unknown. Flow temperature, reported
water target and other pump readings are available in **Heat pump details**.
Heating, DHW, standby, defrost and reported faults follow received feedback.

Tap **CV** or **TANK** for its control screen. The round power buttons on
the home screen light up orange for CV and blue for TANK when enabled.
The corresponding switches on the control screens are green when on and
gray when off. Both show the confirmed pump state. A dimmed control is
unavailable. **Back** stays at the upper right of each
secondary screen. CV switching requires the master. Tank switching also
works on followers. Switching Tank Off preserves heating/cooling. When both
functions are Off, the pump is powered off. Enabling one selects its operating
mode before powering on. Each step waits for fresh MQTT confirmation. These
manual switches are separate from automatic tank regulation. Heat pump details
shows **Pump tank target** and **Tank reheat delta** separately from the UI goal.

Pump controls use Panasonic names: **Comfort**, **Efficiency**, **Powerful**
(Off, 30, 60 or 90 minutes) and **Quiet** (Off, Level 1, 2 or 3).
**Space heating** preserves the current Tank enable state. Off stops only space
heating. Cooling/Auto modes are left to the pump controller. **Curve shift** is
available from -5 to +5 K with confirmed water control and weather compensation.
Unavailable or unknown settings have disabled controls.

## Room target

Tap **CV** for a full-screen layout with live room temperature, room target and
all heating controls visible together, without scrolling. Room target +/- applies
and saves changes immediately. **Room target topic** selects a shared MQTT topic.
The panel receives values there and publishes local +/- edits back to that same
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

[How automatic curve shift works](curve.md)

## Powerful mode

Powerful has separate start and stop rules. They work with Auto on or off.
They require a room reading and target. Changing the room temperature alone
cannot start Powerful.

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

## When heating controls are available

Use the CV power button to turn space heating off or back on. Check the
heating state after upgrading. With Auto enabled, the master can
[restart heating when the room cools](curve.md#stops-and-restarts), including
after a manual stop.

The controller needs fresh MQTT feedback, a supported operating mode, known
power and defrost states, and no active defrost or known fault. Missing room
readings or targets suspend automatic room control. Ordinary MQTT room readings
can remain unchanged indefinitely. SwitchBot readings expire after 60 seconds.

## Hot water and tank regulation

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

## Sharing the tank target

UI tank goals are saved locally and exchanged as retained integer state on
`heisha_panel/<prefix>/tank_target`. Incoming goals never echo back. Followers
can edit the shared goal. Only the master applies automatic temperatures.
If you edit the goal offline, the panel keeps your pending change when MQTT
reconnects and publishes it as soon as the broker is ready. An older retained
message cannot replace it. Later live changes from other panels apply normally.
The saved goal survives a restart. Pending publication state lasts only until
the panel exits or restarts.

## Heat pump details

Open the list button next to Settings for **Heat pump details**. It shows reported
operating hours, heat pump starts, CV/tank backup heater hours, return temperature,
delta T, water pressure, controller sensor temperature, heating control strategy,
curve correction, and the selected power source. Scroll for additional readings.
The **Installation settings** section groups the fetched zone 1 sensor, heating
control mode and current curve correction. These update from the settings
snapshot and fresh MQTT feedback. Missing values remain unknown.

Counters are the latest totals reported by the heat pump, stored only in RAM.
The panel does not increment them, derive daily totals, save history, or log to an
SD card/database. A reported counter reset is displayed as received. Expired,
invalid or offline counters show unknown, including distinguishing a real zero
from missing data. No energy total is inferred by integrating power.

The controller sensor is labelled separately. `Z1_Temp` is not treated as a room
temperature because it can contain water temperature. Temperature sentinel values
such as 127, -128 and -78 are rejected by sensor-specific ranges. A curve correction
is shown only in weather-compensation mode and within -5 to +5 K. Direct water
temperature requests are never presented as a curve correction.

## Reading the coefficient of performance

COP uses the current operating mode's power readings. Extra-data-block power
readings take precedence once observed. Legacy readings are not mixed with them.
COP stays unknown for missing/invalid/zero input power, idle or defrost operation,
or power values carried over from a previous operating mode/valve cycle.
Unchanged power readings may be older than their counterpart, as HeishaMon
publishes on change. Each must remain within its expiry. These are current
values, not stored history or control feedback confirmation.
