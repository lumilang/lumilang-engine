#!/usr/bin/env python3
# @req UI-132
"""A label's text can be a list of parts, joined on the device.

    python3 lumilang/test_text_list.py [--write]

JOINED: each case's label reads the text it should (a count, a time from minutes, a step, digits, a string,
a missing key, a cut), and its render matches the committed golden (`fixtures/text_list.golden.json`, `--write`
regenerates it). SAME: a list and the string it joins draw identical pixels as a label, as a record in a
shapes group and in a row of plain texts, in colour and as 1-bit pixels; DIFFERENT shows the comparison can fail.
PATCHED: a second state changes the text with the screen built once. Needs `python3 lumilang/render_harness/build.py`.
"""
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
GOLDEN = HERE / "fixtures" / "text_list.golden.json"
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402

FAILS = []
CLOCK = [{"expr": "floor(t / 60)", "digits": 2}, ":", {"expr": "wrap(t, 60)", "digits": 2}]
CASES = {
    "count": (["home ", {"$": "home"}, " of ", {"$": "people"}, " home"], {"home": 2, "people": 4}, "home 2 of 4 home"),
    "clock": (CLOCK, {"t": 425}, "07:05"),
    "clock_midnight": (CLOCK, {"t": 0}, "00:00"),
    "clock_wide": (CLOCK, {"t": 1439}, "23:59"),
    "clock_negative": (CLOCK, {"t": -1}, "-01:59"),
    "unit": ([{"$": "kg"}, " kg"], {"kg": 12}, "12 kg"),
    "step": (["Temp ", {"$": "temp", "step": 0.1}, " °C"], {"temp": 21}, "Temp 21.0 °C"),
    "step_even": ([{"$": "temp", "step": 0.1}], {"temp": 7.25}, "7.2"),
    "step_expr": ([{"expr": "w / 1000", "step": 0.01}, " kW"], {"w": 1234}, "1.23 kW"),
    "digits_negative": ([{"$": "n", "digits": 3}], {"n": -7}, "-007"),
    "digits_wider": ([{"$": "n", "digits": 2}], {"n": 123}, "123"),
    "digits_step": ([{"$": "n", "step": 0.5, "digits": 2}], {"n": 7}, "07.0"),
    "string": (["Hi ", {"$": "who"}, "!"], {"who": "Küche"}, "Hi Küche!"),
    "string_digits": ([{"$": "who", "digits": 4}], {"who": "ab"}, "ab"),
    "missing": (["a", {"$": "gone"}, "b", {"expr": "gone + 1"}, "c"], {}, "abc"),
    "escape": (["tab\t", {"$": "n"}], {"n": 1}, "tab\t1"),
    "cut_whole_characters": ([{"$": "long"}], {"long": "é" * 100}, "é" * 64),
    "cut_after_literal": (["x" * 20, {"$": "long"}], {"long": "é" * 100}, "x" * 20 + "é" * 54),
    "left_out_when_longer_than_the_room": (["x", {"$": "long"}, "y"], {"long": "é" * 150}, "xy"),
    "ninth_part_dropped": ([str(digit) for digit in range(9)], {}, "01234567"),
}
SIZE = {"w": 320, "h": 240}


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def render(folder, name, doc, states, display="colour", extra=()):
    src, png, dump, state = (Path(folder) / f"{name}.{extension}" for extension in ("lumilang.json", "png", "dump.json", "state.json"))
    src.write_text(json.dumps(doc))
    state.write_text(json.dumps(states))
    done = subprocess.run([str(BIN), "--doc", str(src), "--size", "320x240", "--dpi", "150", "--display", display, "--state", str(state),
                           "--tick", "1000", "--out", str(png), "--dump", str(dump), "--builds", *extra], capture_output=True, text=True)
    if done.returncode:
        fail(f"{name}: the renderer refused it: {done.stderr[-300:]}")
        return None, [], 0
    builds = next((int(line.split()[1]) for line in done.stderr.splitlines() if line.startswith("@@BUILDS")), -1)
    pixels = hashlib.sha256(b"".join(bytes(row) for row in read_png(png)[2])).hexdigest()[:16]
    return pixels, json.loads(dump.read_text())["nodes"], builds


def label_doc(text):
    return {"lumilang": 1, "id": "concat", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "4mm",
            "children": [{"type": "label", "id": "x", "text": text}]}}


def group_doc(text):
    return {"lumilang": 1, "id": "concat", "root": {"type": "col", "width": "fill", "height": "fill", "children": [
        {"type": "shapes", "id": "g", "width": "fill", "height": "30mm", "children": [{"type": "label", "at": [50, 50], "text": text}]}]}}


def run_doc(text):
    return {"lumilang": 1, "id": "concat", "root": {"type": "row", "id": "r", "children": [
        {"type": "label", "id": "x", "text": text}, {"type": "label", "id": "y", "text": " and more"}]}}


def text_of(nodes, name="x"):
    return next((node.get("text") for node in nodes if node.get("name") == name), None)


def main():
    write = "--write" in sys.argv
    golden = {}
    with tempfile.TemporaryDirectory() as folder:
        for name, (parts, state, want) in CASES.items():
            pixels, nodes, builds = render(folder, name, label_doc(parts), state)
            shown = text_of(nodes)
            if shown != want:
                fail(f"{name}: reads {shown!r}, want {want!r}")
            golden[name] = {"text": want, "pixels": pixels}
            for kind, make in (("group", group_doc), ("run", run_doc)):
                twin, _, _ = render(folder, f"{name}_{kind}", make(parts), state)
                plain, _, _ = render(folder, f"{name}_{kind}_plain", make(want), {})
                if twin != plain:
                    fail(f"{name}: as a {kind} it draws {twin}, its string draws {plain}")
            if name in ("count", "clock", "step"):
                mono, _, _ = render(folder, f"{name}_mono", label_doc(parts), state, "mono")
                plain, _, _ = render(folder, f"{name}_mono_plain", label_doc(want), {}, "mono")
                if mono != plain:
                    fail(f"{name}: in 1-bit pixels it draws {mono}, its string draws {plain}")
            plain, _, _ = render(folder, f"{name}_plain", label_doc(want), {})
            if plain != pixels:
                fail(f"{name}: draws {pixels}, the string it joins draws {plain}")
        # DIFFERENT: the comparison above can fail.
        first, _, _ = render(folder, "diff_first", label_doc(CASES["clock"][0]), {"t": 425})
        second, _, _ = render(folder, "diff_second", label_doc("07:06"), {})
        if first == second:
            fail("DIFFERENT: 07:05 and 07:06 drew the same pixels, so SAME proves nothing")
        # PATCHED: a second state moves the text and builds nothing.
        pixels, nodes, builds = render(folder, "patched", label_doc(CASES["clock"][0]), [{"t": 425}, {"t": 65}], extra=("--step-ms", "100"))
        if text_of(nodes) != "01:05" or builds != 1:
            fail(f"PATCHED: reads {text_of(nodes)!r} after {builds} build(s), want '01:05' after 1")
    if write:
        GOLDEN.write_text(json.dumps(golden, indent=1, ensure_ascii=False) + "\n")
        print(f"wrote {GOLDEN.name}")
    elif json.loads(GOLDEN.read_text()) != golden:
        fail(f"the renders differ from {GOLDEN.name}; --write regenerates it if the change was meant")
    print(f"test_text_list: {len(CASES)} case(s), {len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
