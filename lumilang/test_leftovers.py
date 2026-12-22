#!/usr/bin/env python3
# @req UI-92
"""A repaint leaves nothing behind: what the glass shows equals a whole redraw of the same instant.

    python3 lumilang/test_leftovers.py [--all] [--only NAME ...] [--size WxH] [--binary PATH]

`render_harness --partial --script FILE` replays each document's states, a change of each number of its state and three
drags. `leftovers` compares the glass with a whole redraw while things move and at rest, and keeps the glass as it was,
so what one repaint misses stays seen. Without --all: the documents of MOVING. Needs `render_harness/build.py`.
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from test_reload import compact_states

HERE = Path(__file__).absolute().parent
BINARY = HERE / "render_harness" / "build" / "render_harness"
MOVING = ("dali_house", "doom_house", "garden", "hero-calendar", "kusama_house", "orchard", "turning-path", "weather-epaper",
          "instrument_attitude", "thermostat", "turntable_house_v2")
STEPS_MAX = 500   # render_harness.c's SCRIPT_STEPS, less the load
NUMBERS_MAX = 12
LINE_MAX = 3900
LEFTOVERS = re.compile(r"@@LEFTOVERS (\S+) (\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)")
WHITE = {"fill-color": "#FFFFFF"}
ROOF = [[16, 25], [84, 25], [88, 34], [12, 34]]


def shapes(*children, **keys):
    return {"type": "shapes", "width": "100%", "height": "100%", "children": list(children), **keys}


def screen(name, *children):
    return {"lumilang": 1, "id": name, "root": {"type": "box", "width": "fill", "height": "fill", "children": list(children)}}


# One small document a fault, and its states: what a repaint once missed.
FAULTS = {
    "path-changes-size": (screen("path-changes-size", shapes(
        {"type": "path", "style": WHITE, "view": [0, 0, 2, 1], "d": "M0 0L0 1C.6 1 .7 0 1 0C1.3 0 1.4 1 2 1L2 0Z",
         "height": "{tall}", "anchor": [50, 0], "at": [50, "{80 - tall / 2.4}"]},
        binding={"tall": {"expr": "goal", "ease": {"timing-function": "linear", "duration": 600}}})), [{"goal": 20}, {"goal": 120}]),
    "path-turns-slightly": (screen("path-turns-slightly", shapes(   # by less than moves a rounded corner of its box
        {"type": "path", "style": WHITE, "d": "M10 5L90 20L60 95Z", "width": "60%", "height": "60%", "rotate": "{turn}"})),
        [{"turn": 20.0}, {"turn": 20.2}, {"turn": 20.4}, {"turn": 20.6}]),
    "group-hides-as-it-moves": (screen("group-hides-as-it-moves", shapes(
        {"type": "polygon", "style": WHITE, "points": ROOF, "rotate": "{on * 90}"}, hidden="{on == 0}")), [{"on": 1}, {"on": 0}]),
    "page-of-shapes-hides": (screen("page-of-shapes-hides", {"type": "box", "width": "80%", "height": "80%", "children": [
        shapes({"type": "polygon", "style": WHITE, "points": ROOF}, hidden="{page != 3}"), shapes(), shapes()]}), [{"page": 3}, {"page": 2}]),
}


def one_line(state):
    return json.dumps(state, separators=(",", ":"))


def moved(name):
    """Samples while a change eases, then at rest."""
    return ["wait 48", f"leftovers {name}-early", "wait 160", f"leftovers {name}-later", "wait 1500", f"leftovers {name}-rest"]


def changed_states(states):
    """The document's other states, then its first with one number changed at a time, each way."""
    first = states[0]
    changed = [(f"state{index}", state) for index, state in enumerate(states[1:5], 1)] + [("state0", first)]
    numbers = [key for key, value in first.items() if isinstance(value, (int, float)) and not isinstance(value, bool)]
    for key in numbers[:NUMBERS_MAX]:
        value = first[key]
        other = 1 - value if value in (0, 1) else round(value * 0.6, 2) if isinstance(value, float) else value * 3 // 5
        changed += [(key, {**first, key: other}), (f"{key}-back", first)]
    return changed


def drags(width, height):
    """Three drags across the glass, a sample at every other move."""
    steps = []
    for name, x_from, y_from, x_to, y_to in (("up", 25, 70, 25, 25), ("down", 60, 25, 60, 75), ("right", 25, 50, 80, 50)):   # percent of the glass
        at = [f"{width * (x_from * 10 + (x_to - x_from) * step) // 1000}:{height * (y_from * 10 + (y_to - y_from) * step) // 1000}" for step in range(11)]
        steps.append(f"down {at[0]}")
        for step in range(1, 11):
            steps += [f"move {at[step]}", "wait 16"] + ([] if step % 2 else [f"leftovers drag-{name}{step}"])
        steps += [f"up {at[10]}"] + moved(f"drag-{name}")
    return steps


def replay_script(document, states, width, height):
    states = [state for state in states if len(one_line(state)) < LINE_MAX]
    steps = [f"load {document}" + (f" {one_line(states[0])}" if states else ""), "wait 1000", "leftovers loaded"]
    for name, state in changed_states(states) if states else ():
        steps += [f"patch {one_line(state)}"] + moved(re.sub(r"\W", "_", name))
    touches = drags(width, height)
    return "\n".join(steps[:STEPS_MAX - len(touches)] + touches) + "\n"


def replayed(binary, document, states, folder, size, dpi):
    """The samples of one document that differ, [(name, pixels, area)], and how many were taken."""
    width, height = map(int, size.split("x"))
    script = folder / (document.name + ".script")
    script.write_text(replay_script(document, states, width, height))
    run = subprocess.run([str(binary), "--cycle", "1", "--partial", "--script", str(script), "--size", size, "--dpi", str(dpi)],
                         capture_output=True, text=True, timeout=600)
    samples = [(match[1], int(match[2]), tuple(map(int, match.group(3, 4, 5, 6)))) for match in LEFTOVERS.finditer(run.stdout)]
    if run.returncode or not samples or "stage=s0.load-" in run.stdout:
        return [("not-replayed " + run.stderr[-200:].replace("\n", " "), 0, ())], len(samples)
    return [sample for sample in samples if sample[1]], len(samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--all", action="store_true", help="every example, not only those of MOVING")
    parser.add_argument("--only", nargs="+", default=(), help="these documents, by their file's name")
    parser.add_argument("--size", default="480x480")
    parser.add_argument("--dpi", type=int, default=170)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--binary", type=Path, default=BINARY)
    chosen = parser.parse_args()
    examples = {path.name[:-len(".lumi.json")]: path for path in sorted((HERE / "examples").glob("*/*.lumi.json"))}
    names = list(chosen.only or (examples if chosen.all else MOVING))
    failures = 0
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        work = []
        for name, (document, states) in {} if chosen.only else FAULTS.items():
            path = folder / f"{name}.lumi.json"
            path.write_text(json.dumps(document))
            work.append((name, path, states))
        work += [(name, examples[name], compact_states(examples[name])) for name in names]
        with ThreadPoolExecutor(chosen.jobs) as pool:
            results = pool.map(lambda row: replayed(chosen.binary, row[1], row[2], folder, chosen.size, chosen.dpi), work)
            for (name, _, _), (wrong, taken) in zip(work, results):
                if not wrong:
                    continue
                failures += 1
                worst = max(wrong, key=lambda sample: sample[1])
                at_rest = max((sample[1] for sample in wrong if sample[0].endswith("-rest")), default=0)
                print(f"FAIL {name}: {len(wrong)} of {taken} samples differ from a whole redraw, worst {worst[0]} {worst[1]} px in {worst[2]}, at rest {at_rest} px")
    print(f"{len(work)} documents at {chosen.size}: {failures} with leftovers")
    return failures != 0


if __name__ == "__main__":
    sys.exit(main())
