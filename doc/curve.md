# Automatic curve shift

[Heisha Panel](../README.md)

**CV → Curve shift → Auto** adjusts the heating curve using room temperature.
Auto defaults to Off and is shared across panels. The master adjusts the heating curve while the pump
is heating the house or waiting for the compressor to start in Heat or
Heat + Tank mode. Corrections pause during tank heating and defrost.

Before enabling Auto, [select a room sensor](setup.md#use-a-switchbot-meter-plus)
and [set the room target](controls.md#room-target). The installation must use
Zone 1 water control with weather compensation. The panel leaves the Panasonic
installer settings unchanged. [Powerful mode](controls.md#powerful-mode)
has separate rules.

[Timing](#timing-and-warm-up) · [Offset rules](#when-the-offset-changes) ·
[Stops and restarts](#stops-and-restarts) · [Manual adjustments](#manual-adjustments)

## Timing and warm-up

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

To change the two step intervals, use the [desktop arguments](desktop.md#automatic-step-intervals).
The [shared settings](mqtt.md#shared-settings) apply to all connected panels.

The master shares the end of this wait as a retained UTC timestamp in
milliseconds on `heisha_panel/<prefix>/cv_warmup_until`. A new master
uses the remaining time. The master clears the topic when heating stops
or the wait ends. A panel that starts with heating already on and no shared
deadline follows the configured wait for each direction. Sharing requires a
synchronized clock. A locally observed start always starts the timer,
even while the clock is synchronizing.

## When the offset changes

While space heating is enabled, the master uses the following rules.

| Room temperature | Automatic action |
| --- | --- |
| Rising to target or less than 0.1 °C below it | Decrease once toward −5 K |
| Below target with no pending rise | Increase toward +5 K after the 30-minute wait |
| At target with no pending rise | Hold the current shift |
| Above target by up to and including the margin | Decrease toward −5 K |
| Above target by more than the margin | Stop space heating without waiting for the next step |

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

## Stops and restarts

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
shift for the **current** target. This adjustment can exceed 1 K.

If a switch or restore request goes unconfirmed, the master checks demand
and the reported pump state again. It can repeat the same request after
30 seconds. Only fresh feedback confirms a change. The master verifies the
current shift before enabling heating. After a CV restart, decreases can
resume after the configured downward interval. Increases require both the
upward interval and 30 minutes since the latest CV or compressor start. Each step uses the last reported correction.

## Learned flow minimum

**Learned flow minimum** in **Heat pump details → Water temperatures** shows
the saved value or `--` if none exists. Desktop, Android, P4 and S3 still
synchronize this value. Learning and applying the minimum are temporarily
disabled on all four platforms, including when heating restarts.

## Manual adjustments

Turn Auto off to use **−1 K** and **+1 K** again. The last offset is kept.
Manual adjustment stays available during pending requests, within the -5 to +5 K
bounds. Rapid clicks accumulate from the last chosen value. The first change is
sent immediately. Further edits are combined and the final value is sent after
400 ms without another click. A newer final curve request replaces an older
curve request awaiting feedback. Edits during other commands wait for their
completion. The display shows received correction and `set` correction separately
until the final value is confirmed. Connection loss cancels buffered edits.
