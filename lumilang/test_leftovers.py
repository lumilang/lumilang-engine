#!/usr/bin/env python3
# @req UI-92
"""A repaint leaves nothing behind: what the glass shows equals a whole redraw of the same instant.

    python3 lumilang/test_leftovers.py [--all] [--only NAME ...] [--size WxH] [--binary PATH]

`render_harness --partial --script FILE` replays each document's states, a change of each number of its state and three
drags. `leftovers` compares the glass with a whole redraw while things move and at rest, and keeps the glass as it was,
so what one repaint misses stays seen. Each fault's settled glass after every patch also equals that state loaded anew,
which a redraw of a tree that read the wrong state cannot show; UNDER_LAYER replays one under a host's layer. Without
--all: the documents of MOVING. Needs
`render_harness/build.py`.
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import pngread
from test_reload import compact_states

HERE = Path(__file__).absolute().parent
BINARY = HERE / "render_harness" / "build" / "render_harness"
MOVING = ("dali_house", "doom_house", "garden", "ha_controls", "hero-calendar", "kusama_house", "orchard", "turning-path", "weather-epaper",
          "instrument_attitude", "thermostat", "turntable_house_v2")
STEPS_MAX = 500   # render_harness.c's SCRIPT_STEPS, less the load
NUMBERS_MAX = 12
LINE_MAX = 3900
SETTLE_MS = 48 + 160 + 1500   # moved()'s waits: a fresh load is shot as long after its build
LEFTOVERS = re.compile(r"@@LEFTOVERS (\S+) (\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)")
WHITE = {"fill-color": "#FFFFFF"}
ROOF = [[16, 25], [84, 25], [88, 34], [12, 34]]


def shapes(*children, **keys):
    return {"type": "shapes", "width": "100%", "height": "100%", "children": list(children), **keys}


def screen(name, *children):
    return {"lumilang": 1, "id": name, "root": {"type": "box", "width": "fill", "height": "fill", "children": list(children)}}


def arches(count):
    """An outline of `count` equal arches, each two curves and two sloped feet."""
    return " ".join(f"M{x} 950C{x} -250 {x + 500} -250 {x + 500} 950L{x + 485} 980C{x + 485} -220 {x + 15} -220 {x + 15} 980Z" for x in range(10, 10 + 14 * count, 14))


# Texts of one size that trade letters, at the stored sizes and larger: a letter's ink reaches past its advance (f, j, W) and
# moves with its neighbour (AV, Tö).
WORDS = [("fjgj 10:24", "AVLA", "Tör Wj"), ("jfgj 10:24", "AVLA", "Tör jW"), ("jgfj 10:42", "ALVA", "röT Wj"), ("jgjf 01:42", "AVAL", "Töj Wr"), ("fjgj 24:10", "VALA", "jör WT")]
LETTERS = {"type": "col", "width": "fill", "height": "fill", "children": [
    {"type": "label", "style": {"font": face, "color": "#FFFFFF", "align": align, "padding": pad}, "text": text, **({"reserve": "MMMMMMMMMMMM"} if align != "left" else {})}
    for face, align, pad, text in (("caption", "left", 0, "{a}"), ("label", "left", 3, "{b} {c}"), ("body", "left", 0, "{a} {b}"), ("title", "left", 0, "{c}{b}"),
                                   ("title", "center", 4, "{a}"), ("body", "right", 2, "{c} {b}"), ("numeral", "left", 0, "{n}:{m}"), ("display", "left", 0, "{m}"))]}
LETTER_STATES = [{"a": a, "b": b, "c": c, "n": 1069 + 27 * at, "m": 6910 - 27 * at} for at, (a, b, c) in enumerate(WORDS)]
DPI = {"letters": 167, "letters-199": 199, "letters-294": 294}   # drawn as a host's own screen, whose text sizes follow the dpi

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
    "rich-path": (screen("rich-path", shapes({"type": "path", "style": WHITE, "view": [0, 0, 1000, 1000], "d": arches(16)}),   # its curves alone fill the edges one draw cuts, its feet pass them
        {"type": "box", "width": "12%", "height": "9%", "at": ["{x}", "{y}"], "style": {"background-color": "#4060FF"}}),
        [{"x": 30, "y": 91}, {"x": 14, "y": 91}, {"x": 60, "y": 90}, {"x": 82, "y": 92}, {"x": 45, "y": 45}]),
    "group-moves-in-a-box": (screen("group-moves-in-a-box", {"type": "box", "width": "50%", "height": "60%", "at": {   # its line reaches past the group
        "x": {"expr": "x", "ease": {"timing-function": "linear", "duration": 400}}, "y": "{y}"}, "children": [
            shapes({"type": "line", "style": {"color": "#FFFFFF", "stroke-width": "2mm"}, "points": [[0, 10], [100, 90]]},
                   {"type": "box", "style": {"background-color": "#30C060", "border-radius": 400}, "width": "30%", "height": "30%", "at": [80, 20]}, overflow="8mm")]}),
        [{"x": 30, "y": 40}, {"x": 60, "y": 40}, {"x": 60, "y": 55}, {"x": 31, "y": 56}]),
    "shape-hides-what-lies-under": (screen("shape-hides-what-lies-under", shapes(   # a dot moves over a disc over a roof: the roof shows as soon as the disc is not whole
        {"type": "polygon", "style": WHITE, "points": ROOF},
        {"type": "box", "style": {"background-color": "#C03020", "border-radius": 400}, "width": "{wide}%", "height": "80%", "at": [50, 45], "hidden": "{gone == 1}"},
        {"type": "box", "style": {"background-color": "#A06020", "border-radius": 400, "shadow-blur": "1mm", "shadow-y": 3},   # a shadow: kept in the full form
         "width": "40%", "height": "40%", "at": [50, 30], "hidden": "{gone > 0}"},
        {"type": "box", "style": {"background-color": "#30C060", "border-radius": 400}, "width": "9%", "height": "9%", "at": ["{x}", 30]}),
        {"type": "box", "width": "20%", "height": "20%", "at": ["{x}", 70], "style": {"background-color": "#4060FF", "border-radius": 40}, "hidden": "{gone == 2}"}),
        [{"x": 50, "wide": 80, "gone": 0}, {"x": 20, "wide": 80, "gone": 0}, {"x": 50, "wide": 80, "gone": 1}, {"x": 54, "wide": 80, "gone": 1}, {"x": 40, "wide": 30, "gone": 2}]),
    "only-a-box-hides": (screen("only-a-box-hides", shapes(   # a dot moves on the roof beside a stroke and between two letters, inside what bounds them
        {"type": "polygon", "style": WHITE, "points": ROOF},
        {"type": "line", "style": {"background-color": "#C03020", "stroke-width": "2mm"}, "points": [[2, 2], [98, 98]]},
        {"type": "label", "text": "I            I", "style": {"color": "#C03020", "font": "display"}, "at": [60, 29]},
        {"type": "box", "style": {"background-color": "#30C060", "border-radius": 400}, "width": "2%", "height": "2%", "at": ["{x}", 31]})),
        [{"x": 45}, {"x": 60}, {"x": 61}, {"x": 80}, {"x": 20}]),
    "hider-under-a-fading-box": (screen("hider-under-a-fading-box", shapes({"type": "polygon", "style": WHITE, "points": ROOF}),
        {"type": "box", "width": "90%", "height": "90%", "at": [50, 50], "style": {"opacity": 100, "while": [{"state": "{dim == 1}", "opacity": 40, "duration": 300}]}, "children": [
            shapes({"type": "box", "style": {"background-color": "#C03020"}, "width": "100%", "height": "100%", "at": [50, 50]},
                   {"type": "box", "style": {"background-color": "#30C060", "border-radius": 400}, "width": "9%", "height": "9%", "at": ["{x}", 30]})]}),
        [{"dim": 0, "x": 30}, {"dim": 0, "x": 33}, {"dim": 1, "x": 33}, {"dim": 1, "x": 60}, {"dim": 0, "x": 62}]),
    "popup-of-shapes": ({**screen("popup-of-shapes"), "layers": [{"id": "sheet", "anchor": "center", "dismiss": "none", "hidden": "{x > 90}", "root": {"type": "col", "width": "100%", "children": [   # a shape of a layer hides what moves over it
        shapes({"type": "polygon", "style": WHITE, "points": ROOF}, {"type": "box", "style": {"background-color": "#C03020"}},
               {"type": "box", "style": {"background-color": "#30C060", "border-radius": 400}, "width": "9%", "height": "9%", "at": ["{x}", 30]}, height="30mm")]}}]},
        [{"x": 30}, {"x": 33}, {"x": 60}]),
    "box-cuts-what-it-holds": (screen("box-cuts-what-it-holds", {"type": "box", "width": "50%", "height": "50%", "at": ["{x}", "{y}"], "children": [   # it paints nothing; what it cuts moves with it, against it or not at all
        {"type": "box", "width": "120%", "height": "30%", "at": [50, 20], "style": {"background-color": "#C03020"}},
        {"type": "box", "width": "120%", "height": "30%", "at": ["{150 - 2 * x}", 60], "style": {"background-color": "#30C060"}},
        {"type": "box", "width": "60%", "height": "20%", "at": [100, 90], "children": [{"type": "box", "style": {"background-color": "#4060FF"}, "width": "100%", "height": "100%"}]}]}),
        [{"x": 40, "y": 40}, {"x": 43, "y": 40}, {"x": 43, "y": 44}, {"x": 60, "y": 60}]),
    "scaled-box-in-a-box": (screen("scaled-box-in-a-box", {"type": "box", "width": "40%", "height": "40%", "at": ["{x}", 50], "children": [
        {"type": "box", "width": "50%", "height": "50%", "at": [50, 50], "style": {"background-color": "#C03020", "while": [{"state": "{on == 1}", "scale": 120}]}}]}),
        [{"x": 40, "on": 1}, {"x": 60, "on": 1}, {"x": 42, "on": 1}]),
    "scaled-look-ends": (screen("scaled-look-ends", {"type": "box", "width": "20%", "height": "20%", "at": [20, 20], "style": {"background-color": "#4060FF", "while": [{"state": "{on == 1}", "scale": 130}]}},   # its smoothed edge reaches past its scaled corner
        {"type": "box", "width": "10%", "height": "10%", "at": ["{x}", 60], "style": {"background-color": "#C03020"}}),
        [{"x": 40, "on": 1}, {"x": 60, "on": 0}, {"x": 41, "on": 1}, {"x": 60, "on": 0}]),
    "shape-in-the-overflow": (screen("shape-in-the-overflow", shapes({"type": "box", "style": {"background-color": "#C03020"}, "width": "20%", "height": "20%", "at": ["{x}", 50]},
        overflow="8mm", width="50%", height="50%", at=[50, 50])), [{"x": 90}, {"x": 104}, {"x": 60}]),
    "border-wider-than-its-box": (screen("border-wider-than-its-box", {**shapes({"type": "box", "width": "60%", "height": "2%", "at": [50, 50], "style": {"border-width": "3mm", "border-color": "#C03020"}},
        width="50%", height="50%"), "at": ["{x}", 50]}), [{"x": 40}, {"x": 60}, {"x": 42}]),
    "class-from-a-binding": (screen("class-from-a-binding", shapes(   # a class built from a binding refuses the patch: the build after it reads the new state
        {"type": "path", "style": WHITE, "d": "M0 0 10 0 10 6 0 6Z", "view": [0, 0, 10, 6], "width": "80%", "height": "60%", "hidden": "{!night}"}),
        {"type": "label", "text": "Friday", "class": ["{night ? 'paper' : 'ink'}text"]}) | {"classes": {"papertext": {"color": "#C03020"}, "inktext": {"color": "#30C060"}}},
        [{"night": 1}, {"night": 0}]),
    "repeat-class-reads-late": (screen("repeat-class-reads-late", shapes({"type": "repeat", "count": 6, "children": [   # its own size reads the first instance's class before the reads are traced
        {"type": "box", "at": ["{i * 16 + 10}", 50], "style": {"width": "9%", "height": "9%"}, "class": "{(i < 3 ? left : right) == 0 ? 'dry' : 'wet'}"}]}))
        | {"classes": {"dry": {"background-color": "#C03020"}, "wet": {"background-color": "#30C060"}}},
        [{"left": 1, "right": 1}, {"left": 1, "right": 0}, {"left": 0, "right": 0}, {"left": 0, "right": 1}]),
    "border-fades": (screen("border-fades", shapes({"type": "polygon", "style": WHITE, "points": ROOF}), *(
        {"type": "box", "width": "50%", "height": "60%", "at": [at, 50], "style": {"border-width": "2mm", "border-color": "#C03020", "border-radius": radius, "opacity": 0,
         "while": [{"state": "{on == 1}", "opacity": 100, "duration": 400}, {"state": "{on == 2}", "border-color": "#30C060", "opacity": 60, "duration": 200}]}}
        for at, radius in ((26, 400), (76, 12)))), [{"on": 0}, {"on": 1}, {"on": 2}, {"on": 0}]),
}
FAULTS.update({name: ({"lumilang": 1, "id": name, "root": LETTERS}, LETTER_STATES) for name in DPI})

# One fault a host's layer (`layer leak`, a tree of its own) stays up over: what the screen's tree repaints while another
# tree is alive and newer.
UNDER_LAYER = {
    "group-under-a-host-layer": (screen("group-under-a-host-layer", shapes(
        {"type": "box", "style": {"background-color": "#30C060"}, "width": "20%", "height": "30%", "at": ["{x}", 50]}, width="60%", height="40%", at=[30, 20])),
        [{"x": 20}, {"x": 70}, {"x": 40}],
        {"lumilang": 1, "id": "host-layer", "root": {"type": "box", "width": "40%", "height": "20%", "at": [50, 85], "style": {"background-color": "#202020"},
                                                    "children": [shapes({"type": "box", "style": {"background-color": "#C03020"}, "width": "30%", "height": "50%", "at": [50, 50]})]}}),
}

# judged by the fresh load alone: a scaled picture's edge is resampled a step apart by a part draw and a whole one
FRESH_ONLY = ("scaled-look-ends",)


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


def replay_script(document, states, width, height, shots=None, layer=None):
    """The replay, and with `shots`, a folder, the settled glass after each patch shot into it: [(path, state)]. `layer`:
    a document a host's layer holds from the load on."""
    states = [state for state in states if len(one_line(state)) < LINE_MAX]
    steps = [f"load {document}" + (f" {one_line(states[0])}" if states else ""), "wait 1000"] + ([f"layer leak {layer}", "wait 500"] if layer else []) + ["leftovers loaded"]
    taken = []
    for index, (name, state) in enumerate(changed_states(states) if states else ()):
        steps += [f"patch {one_line(state)}"] + moved(re.sub(r"\W", "_", name))
        if shots:
            taken.append((shots / f"patched{index}.png", state))
            steps.append(f"shot {taken[-1][0]}")
    touches = drags(width, height)
    return "\n".join(steps[:STEPS_MAX - len(touches)] + touches) + "\n", taken


def fresh_differs(binary, document, taken, folder, size, dpi, layer=None):
    """The settled patches whose glass differs from their state loaded anew, [(state, pixels)]."""
    steps = []
    for index, (_, state) in enumerate(taken):
        steps += [f"load {document} {one_line(state)}"] + ([f"layer leak {layer}"] if layer else [])
        steps += [f"wait {SETTLE_MS}", f"shot {folder / f'fresh{index}.png'}"] + (["layer-close leak"] if layer else []) + ["unload"]
    script = folder / "fresh.script"
    script.write_text("\n".join(steps) + "\n")
    run = subprocess.run([str(binary), "--cycle", "1", "--partial", "--script", str(script), "--size", size, "--dpi", str(dpi)] + ["--own"] * (Path(document).name.split(".")[0] in DPI),
                         capture_output=True, text=True, timeout=600)
    if run.returncode:
        return [("not-loaded " + run.stderr[-200:].replace("\n", " "), 0)]
    differs = []
    for index, (patched, state) in enumerate(taken):
        pictures = [pngread.decode_png(path.read_bytes())[2] for path in (patched, folder / f"fresh{index}.png")]
        pixels = sum(patched_row[at:at + 3] != fresh_row[at:at + 3] for patched_row, fresh_row in zip(*pictures) for at in range(0, len(patched_row), 3))
        if pixels:
            differs.append((one_line(state), pixels))
    return differs


def replayed(binary, document, states, folder, size, dpi, fault=False, layer=None):
    """The samples of one document that differ, [(name, pixels, area)], and how many were taken; a fault's settled
    patches that differ from a fresh load are samples named `fresh STATE`."""
    width, height = map(int, size.split("x"))
    script = folder / (document.name + ".script")
    shots = folder / (document.name + ".shots") if fault else None
    if shots:
        shots.mkdir()
    text, taken = replay_script(document, states, width, height, shots, layer)
    script.write_text(text)
    run = subprocess.run([str(binary), "--cycle", "1", "--partial", "--script", str(script), "--size", size, "--dpi", str(dpi)] + ["--own"] * (Path(document).name.split(".")[0] in DPI),
                         capture_output=True, text=True, timeout=600)
    samples = [(match[1], int(match[2]), tuple(map(int, match.group(3, 4, 5, 6)))) for match in LEFTOVERS.finditer(run.stdout)]
    if run.returncode or not samples or "stage=s0.load-" in run.stdout:
        return [("not-replayed " + run.stderr[-200:].replace("\n", " "), 0, ())], len(samples)
    fresh = [(f"fresh {state}", pixels, ()) for state, pixels in fresh_differs(binary, document, taken, shots, size, dpi, layer)] if shots else []
    return [sample for sample in samples if sample[1]] + fresh, len(samples) + len(taken)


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
        for name, (document, states, *layer) in {} if chosen.only else {**FAULTS, **UNDER_LAYER}.items():
            path = folder / f"{name}.lumi.json"
            path.write_text(json.dumps(document))
            if layer:
                (folder / f"{name}.layer.lumi.json").write_text(json.dumps(layer[0]))
            work.append((name, path, states, folder / f"{name}.layer.lumi.json" if layer else None))
        work += [(name, examples[name], compact_states(examples[name]), None) for name in names]
        with ThreadPoolExecutor(chosen.jobs) as pool:
            results = pool.map(lambda row: replayed(chosen.binary, row[1], row[2], folder, chosen.size, DPI.get(row[0], chosen.dpi), row[0] in FAULTS or row[0] in UNDER_LAYER, row[3]), work)
            for (name, *_), (wrong, taken) in zip(work, results):
                if name in FRESH_ONLY:
                    wrong = [sample for sample in wrong if sample[0].startswith(("fresh", "not-"))]
                if not wrong:
                    continue
                failures += 1
                worst = max(wrong, key=lambda sample: sample[1])
                at_rest = max((sample[1] for sample in wrong if sample[0].endswith("-rest")), default=0)
                print(f"FAIL {name}: {len(wrong)} of {taken} samples differ from a whole redraw or a fresh load, worst {worst[0]} {worst[1]} px in {worst[2]}, at rest {at_rest} px")
    print(f"{len(work)} documents at {chosen.size}: {failures} with leftovers")
    return failures != 0


if __name__ == "__main__":
    sys.exit(main())
