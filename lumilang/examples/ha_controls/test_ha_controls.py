#!/usr/bin/env python3
"""Every control of ha_controls ends where the state says: after a touch the glass equals the picture of that state.

    python3 lumilang/examples/ha_controls/test_ha_controls.py [--binary PATH]

@req UI-58
"""
import argparse
import json
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import dial  # noqa: E402

BINARY = HERE.parents[1] / "render_harness" / "build" / "render_harness"
STATE = json.loads((HERE / "ha_controls.state.json").read_text())
REST = "wait 1000"
LEFTOVERS = re.compile(r"@@LEFTOVERS (\S+) (\d+) ")


def tap(x, y):
    return [f"down {x}:{y}", "wait 96", f"up {x}:{y}", REST]


def drag(start, end, y):
    path = [f"move {start + (end - start) * step // 8}:{y}" for step in range(1, 9)]
    return [f"down {start}:{y}", *(verb for move in path for verb in ("wait 16", move)), "wait 16", f"up {end}:{y}", REST]


def on_band(angle, radius=dial.BAND):
    """The pixel of the round panel at an angle, in degrees clockwise from three o'clock."""
    return (round(dial.SIZE / 2 + radius * turn(math.radians(angle))) for turn in (math.cos, math.sin))


def level(value):
    return dial.START + (dial.END - dial.START) * value / 100


def round_the_band(*angles, radius=dial.BAND):
    """A finger from the first angle to each next one, four degrees a step."""
    x, y = on_band(angles[0], radius)
    steps = [f"down {x}:{y}"]
    for start, end in zip(angles, angles[1:]):
        count = max(1, round(abs(end - start) / 4))
        for step in range(1, count + 1):
            x, y = on_band(start + (end - start) * step / count, radius)
            steps += ["wait 16", f"move {x}:{y}"]
    return [*steps, "wait 16", f"up {x}:{y}", REST]


def button(place):
    return tap(*on_band(162 - dial.APART * place))


def line(state):
    return json.dumps(state, separators=(",", ":"))


OFF = {"ceiling.v": 0, "floor.v": 0, "blind.v": 0, "tv.on": 0, "fan.on": 0, "night.ago": 0, "movie.ago": 2}
# (what a finger does on the 480 x 480 panel, its steps, the keys of the state it ends in)
TOUCHES = [
    ("a tap on a lit light turns it off", tap(120, 104), {"ceiling.v": 0}),
    ("a second tap brings its level back", tap(120, 104) + tap(120, 104), {}),
    ("a tap on a dark light brings its last level", tap(340, 104), {"floor.v": 40}),
    ("a drag to the left end leaves a light at 1 %", drag(168, 20, 176), {"ceiling.v": 1}),
    ("a drag to the right end is 100 %", drag(168, 235, 176), {"ceiling.v": 100}),
    ("a drag turns a dark light on", drag(300, 460, 176), {"floor.v": 100}),
    ("off and on again after a drag keeps the dragged level", drag(168, 235, 176) + tap(120, 104) + tap(120, 104), {"ceiling.v": 100, "ceiling.was": 100}),
    ("a drag to the left end closes the blinds", drag(140, 20, 340), {"blind.v": 0}),
    ("a tap closes the blinds", tap(120, 268), {"blind.v": 0}),
    ("a tap turns the fan on", tap(340, 266), {"fan.on": 1}),
    ("a tap turns the television off", tap(340, 348), {"tv.on": 0}),
    ("the server's answer in the dark theme keeps what a finger set", [*tap(340, 104), "patch " + line({**STATE, "floor.v": 40, "dark": 1}), REST], {"floor.v": 40, "dark": 1}),
    ("Movie night dims the room", tap(120, 430), {"ceiling.v": 0, "floor.v": 20, "blind.v": 0, "tv.on": 1, "movie.ago": 0}),
    ("Good night turns everything off", tap(340, 430), OFF),
]
MIDDLE = tap(233, 233)
# The same on the round 466 x 466 panel, where the band and the middle belong to the chosen device.
ROUND = [
    ("a tap on the arc sets the light there", tap(*on_band(level(30))), {"ceiling.v": 30}),
    ("a finger along the arc brings the light with it", round_the_band(level(72), level(20)), {"ceiling.v": 20}),
    ("a finger beyond the right end stays at 100 %", round_the_band(level(72), 380, 440), {"ceiling.v": 100}),
    ("a finger on through the gap does not jump to the other end", round_the_band(level(72), 360, 450, 530), {"ceiling.v": 100}),
    ("a finger beyond the left end stays at 1 %", round_the_band(level(72), 180, 120), {"ceiling.v": 1}),
    ("a finger near the edge of the glass still holds the arc", round_the_band(level(72), level(40), radius=228), {"ceiling.v": 40}),
    ("a tap in the middle turns the light off", MIDDLE, {"ceiling.v": 0}),
    ("a second tap brings its level back", MIDDLE + MIDDLE, {}),
    ("a tap on the floor lamp gives it the arc", button(1), {"ring": 1}),
    ("the arc is then the floor lamp's", button(1) + tap(*on_band(level(50))), {"ring": 1, "floor.v": 50}),
    ("so is the middle", button(1) + MIDDLE, {"ring": 1, "floor.v": 40}),
    ("the blinds take the arc and close", button(2) + round_the_band(level(60), level(-5)), {"ring": 2, "blind.v": 0}),
    ("the ceiling light comes back as it was", button(2) + button(0), {}),
    ("a tap turns the fan on and leaves the arc alone", button(3), {"fan.on": 1}),
    ("a tap turns the television off and leaves the arc alone", button(4), {"tv.on": 0}),
    ("the server's answer in the dark theme keeps what a finger set", [*tap(*on_band(level(30))), "patch " + line({**STATE, "ceiling.v": 30, "dark": 1}), REST], {"ceiling.v": 30, "dark": 1}),
]
PANELS = (("480x480", "ha_controls", ["--size", "480x480", "--dpi", "170"], TOUCHES), ("round", "ha_controls-round", ["--size", "466x466", "--dpi", "326", "--shape", "round"], ROUND))


def pictures(binary, name, panel, state, *steps):
    """The panel in `state` before and after `steps`; a run each, since a finger's own writes outlive a new `load`."""
    with tempfile.TemporaryDirectory() as folder:
        script, before, after = (Path(folder) / name for name in ("script.txt", "before.png", "after.png"))
        lines = [f"load {HERE / name}.lumi.json {line(state)}", REST, f"shot {before}", *steps, f"shot {after}"]
        script.write_text("\n".join(lines) + "\n")
        run = subprocess.run([str(binary), "--cycle", "1", "--partial", "--script", str(script), *panel], capture_output=True, text=True)
        if run.returncode or not after.exists():
            sys.exit(f"the harness drew no picture: {run.stderr[-400:]}")
        return before.read_bytes(), after.read_bytes()


def left_behind(binary, place):
    """Where the round glass differs from a whole redraw while a finger goes round the band for one device, and as the devices change."""
    story = [*button(place), *round_the_band(level(60), level(-6), level(104), level(35)), *MIDDLE, *MIDDLE, *button(3), *button((place + 1) % 3),
             "patch " + line({**STATE, "dark": 1, "blind.v": 20}), REST, *button(place), *MIDDLE]
    steps = []
    for number, step in enumerate(story):
        steps += ["wait 48", f"leftovers early{number}", "wait 160", f"leftovers later{number}", "wait 1000", f"leftovers rest{number}"] if step == REST else [step]
        if step.startswith("move") and number % 3 == 0:
            steps += ["wait 16", f"leftovers move{number}"]
    with tempfile.TemporaryDirectory() as folder:
        script = Path(folder) / "script.txt"
        script.write_text("\n".join([f"load {HERE / 'ha_controls-round.lumi.json'} {line(STATE)}", REST, *steps]) + "\n")
        run = subprocess.run([str(binary), "--cycle", "1", "--partial", "--script", str(script), *PANELS[1][2]], capture_output=True, text=True)
    samples = LEFTOVERS.findall(run.stdout)
    return [name for name, pixels in samples if int(pixels)], len(samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--binary", type=Path, default=BINARY)
    binary = parser.parse_args().binary
    failures = 0
    for name, document, panel, touches in PANELS:
        for what, steps, keys in touches:
            before, touched = pictures(binary, document, panel, STATE, *steps)
            stated, _ = pictures(binary, document, panel, {**STATE, **keys})
            same = touched == stated and (touched != before or not keys)
            failures += not same
            print(f"{'ok  ' if same else 'FAIL'} {name}: {what}")
    for place, key in enumerate(dial.LEVELS):
        wrong, taken = left_behind(binary, place)
        bad = bool(wrong) or taken < 50   # a script the harness refuses takes none
        failures += bad
        print(f"{'FAIL' if bad else 'ok  '} round: {key}: {taken} samples under a finger and after it, {len(wrong)} with something left behind {' '.join(wrong[:3])}")
    print(f"{len(TOUCHES) + len(ROUND)} touches: {failures} end elsewhere than the state says")
    return failures != 0


if __name__ == "__main__":
    sys.exit(main())
