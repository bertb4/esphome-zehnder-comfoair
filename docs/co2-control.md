# CO2 demand control

Support for forwarding a Home Assistant CO2 concentration to the
ComfoAir Q as a digital ComfoNet CO2 accessory. The unit runs its own
proportional ventilation controller.

This is an experimental feature based on testing a Q350 Quality R1.12.0.
Only one virtual CO2 accessory (node 0x3C, zone 1) is supported. Do not use
it alongside another device using that node, or alongside older custom
CO2 emulation YAML. Other units and firmware versions are not yet verified.

## Device Builder

Add the following to the existing device configuration (retain its name,
Wi-Fi and API encryption secrets). Select the development ref explicitly.

```yaml
substitutions:
  zehnder_comfoair_ref: feature/co2-control
  zehnder_comfoair_repository: https://github.com/bertb4/esphome-zehnder-comfoair.git

packages:
  comfoair: github://bertb4/esphome-zehnder-comfoair/zehnder-comfoair-q-m5stack-atoms3.dashboard.yml@feature/co2-control
```

The dashboard package already includes CO2 control, installer settings and active error diagnostics.
Do not include either package separately in Device Builder configurations.
For local CLI builds, the packages can still be included explicitly.

Choose the appropriate board file for your hardware. Enable **CO2 Control**
explicitly after installation. Turning it off can cause a peripheral connection
error at the ventilation unit.

The native API action `co2_update` accepts the highest valid concentration
in ppm and the valid/total sensor counts. Call it when readings change and
at least once every 30 seconds; use -1 for no valid reading. Existing HA
automations calling that action remain compatible.

When one sensor is unavailable, the highest remaining valid reading is used.
When all input is unavailable or no refresh has arrived for 120 seconds, the
accessory sends a synthetic 0 ppm value while staying connected. This is
intended to remove CO2 demand, not switch ventilation off; confirm actual base
ventilation and fault behaviour on your unit. The generic blueprint checks the age of each individual source sensor to
exclude stale numeric readings; custom automations must implement the same
check themselves.

The default intervals are 2 s heartbeat, 15 s concentration and 30 s
feedback (two PDO requests). Registration occurs when control starts or the unit recovers from a detected interruption.
The CO2 client waits for the Q350 heartbeat (node 0x01). If no heartbeat is
received for eight seconds, CO2 transmissions are suspended. When the
heartbeat returns, the client registers twice and sends the newest valid
CO2 reading (or 0 ppm). An observed device-state transition out of
initialization (PDO 16) also restarts registration. Normal heartbeats and
repeated normal device-state reports do not trigger registration. This is
protocol-level recovery; physical bus-off recovery is not guaranteed.
The CO2 measurement path never writes RMI properties.

## Home Assistant blueprint

Import [the generic blueprint](https://github.com/bertb4/esphome-zehnder-comfoair/blob/feature/co2-control/blueprints/automation/co2_control.yaml).
Select all CO2 sensors, choose the maximum sensor age (10 minutes by default,
1–120 minutes configurable), and enter the ESPHome action ID from Developer Tools >
Actions (the full name ends in `_co2_update`). The original automation
remains compatible; use only one automation per ventilation unit. Import or
update the blueprint in Home Assistant to enable the stale-sensor check.
It checks Home Assistant's last_reported timestamp (last_updated if unavailable),
so repeated identical measurements are accepted when HA receives a new report.
The periodic 30-second trigger also checks age when nothing changes.
This cannot identify an integration which keeps re-reporting a cached value;
select actual CO2 sensor entities and choose an age exceeding their normal report interval.

## Installer settings

The dashboard package exposes controls to read and change the zone 1
CO2 setpoint and the four commissioned airflow presets (Away, Low, Medium
and High, in m³/h). The values displayed are read from the unit rather than
restored guesses. On boot and every five minutes this package reads the five
properties; the refresh button also performs reads only.

Every explicit number change reads the current value (all four presets for
an airflow change), checks ordering and the device-reported range, skips
unchanged values, attempts a single write, then reads back to verify.
There is no write cooldown, automatic retry, queue or periodic write.
A request made while another request is active is rejected; try again once
the operation finishes. Avoid frequent automations on these permanent
settings. Sensor updates are separate and do not write permanent settings.

CO2 target input is limited to 800–1200 ppm; airflow inputs to 1–600 m³/h
and the actual unit-reported bounds. These are conservative software input
limits, not recommendations for commissioning. Preserve the designed minimum
ventilation and have a qualified installer review changes. This feature is
experimental until verified on the actual unit. The RMI client uses node
0x3D; do not use it alongside another client with that node ID.
The public reverse-engineered [RMI protocol](https://github.com/michaelarnauts/aiocomfoconnect/blob/master/docs/PROTOCOL-RMI.md)
documents the property interface; the [ComfoAir Q protocol reference](https://github.com/blade-running-man/zehnder-comfoair-q-firmware/blob/main/docs/reference/comfoair-pdo-rmi.md)
describes the airflow properties and range request format.

## Active errors

The dashboard includes a read-only active diagnostic list. It sends
`GETACTIVEERRORS (80 03 01)` once per minute, after reading the firmware
version on the first successful query. The response is assembled from five
CAN fragments into a 32-byte payload. The bitfield interpretation is inferred
from the published ComfoConnect alarm protocol and must be confirmed on the
physical unit with an actual active error. Unknown codes remain numeric.

Home Assistant exposes Error Active, Active Error Count, Active Error Codes,
Active Errors, Refresh Active Errors, and optional Active Error Flags (raw
hexadecimal data, disabled by default). These report both warnings and faults,
not only critical errors. If the read fails or expires, the states are unknown;
a complete zero bitfield alone is interpreted as no active errors. Text states
are shortened when necessary; count and raw flags are complete.

The error reader shares the RMI client with installer properties so only one
request is outstanding. A periodic poll during another operation is skipped.
No error reset, configuration write or historical log read is performed.
The version-specific error table and payload structure are described in the
[public RMI reference](https://github.com/michaelarnauts/aiocomfoconnect/blob/master/docs/PROTOCOL-RMI.md)
and [CAN protocol notes](https://github.com/blade-running-man/zehnder-comfoair-q-firmware/blob/main/docs/reference/comfoair-pdo-rmi.md).

## Tests

```sh
g++ -std=c++17 -Wall -Wextra -pedantic tests/co2_control_test.cpp -o /tmp/co2_control_test
/tmp/co2_control_test
g++ -std=c++17 -Wall -Wextra -pedantic tests/installer_settings_test.cpp -o /tmp/installer_settings_test
/tmp/installer_settings_test
g++ -std=c++17 -Wall -Wextra -pedantic tests/active_errors_test.cpp -o /tmp/active_errors_test
/tmp/active_errors_test
```

The standalone test covers the scheduler, fallback, partial sensor failure,
restart, heartbeat outage recovery, initialization transitions and wraparound. It is not a full ESPHome build or
physical CAN test.

The firmware test configuration is `tests/firmware/co2_control.yml`. It includes both optional packages. Compile it before deploying.
