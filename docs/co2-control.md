# CO2 demand control

Optional support for forwarding a Home Assistant CO2 concentration to the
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
  comfoair:
    url: ${zehnder_comfoair_repository}
    ref: ${zehnder_comfoair_ref}
    files:
      - zehnder-comfoair-q-m5stack-atoms3.dashboard.yml
      - packages/co2.yml
```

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
ventilation and fault behaviour on your unit. A stale but numerically valid HA
sensor state is not detected by the refresh timeout.

The default intervals are 2 s heartbeat, 15 s concentration and 30 s
feedback (two PDO requests). Registration only occurs when control starts.
No RMI property writes are made by this feature; CO2 setpoint configuration
and installer airflow presets are separate follow-up work.

## Tests

```sh
g++ -std=c++17 -Wall -Wextra -pedantic tests/co2_control_test.cpp -o /tmp/co2_control_test
/tmp/co2_control_test
```

The standalone test covers the scheduler, fallback, partial sensor failure,
manual source, restart and wraparound. It is not a full ESPHome build or
physical CAN test.
