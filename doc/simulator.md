# Try Heisha Panel without a heat pump

[Heisha Panel](../README.md) · [Build the desktop app](desktop.md#build-the-app) · [Explore the controls](controls.md)

Use two terminals in the project directory. The simulator sends sample
readings every five seconds. It cannot confirm commands, so changing a
control will not change the simulated pump.

**Keep simulated readings separate from your heating system.** The steps
below use a temporary desktop configuration and the prefix `test_heat_pump`.
Use a computer where port 1884 is free. Leave any broker your heating
system depends on running.

## 1. Open a test panel

After [building the desktop app](desktop.md#build-the-app), run this command
in the first terminal. Leave the window open.

```bash
HEISHA_SETTINGS_FILE="$(mktemp -d)/settings.conf" \
  ./build/desktop/heisha_panel_desktop --prefix test_heat_pump --stale-seconds 30
```

Check that the broker started on port 1884. If the terminal reports that
the port is in use, stop here and choose another computer for the demo.

## 2. Start the simulated pump

In the second terminal, create a Python environment and install the MQTT client.

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r scripts/requirements.txt
```

Start a heating cycle.

```bash
python scripts/heishamon_simulator.py 127.0.0.1 --port 1884 --prefix test_heat_pump
```

Look for **MQTT connected** and open **CV**. Watch the water temperature,
flow and compressor frequency change. **HeishaMon connected** stays off
because the simulator only sends MQTT messages.

## 3. Try hot water or standby

Press **Ctrl+C** in the second terminal. Repeat the command with one of
these options at the end.

| Option | What to expect |
| --- | --- |
| `--mode dhw` | The pump heats the hot water tank. |
| `--mode standby` | The pump is idle. |
| `--interval 2 --count 10` | Ten updates, two seconds apart. |
| `--once` | One update followed immediately by Offline. |

The broker retains readings. When the simulator exits normally it sends
`Offline`, so readings disappear. If the broker disconnects, the simulator
keeps retrying until you press **Ctrl+C**. Close the test panel when done.

## Inspect the messages without connecting

Run this from the project directory with Python 3, even without the MQTT client.

```bash
python3 scripts/heishamon_simulator.py --prefix test_heat_pump --dry-run
```

The output follows the [HeishaMon topic list](https://github.com/Egyras/HeishaMon/blob/master/MQTT-Topics.md).
The panel calculates COP from power readings in watts.
