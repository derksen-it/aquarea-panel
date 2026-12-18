# Heating, hot water and pump readings

[Heisha Panel](../README.md) · [Check connections](setup.md#check-the-connection) · [Automatic curve shift](curve.md)

Tap **CV** for space heating or **TANK** for domestic hot water (DHW).
Tap the list icon next to **Settings** for [Heat pump details](#heat-pump-details).

## Turn heating or hot water on and off

Use the round power buttons on the home screen. Orange means space heating
is enabled and blue means hot water is enabled. The buttons show the state
confirmed by the pump. Allow time for feedback after a change.

- Turning off **CV** leaves the tank setting alone. If you want heating to
  stay off, **turn off Curve shift → Auto first**. Otherwise the panel can
  restart heating when the room cools.
- Turning off **TANK** preserves space heating or cooling. With both
  functions off, the pump powers down.
- If you have several panels, switch CV on the [master panel](mqtt.md#multiple-panels).
  Look for orange settings and details icons. You can switch TANK on any panel.

A dimmed button means the control is unavailable. Check the connection
indicators, the pump's operating mode, defrost status and any reported
fault. Use the Panasonic controller for cooling and automatic mode selection.

## Room target

1. [Select a room sensor](setup.md#use-a-switchbot-meter-plus) or
   [connect an MQTT sensor](setup.md#use-an-mqtt-room-sensor-or-target).
2. Open **CV** and use **−** or **+** to choose the temperature you want.
   The panel saves each change immediately.
3. For automatic heating adjustments, open **Curve shift** and
   [enable Auto](curve.md). You need Zone 1 water control with weather
   compensation for this feature.

The room target is shared across panels. If you select a **Room target topic**,
changes on the panel also go to that topic, and your home automation system
can set the target there. After a restart, the panel remembers the target and
waits for a room reading before controlling heating.

If you see **Panasonic room target**, the heat pump is using its internal
thermostat. That reading is read-only. Changing the panel target leaves the
Panasonic thermostat setting unchanged.

## Powerful mode

Open **CV → Powerful** to choose Off, 30, 60 or 90 minutes. To reduce noise,
use **Quiet** and select Off or level 1, 2 or 3.

In **Settings**, two switches control Powerful independently of Curve shift
Auto. Both start enabled. Turning either switch off preserves its threshold
and leaves manual control available.

| Setting | When it acts | Default |
| --- | --- | --- |
| **Powerful (90 min)** | When you change the target and the new target exceeds the room reading by more than the chosen difference | 1 °C |
| **Powerful off** | When the room reaches the target minus the chosen difference | 0.5 °C |

For example, at 19 °C, setting a target of 20 °C leaves Powerful off.
Setting 20.5 °C starts a 90-minute run. With that target, Powerful stops
when the room reaches 20 °C. A fall in room temperature alone cannot start it.

Adjust the start difference in 0.5 °C steps and the stop difference in
0.1 °C steps. Both range from 0 to 30 °C. Set the stop difference to 0 °C
to wait until the room reaches the target.

In Heat and Heat + Tank, automatic stop also applies to manual runs, including
those started on the Panasonic controller. Stop takes priority when the rules
overlap. If space heating must also stop, the panel first requests Powerful
Off, waits up to 15 seconds for confirmation and checks the room again.

## Hot water and tank regulation

Open **TANK** and adjust the target with **−** or **+**. The default is
55 °C. Choose 40–75 °C in 1 °C steps. All panels share this target, even
when the pump is temporarily using a different one.

### Prevent unnecessary tank heating

This option is off by default. Turn it on in **TANK** to let the panel lower
the pump's target between heating cycles. Check **Heat pump details → Tank
reheat delta** to see how far the water can cool before reheating.

For a **55 °C** target and a reheat delta of **−8 K**, expect this sequence.

| Tank condition | What the panel requests |
| --- | --- |
| Between heating cycles | A resting target of 47 °C |
| Water reaches 47 °C or lower | A heating target of 55 °C |
| Water reaches 55 °C while the tank is still heating | Keep 55 °C until heating ends |
| Water is at least 55 °C and tank heating has stopped | Return to 47 °C |

If you see **Waiting for tank heating to stop**, the panel is waiting for
the compressor to stop or the valve to return to space heating. If the
water cools below the target in the meantime, the panel waits for both
conditions again. Requests stay within 40–75 °C even when the calculated
threshold falls outside that range.

Turning the option off restores your chosen target when DHW is enabled and
conditions allow. The panel never turns DHW on for you. Automatic changes
pause during defrost, a fault, missing feedback or loss of the master.

## Heat pump details

Scroll through the readings to check flow and return temperatures, water
pressure, the pump's tank target, operating hours and compressor starts.
Under **Installation settings**, check the Zone 1 sensor, heating control
mode and reported curve correction.

| Question | What to check |
| --- | --- |
| Why is the room reading missing? | Select an external room sensor. The controller's Zone 1 reading can represent water temperature. |
| Why is the COP blank? | The coefficient of performance needs valid input and output power for the same operating mode. It is unavailable at idle, during defrost or when input power is zero. |
| Why does a counter look different after a reset? | The panel shows the pump's own totals, including resets. It keeps no daily history. |
| Why is a value unknown? | Check [both connections](setup.md#check-the-connection). Missing or expired data can leave a reading blank. |
