"""Render the production blueprint template with representative HA state objects."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
from types import SimpleNamespace
import ast
import jinja2
import yaml

class BlueprintLoader(yaml.SafeLoader):
    pass

BlueprintLoader.add_constructor("!input", lambda loader, node: loader.construct_scalar(node))
blueprint = yaml.load(
    (Path(__file__).resolve().parents[1] / "blueprints/automation/co2_control.yaml").read_text(),
    Loader=BlueprintLoader,
)
now = datetime(2026, 12, 21, 12, tzinfo=timezone.utc)

def as_timestamp(value, default=None):
    return value.timestamp() if isinstance(value, datetime) else default

environment = jinja2.Environment(undefined=jinja2.StrictUndefined)
environment.globals.update(as_timestamp=as_timestamp, now=lambda: now)
template = environment.from_string(blueprint["variables"]["readings"])

def sensor(value, age, unit="ppm", changed_age=None, uses_last_reported=True):
    state = SimpleNamespace(
        state=str(value),
        attributes={"unit_of_measurement": unit},
        last_updated=now - timedelta(seconds=age if changed_age is None else changed_age),
    )
    if uses_last_reported:
        state.last_reported = now - timedelta(seconds=age)
    return state

def readings(states, maximum=10, selected=None):
    return ast.literal_eval(template.render(
        states=states,
        selected_co2=list(states) if selected is None else selected,
        max_age_minutes=maximum,
    ).strip())

# A new report with unchanged ppm is valid; a stale high reading is ignored.
assert readings({"fresh": sensor(800, 20, changed_age=800), "stale": sensor(1600, 601)}) == [800.0]
assert readings({"stale": sensor(1500, 600), "offline": sensor("unavailable", 1)}) == []
assert readings({"fresh": sensor(1100, 1), "fresh2": sensor(900, 2)}) == [1100.0, 900.0]
assert readings({"missing": None, "invalid": sensor("unknown", 1), "wrong_unit": sensor(800, 1, "%")}) == []
assert readings({"legacy": sensor(950, 30, uses_last_reported=False)}) == [950.0]
assert readings({"future": sensor(950, -10)}) == []
assert readings({"fresh": sensor(950, 121)}, maximum=2) == []
assert readings({"fresh": sensor(950, 119)}, maximum=2) == [950.0]
assert readings({}, selected=["nonexistent"]) == []
# Render exactly the existing API payload with all sensors invalid.
data = blueprint["actions"][0]["data"]
for field, expected in {"ppm": "-1", "valid_sensors": "0", "total_sensors": "2"}.items():
    assert environment.from_string(data[field]).render(readings=[], selected_co2=["a", "b"]) == expected
print("CO2 blueprint tests passed")
