#!/usr/bin/env python3
"""Generate the six composite backdrops of _composites.py, each as a document with marks and an esp32c3 twin. @req UI-131

`composites.lumi.json` is the thermostat, the page's main document; every other composite is `composites-<name>`, and
`composites-<name>-c3` is the same scene without the fill kernel's marks (the esp32c3 draws ramps only). One state
file holds every composite's keys (each document reads its own), and `composites-b.state.json` the second reading of
each: the call flips, the music stops, the door unlocks, the cycle spins, the battery runs down, the sky clears.
`--check` also holds each document to the composite rules: tokens only, one cache box, no text on a mark or a ramp,
the twin free of marks, and the esp32c3's manifest accepting the twin and refusing the document.
"""
import json
import pathlib
import re
import subprocess
import sys
import tempfile

sys.path.append(str(pathlib.Path(__file__).absolute().parent.parent))
import _common  # noqa: E402
import _composites  # noqa: E402
from _values import Pick  # noqa: E402

ROOT = pathlib.Path(__file__).absolute().parents[3]

STATE = {
    "hvac": 1, "setpoint": 22.0, "caption": "Heating to", "now_text": "now 19.8°", "mode_text": "Heat, auto",
    "playing": 1, "title": "Blue in Green", "artist": "Miles Davis",
    "lock": 0, "door": "Front door", "lock_text": "Locked", "lock_icon": "mdi:lock", "battery_text": "Battery 86 %",
    "phase": 2, "progress": 62, "program": "Cottons 40°", "phase_text": "Rinse", "remaining_text": "0:38",
    "soc": 82, "soc_text": "82%", "solar_text": "3.2 kW", "hour": 2, "p0": 12, "p1": 38, "p2": 70, "p3": 88, "p4": 74,
    "p5": 40,
    "sky": 2, "sky_icon": "mdi:weather-rainy", "temp_text": "14°", "sky_text": "Light rain", "range_text": "H 16°  L 9°",
    "h0_hour": "14h", "h0_temp": "14°", "h1_hour": "15h", "h1_temp": "13°", "h2_hour": "16h", "h2_temp": "13°",
}
STATE_SECOND = {
    **STATE,
    "hvac": -1, "setpoint": 24.0, "caption": "Cooling to", "now_text": "now 26.1°", "mode_text": "Cool, auto",
    "playing": 0,
    "lock": 1, "lock_text": "Unlocked", "lock_icon": "mdi:lock-open-variant",
    "phase": 3, "progress": 88, "phase_text": "Spin", "remaining_text": "0:09",
    "soc": 12, "soc_text": "12%", "solar_text": "0.4 kW", "hour": 4, "p0": 5, "p1": 12, "p2": 30, "p3": 55, "p4": 34,
    "p5": 10,
    "sky": 0, "sky_icon": "mdi:weather-sunny", "temp_text": "21°", "sky_text": "Clear", "range_text": "H 23°  L 12°",
    "h0_temp": "21°", "h1_temp": "22°", "h2_temp": "22°",
}

BUILDERS = {"thermostat": _composites.thermostat, "media": _composites.media, "lock": _composites.lock,
            "washer": _composites.washer, "power": _composites.power, "weather": _composites.weather}


def build(name, marks):
    doc = _common.tidy(BUILDERS[name](marks))
    doc["id"] = f"composite_{name}" + ("" if marks else "_c3")
    return doc


def docs():
    """`{suffix: build}` for every document but the main one."""
    out = {}
    for name in BUILDERS:
        if name != "thermostat":
            out[name] = lambda name=name: build(name, True)
        out[f"{name}-c3"] = lambda name=name: build(name, False)
    return out


def file_name(name, twin=False):
    return "composites.lumi.json" if name == "thermostat" and not twin else f"composites-{name}{'-c3' if twin else ''}.lumi.json"


# ------------------------------------------------------------------------------------------------ the rules

HEX = re.compile(r'"#[0-9a-fA-F]{3,8}"')
MARK_KEYS = _composites.MARK_KEYS


def _walk(node, ancestors=()):
    yield node, ancestors
    for child in node.get("children", []):
        yield from _walk(child, (*ancestors, node))


def _named(node):
    """The class names a node's `class` can name, a condition's branches included."""
    found = []

    def look(reference):
        if isinstance(reference, Pick):
            look(reference.then)
            look(reference.other)
        elif isinstance(reference, str):
            found.append(reference)
        elif isinstance(reference, list):
            for item in reference:
                look(item)
    look(node.get("class"))
    return found


def _bodies(doc, node):
    """The style bodies that can paint `node`: its classes' and its own."""
    classes = doc.get("classes", {})
    return [classes[name] for name in _named(node) if name in classes] + [node.get("style", {})]


def _textured(body):
    return any(key in body for key in (*MARK_KEYS, "gradient-to", "gradient-via"))


def breach(doc):
    """What a document's text, colours or cache break, or None: the rules `--check` holds every document to."""
    if HEX.search(json.dumps(doc)):
        return "a hex colour; name a theme token"
    if json.dumps(doc).count('"cache": true') != 1:
        return "the ground belongs under exactly one cache box"
    for node, ancestors in _walk(doc["root"]):
        if node.get("type") != "label":
            continue
        # a label sits on the ground or on a flat chip or key; never on a mark, a halo or a wash
        for holder in reversed(ancestors):
            bodies = _bodies(doc, holder)
            if any("background-color" in body for body in bodies):
                keyed = "on" in holder   # a key: its platter is a ramp under its label by design
                if any(_textured(body) for body in bodies) and not keyed:
                    return f"text {node['text']!r} sits on a textured {holder.get('id') or holder['type']}"
                break
    return None


def check_rules():
    """The composite rules, held on every document; exits with the first breach."""
    for name in BUILDERS:
        full = json.loads(json.dumps(build(name, True)))
        twin = json.loads(json.dumps(build(name, False)))
        for label, doc in (("document", full), ("twin", twin)):
            if breach(doc):
                sys.exit(f"{name} {label}: {breach(doc)}")
        if any(key in json.dumps(twin) for key in MARK_KEYS):
            sys.exit(f"{name} twin: the esp32c3 draws no mark, yet the twin names one")
        if not any(key in json.dumps(full) for key in MARK_KEYS):
            sys.exit(f"{name} document: no mark; a composite earns its layers with one")
    notes = (pathlib.Path(__file__).absolute().parent / "NOTES.md").read_text()
    for name in BUILDERS:
        if f"| `{name}` |" not in notes:
            sys.exit(f"{name}: no `{name}` row in NOTES.md")
    refuses_marks()


def selftest():
    """The rules can fail: a hex colour, a second cache and text on a mark each breach a thermostat that is clean."""
    clean = json.loads(json.dumps(build("thermostat", True)))
    assert breach(clean) is None, breach(clean)
    hexed = json.loads(json.dumps(clean))
    hexed["root"]["children"][0]["style"]["background-color"] = "#101010"
    doubled = json.loads(json.dumps(clean))
    doubled["root"]["children"].append({"type": "box", "cache": True})
    marked = json.loads(json.dumps(clean))
    for node, _ in _walk(marked["root"]):
        if node.get("id") == "reading":
            node["style"]["fill-pattern"] = "dots"
    for label, doc in (("hex colour", hexed), ("second cache", doubled), ("text on a mark", marked)):
        assert breach(doc), f"selftest: the rules let a {label} through"
    print("selftest: a hex colour, a second cache and text on a mark each breach the rules")


def refuses_marks():
    """The esp32c3's manifest (no `fill-pattern`) refuses each document and accepts its twin: the twin is what it gets."""
    manifest = json.loads((ROOT / "lumilang" / "manifest.example.json").read_text())
    manifest["features"] = [feature for feature in manifest["features"] if feature != "fill_pattern"]
    here = pathlib.Path(__file__).absolute().parent
    with tempfile.NamedTemporaryFile("w", suffix=".json") as handle:
        json.dump(manifest, handle)
        handle.flush()
        for name in BUILDERS:
            for twin in (False, True):
                result = subprocess.run(
                    ["node", "--no-warnings", str(ROOT / "node_modules" / ".bin" / "lumilangcheck"),
                     str(here / file_name(name, twin)), "--manifest", handle.name], capture_output=True, text=True)
                if twin and result.returncode != 0:
                    sys.exit(f"{name} twin: refused by the esp32c3's manifest:\n{result.stdout}")
                if not twin and result.returncode == 0:
                    sys.exit(f"{name} document: the esp32c3's manifest accepts a mark it cannot draw")


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        selftest()
        sys.exit(0)
    if "--check" in sys.argv:
        check_rules()
    sys.exit(_common.main(__file__, lambda: build("thermostat", True), STATE, docs=docs(),
                          extra={"composites-b.state.json": STATE_SECOND}))
