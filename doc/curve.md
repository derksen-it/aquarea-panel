# Automatic curve shift

[Heisha Panel](../README.md) · [Room target](controls.md#room-target) · [Manual adjustments](#manual-adjustments)

Use **CV → Curve shift → Auto** to let room temperature guide the water
temperature your pump requests. A positive offset raises the heating curve.
A negative offset lowers it. A 1 K step changes the requested water temperature
by 1 °C for the same outdoor temperature.

## Turn on Auto

1. Open **Heat pump details → Installation settings**. Check that Zone 1
   uses water control and weather compensation. The panel leaves the
   Panasonic installer settings unchanged.
2. Select a [room sensor](setup.md#use-a-switchbot-meter-plus) and set your
   [room target](controls.md#room-target). Check that the readings are live.
3. Open **CV → Curve shift** and turn on **Auto**. The setting is shared
   across panels and defaults to Off.

The [master panel](mqtt.md#multiple-panels) adjusts heating in Heat or
Heat + Tank mode. Adjustments pause during tank heating, defrost, faults
or missing feedback. [Powerful mode](controls.md#powerful-mode) works independently.

**To keep heating off, turn Auto off before switching off CV.** With Auto
enabled, the panel can restart heating after a manual stop.

## When the offset changes

The panel moves one step at a time between −5 K and +5 K. With a target
of **19.0 °C** and the default **0.2 °C** margin, these are the usual results.

| Room temperature | What happens when heating is enabled |
| --- | --- |
| 18.8 °C rises to 18.9 °C | Heating can still increase. This rise does not trigger a decrease. |
| 18.9 °C rises to 19.0 °C | Lower the offset once by 1 K when the interval allows. |
| Steady at 19.0 °C after that step | Hold the offset. |
| Above 19.0 °C through 19.2 °C | Lower the offset by 1 K at each downward interval. |
| Above 19.2 °C | Request a heating stop without waiting for the next step. |

Below target, the normal direction is up. A rising reading can reverse the
next step only when it is **strictly above target minus 0.1 °C**. The panel
uses the full sensor reading. For example, 18.91 °C qualifies even if the
screen rounds it to 18.9 °C.

If the downward step has to wait, equal readings keep it pending. Several
rises count as one. A temperature drop, target change or interruption of
automatic control cancels the pending rise.

## Timing and warm-up

| Automatic change | Default minimum wait |
| --- | --- |
| Raise by 1 K | 15 minutes |
| Lower by 1 K | 10 minutes |
| Raise after space heating starts or the compressor restarts during heating | At least 30 minutes from the latest start |

For the first step, timing begins when the panel can control heating. After
that, count from the last automatic step sent to the pump. The **next**
direction determines the wait. Changing direction or editing the intervals
keeps the elapsed time. The panel never sends several steps to catch up.

The warm-up period blocks increases only. Each observed compressor restart
from 0 Hz starts another 30 minutes. A change between two positive speeds
does not. Both the upward interval and warm-up must finish before an increase.
A new master starts its own step interval and uses the remaining shared
warm-up time.

Use [desktop startup options](desktop.md#automatic-step-intervals) to
adjust the two regular intervals for all panels.

## Stops and restarts

With a 19.0 °C target, Auto stops heating **above 19.2 °C** and restarts
it **at or below 18.8 °C**. The [shared margin](mqtt.md#shared-settings)
sets both boundaries. In Heat + Tank, the pump switches to Tank only.
In Heat, it powers off.

After a confirmed stop, the panel remembers the offset for that room
target. Before restarting, it restores the saved offset for the **current**
target and waits for confirmation. This restore can exceed 1 K. The initial
offset is 0 K. If a switch or restore goes unconfirmed, the panel checks
the current demand again and can retry after 30 seconds.

Auto also checks whether heating should restart after a reboot, reconnect
or change of master. The same rules apply day and night.

## Manual adjustments

Turn Auto off. The last offset stays in effect. Use **−1 K** or **+1 K** to
adjust it. While the pump is responding, compare the requested value marked
`set` with the confirmed value. If you tap several times, the panel combines
the changes. After a connection loss, check the reported value before
adjusting it again.
