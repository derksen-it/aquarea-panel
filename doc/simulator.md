# Simulate HeishaMon readings

[Heisha Panel](../README.md)

Use a separate test broker or topic prefix if a heat pump is already connected.
Simulated readings can otherwise replace real measurements. You can
[build the desktop app](desktop.md) and try the interface without a panel
or heat pump.

## Start the simulator

Start the desktop application or use a panel running the broker, then open a
second terminal in the project directory. Install the simulator dependency once.

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r scripts/requirements.txt
```

Publish a CV heating simulation to the local desktop broker.

```bash
python scripts/heishamon_simulator.py 127.0.0.1 --port 1884
```

Replace `127.0.0.1` with a panel or another MQTT server's address as needed. The
script defaults to plain TCP port 1883 for firmware. Use `--port 1884` for
the desktop app. It uses no authentication and publishes every five
seconds until Ctrl+C. Temperatures, water flow, and compressor frequency vary
slowly. Sensor values are retained. Availability uses `LWT` with `Online` and
`Offline`, including a Last Will for an interrupted connection.

## Try other operating modes

```bash
python scripts/heishamon_simulator.py 192.168.1.50 --mode dhw
python scripts/heishamon_simulator.py --mode standby --once
python scripts/heishamon_simulator.py --interval 2 --count 10
python scripts/heishamon_simulator.py --prefix test_heat_pump --port 1884
python scripts/heishamon_simulator.py --dry-run
```

`--dry-run` prints one snapshot without connecting or requiring Paho MQTT.
`--once` sends one snapshot, marks the simulator Offline, and exits. Continuous
runs and finite `--count` runs also mark it Offline when they stop normally.

If the broker is unavailable, rejects the connection, or disconnects, the script
keeps retrying with a 1–30 second backoff until Ctrl+C. Publishing resumes after
reconnection. Interrupted updates are retried and do not consume `--count`. `--once` also waits for a successful update rather than exiting after a connection
failure.

## What the simulator publishes

The simulator follows the [official HeishaMon topics](https://github.com/Egyras/HeishaMon/blob/master/MQTT-Topics.md)
under the default prefix `panasonic_heat_pump`. It models one zone with weather
compensation, water temperature control, and a DHW tank. Power readings use the
legacy `main/Heat_Power_*` and `main/DHW_Power_*` topics in watts. Other
Aquarea models may use different topics. COP is derived from power values rather than
published as an invented sensor topic. The script sends sensor data only, with
no commands or command handling.

The panel updates while the simulator is running. Readings become unknown when the
simulator publishes Offline on exit, or when readings expire.
