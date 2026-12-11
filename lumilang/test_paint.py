#!/usr/bin/env python3
# @req UI-134
"""A procedural fill is a function of its place in the box, so how LVGL slices the draw changes no pixel.

    python3 lumilang/test_paint.py [--keep DIR] [--write]

KERNEL: lumilang_paint_math.h's pixels, drawn whole and from other columns, hash to the committed golden
(fixtures/paint_kernel.golden; `--write` replaces it). BANDS: one document of every kind, rounded and translucent
ones too, renders to the same PNG in bands of 1, 7, 80 lines and whole, a label patched over a fill equals the same
frame built fresh, and a rounded fill under 1-line bands is the whole one. GROUND: the tree dump gives a label over a fill its near and far stop. KINDS: a class paints a bar's, slider's, toggle's,
input's, shapes group's, line's and polygon's ground as it paints a box's, where the kind draws nothing over it, and its
`gradient-to` ramps a bar's or slider's value fill only where the class states no fill key. CACHE: a translucent fill and a glow kept as `cache` surfaces draw what they draw uncached, and a fill that covers its box is taken as one over a ramp. DITHER: a 480 px ramp has no equal-mean run wider
than 6 px, and 15+ without it. LEVELS: an image built with LUMILANG_FILL 1 draws a pattern as its ramp, one built with 0 draws no fill. MONO: a 1-bit render holds two inks, and each middle stop it drops is named and counted. REFUSE: a key out of range is refused by
lumilangcheck. GROUNDS: a translucent flat fill or down ramp over white, near-white and black is the nearest-level mix of its opaque pixels and the ground's. SWAPPED: a board taking
its pixels byte-swapped draws a translucent fill as a plain one does. COVERS: a conic fill under fixtures/cover's opaque boxes makes every pixel but theirs, under a
rounded card and a pill (its radius stated past half its height) leaves out 95 % or more of what they hide and no more, and under a translucent, faded, hidden or
polygon overlay makes them all. Needs `python3 lumilang/render_harness/build.py`.
"""
from functools import lru_cache
from pathlib import Path
import argparse
import hashlib
import json
import sys
import subprocess
import tempfile

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent / "plugin" / "host" / "render"))
from render_test_util import png_rgb  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import read  # noqa: E402

HARNESS = HERE / "render_harness" / "build" / "render_harness"
GOLDEN = HERE / "fixtures" / "paint_kernel.golden"
LUMILANGCHECK = HERE.parent / "node_modules" / ".bin" / "lumilangcheck"
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def kernel(write, source="test_paint_kernel.c", golden=GOLDEN, build=("-I", str(HERE / "engine"), "-I", str(HERE / "include")), libraries=()):
    executable = Path(tempfile.mkdtemp()) / "kernel"
    built = subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror", *build, str(HERE / source), "-o", str(executable), *libraries],
                        capture_output=True, text=True)
    if built.returncode:
        return fail(f"{source} does not compile:\n{built.stderr[-600:]}")
    run = subprocess.run([str(executable)], capture_output=True, text=True)
    if run.returncode:
        fail(f"the kernel draws a row differently from another column:\n{run.stderr[-600:]}")
    if write:
        golden.write_text(run.stdout)
        return print(f"wrote {golden}")
    want = dict(line.rsplit(" ", 1) for line in golden.read_text().splitlines())
    got = dict(line.rsplit(" ", 1) for line in run.stdout.splitlines())
    for key in sorted(set(want) | set(got)):
        if want.get(key) != got.get(key):
            fail(f"kernel {key}: {got.get(key)}, golden {want.get(key)}")


def box(cls, width, height, **more):
    return {"type": "box", "class": cls, "width": width, "height": height, **more}


FILLS = {
    "ramp": {"background-color": "#1b2030", "gradient-to": "#8aa0c8", "gradient-direction": "to-bottom", "fill-dither": True},
    "glow": {"background-color": "#fff0b0", "gradient-to": "#101018", "gradient-shape": "radial"},
    "sweep": {"background-color": "#d03030", "gradient-via": "#e0d040", "gradient-to": "#3040d0", "gradient-shape": "conic", "fill-grain": 8, "fill-seed": 5},
    "lines": {"background-color": "#202830", "fill-pattern": "lines", "fill-color": "#c0c8d8", "fill-pitch": 6, "fill-level": 30, "fill-jitter": 30},
    "grid": {"background-color": "#202830", "fill-pattern": "grid", "fill-color": "#c0c8d8", "fill-pitch": 9, "fill-angle": 0},
    "metal": {"background-color": "#707478", "gradient-to": "#b0b4b8", "fill-pattern": "streaks", "fill-color": "#ffffff", "fill-pitch": 2, "fill-level": 50, "fill-seed": 3, "fill-angle": 0},
    "brushed": {"background-color": "#707478", "gradient-to": "#b0b4b8", "fill-pattern": "streaks", "fill-color": "#000000", "fill-pitch": 3, "fill-level": 40, "fill-angle": 90},
    "rings": {"background-color": "#303848", "gradient-to": "#101820", "gradient-shape": "radial", "fill-pattern": "rings", "fill-color": "#e0e8f0", "fill-pitch": 7, "fill-level": 20, "fill-alpha": 60},
    "spokes": {"background-color": "#1c1c28", "fill-pattern": "spokes", "fill-color": "#f0c850", "fill-count": 24, "fill-level": 30},
    "dots": {"background-color": "#1e3c32", "fill-pattern": "dots", "fill-color": "#c8e6d2", "fill-pitch": 8, "fill-level": 40},
    "dither": {"background-color": "#141414", "fill-pattern": "dither", "fill-color": "#e6e6e6", "fill-level": 50},
    "round": {"background-color": "#fff0b0", "gradient-to": "#101018", "gradient-shape": "radial", "border-radius": 40, "border-width": 3, "border-color": "#ffffff"},
    "faint": {"background-color": "#d03030", "gradient-to": "#3040d0", "gradient-shape": "conic", "background-opacity": 50, "border-radius": 24},
}


def every_kind():
    names = list(FILLS)
    rows = [{"type": "row", "width": "fill", "height": 61, "children": [box(name, 59, 59) for name in names[first:first + 4]]} for first in range(0, len(names), 4)]
    return {"lumilang": 1, "id": "fit", "classes": FILLS, "root": {"type": "col", "width": "fill", "height": "fill", "children": rows}}


def over_label():
    classes = {"back": {"background-color": "#202830", "gradient-to": "#8090b0", "gradient-shape": "radial", "fill-pattern": "lines", "fill-color": "#ffffff", "fill-alpha": 30}}
    label = {"type": "label", "text": read("n"), "reserve": "00000", "style": {"color": "#ffffff"}}
    return {"lumilang": 1, "id": "patch", "classes": classes,
            "root": {"type": "box", "class": "back", "width": "fill", "height": "fill", "children": [label]}}


def draw(scratch, doc, name, size, *extra, executable=None):
    src = scratch / f"{name}.lumi.json"
    src.write_text(json.dumps(doc))
    out = scratch / f"{name}.png"
    run = subprocess.run([str(executable or HARNESS), "--doc", str(src), "--size", size, "--dpi", "150", "--out", str(out), *extra], capture_output=True, text=True)
    if run.returncode:
        fail(f"{name}: render_harness exit {run.returncode}: {run.stderr[-300:]}")
        return b""
    return out.read_bytes()


def bands(scratch):
    doc = every_kind()
    whole = draw(scratch, doc, "whole", "240x240")
    if not whole:
        return
    for lines in (1, 7, 80):
        if draw(scratch, doc, f"band{lines}", "240x240", "--band", str(lines)) != whole:
            fail(f"a draw buffer of {lines} lines differs from the whole draw")
    if draw(scratch, doc, "rect", "320x240") == draw(scratch, doc, "rect1", "320x240", "--band", "1"):
        pass
    else:
        fail("320x240 in 1-line bands differs from the whole draw")
    flat = json.loads(json.dumps(doc))
    flat["classes"] = {name: {"background-color": FILLS[name]["background-color"]} for name in FILLS}
    if draw(scratch, flat, "flat", "240x240") == whole:
        fail("the fills draw nothing but their near colour")


def patched(scratch):
    doc = over_label()
    (scratch / "seq.json").write_text(json.dumps([{"n": 1}, {"n": 22222}]))
    (scratch / "last.json").write_text(json.dumps({"n": 22222}))
    for size, extra in (("240x240", ()), ("320x240", ("--band", "7"))):
        sequence = draw(scratch, doc, "p_seq", size, "--state", str(scratch / "seq.json"), *extra)
        last = draw(scratch, doc, "p_last", size, "--state", str(scratch / "last.json"), *extra)
        if not sequence or sequence != last:
            fail(f"a label patched over a fill at {size} is not the frame built fresh")


def widest_band(rgb, width, height, row0):
    """The longest run of columns whose 4 x 4 sums of the green channel are equal: how far the ramp holds one mean."""
    column = [sum(rgb[((row0 + step) * width + x) * 3 + 1] for step in range(4)) for x in range(width)]
    sums = [sum(column[x:x + 4]) for x in range(width - 3)]
    width -= 3
    best = run = 1
    for x in range(1, width):
        run = run + 1 if sums[x] == sums[x - 1] else 1
        best = max(best, run)
    return best


def ramp_bands(scratch):
    width = 480
    ramp = {"background-color": "#10181c", "gradient-to": "#305060", "gradient-direction": "to-right"}
    result = {}
    for name, cls in (("plain", ramp), ("dither", {**ramp, "fill-dither": True})):
        doc = {"lumilang": 1, "id": "b", "classes": {"f": cls}, "root": box("f", "fill", "fill")}
        draw(scratch, doc, f"ramp_{name}", f"{width}x16")
        result[name] = widest_band(png_rgb(scratch / f"ramp_{name}.png", width, 16), width, 16, 4)
    if result["dither"] > 6:
        fail(f"a dithered ramp has a band {result['dither']} px wide")
    if result["plain"] < 15:
        fail(f"the undithered ramp's band is {result['plain']} px: the measure sees no banding to cure")
    print(f"bands over 480 px: gradient-to alone {result['plain']} px, dithered {result['dither']} px")


RAMPS = ("ramp", "glow", "round")
PATTERN_KEYS = ("fill-pattern", "fill-color", "fill-pitch", "fill-level", "fill-angle", "fill-jitter", "fill-alpha", "fill-count")


def lacking(doc, keep):
    """The document as an image without patterns draws it: each pattern key and the conic shape gone, the fill kept."""
    out = json.loads(json.dumps(doc))
    for name, body in out["classes"].items():
        if name in keep:
            continue
        for key in PATTERN_KEYS:
            body.pop(key, None)
        if body.get("gradient-shape") == "conic":
            del body["gradient-shape"]
        body.setdefault("fill-seed", 0)   # still a fill, so still painted by the kernel
    return out


def levels(scratch):
    """An image built with LUMILANG_FILL 1 draws ramps as the full one does and the rest as its ramp; 0 draws none, a ramp as its near colour."""
    doc = every_kind()
    full = draw(scratch, doc, "level2", "240x240")
    for level in (0, 1):
        executable = HERE / "render_harness" / "build" / f"render_harness-fill{level}"
        build = subprocess.run([sys.executable, str(HERE / "render_harness" / "build.py"), "--fill", str(level)], capture_output=True, text=True)
        if build.returncode or not executable.exists():
            return fail(f"render_harness --fill {level} does not build:\n{build.stderr[-400:]}")
        drawn = draw(scratch, doc, f"level{level}", "240x240", executable=executable)
        if level == 1:
            want = draw(scratch, lacking(doc, ()), "level1_want", "240x240")
            if drawn != want:
                fail("an image built for ramps does not draw a pattern as its ramp alone")
            only = {name: FILLS[name] for name in RAMPS}
            ramps = {**doc, "classes": only, "root": {**doc["root"], "children": doc["root"]["children"][:1]}}
            if draw(scratch, ramps, "ramps1", "240x240", executable=executable) != draw(scratch, ramps, "ramps2", "240x240"):
                fail("an image built for ramps draws a ramp differently from the full one")
        else:
            flat = json.loads(json.dumps(doc))
            for body in flat["classes"].values():
                for key in ("gradient-to", "gradient-direction", "gradient-shape", "gradient-via", "gradient-via-at", "fill-dither", "fill-grain", "fill-seed", *PATTERN_KEYS):
                    body.pop(key, None)
            if drawn != draw(scratch, flat, "level0_want", "240x240"):
                fail("an image built without fills does not draw a fill's node, and a gradient-to ramp, as its near colour")
    if drawn == full:
        fail("the fill levels draw the same")


def translucent(scratch):
    """A translucent ramp over a flat ground is rounded to the nearest level, not floored: its mean error against the exact mix is under
    a tenth of a level (the floor's was -0.44), whichever way the ramp runs, dithered or banded; a plain `gradient-to` is the kernel's
    banded ramp, within a level of the exact one."""
    ground, size = (198, 97, 66), 480
    for name, cls in (("dither", {"fill-dither": True}), ("banded", {"fill-dither": False}), ("plain", {})):
        for direction in ("to-bottom", "to-right"):
            ramp = {"background-color": "#000000", "gradient-to": "#ffffff", "gradient-direction": direction, "background-opacity": 62, **cls}
            doc = {"lumilang": 1, "id": "t", "classes": {"g": {"background-color": "#c66142"}, "r": ramp},
                   "root": box("g", "fill", "fill", children=[box("r", "100%", "100%")])}
            draw(scratch, doc, "trans", f"{size}x{size}")
            rgb = png_rgb(scratch / "trans.png", size, size)
            total = count = 0.0
            for y in range(0, size, 3):
                for x in range(0, size, 3):
                    along = (y if direction == "to-bottom" else x) / (size - 1)
                    base = (y * size + x) * 3
                    for channel, scale in ((0, 31 / 255), (1, 63 / 255), (2, 31 / 255)):
                        under = ground[channel] * scale
                        ideal = under + (255 * along * scale - under) * 0.62
                        step = (rgb[base + channel] >> (2 if channel == 1 else 3))
                        total += step - ideal
                        count += 1
            bias = total / count
            if abs(bias) > (0.25 if name == "plain" else 0.12):
                fail(f"a 62 % {name} ramp {direction} has a mean error of {bias:+.3f} level over its ground")


GROUNDS = {"white": "#ffffff", "near-white": "#fffff7", "black": "#000000"}   # RGB565 0xFFFF, 0xFFFE, 0x0000
TRANSLUCENT_FILLS = {"flat": {"background-color": "#2060ff", "fill-dither": False},
                     "down ramp": {"background-color": "#102040", "gradient-to": "#f0d060", "gradient-direction": "to-bottom", "fill-dither": False}}


@lru_cache(maxsize=None)
def nearest_mix(front, under, weight):
    """The RGB of 5-6-5 levels `front` mixed into `under` by weight / 32 at the nearest level (a half goes up), widened as a panel does."""
    mixed = []
    for channel, bits in enumerate((5, 6, 5)):
        shift = 8 - bits
        level = ((front[channel] >> shift) * weight + (under[channel] >> shift) * (32 - weight) + 16) >> 5
        mixed.append(level << shift | level >> (bits - shift))
    return tuple(mixed)


def over_ground(ground, fill, opacity):
    """A fill that covers the picture over a ground of its own colour, at `opacity` per cent."""
    look = {**fill, "background-opacity": opacity} if opacity < 100 else fill
    return {"lumilang": 1, "id": "w", "classes": {"g": {"background-color": ground}, "f": look},
            "root": box("g", "fill", "fill", children=[box("f", "100%", "100%")])}


def translucent_grounds(scratch):
    """A row of pixels equal to the four before it is mixed once and copied: a ground of repeated white words is a row like any other."""
    size = 240
    for ground_name, ground in GROUNDS.items():
        draw(scratch, {"lumilang": 1, "id": "w", "classes": {"g": {"background-color": ground}}, "root": box("g", "fill", "fill")}, "under", f"{size}x{size}")
        under = png_rgb(scratch / "under.png", size, size)
        for fill_name, fill in TRANSLUCENT_FILLS.items():
            draw(scratch, over_ground(ground, fill, 100), "front", f"{size}x{size}")
            front = png_rgb(scratch / "front.png", size, size)
            for opacity in (25, 50, 75):
                draw(scratch, over_ground(ground, fill, opacity), "mixed", f"{size}x{size}")
                got = png_rgb(scratch / "mixed.png", size, size)
                wrong = sum(tuple(got[at:at + 3]) != nearest_mix(tuple(front[at:at + 3]), tuple(under[at:at + 3]), opacity * 32 // 100) for at in range(0, len(got), 3))
                if wrong:
                    fail(f"a {opacity} % {fill_name} fill over a {ground_name} ground has {wrong} of {size * size} pixels off the nearest-level mix")


def swapped(scratch):
    """A translucent fill under no corner mask is drawn alike on a board that takes its pixels byte-swapped and one that does not."""
    for fill_name, fill in {**TRANSLUCENT_FILLS, "plain ramp": {"background-color": "#102040", "gradient-to": "#f0d060", "gradient-direction": "to-bottom"}}.items():
        for ground in ("#c66142", GROUNDS["white"]):
            doc = over_ground(ground, fill, 62)
            if draw(scratch, doc, "plain565", "240x240", "--color", "rgb565") != draw(scratch, doc, "swapped565", "240x240", "--color", "rgb565s"):
                fail(f"a 62 % {fill_name} fill over {ground} draws differently on a byte-swapped board")


def inks_of(scratch, doc):
    out = draw(scratch, doc, "mono", "240x240", "--theme-display", "mono", "--color", "i1")
    rgb = png_rgb(scratch / "mono.png", 240, 240)
    inks = {rgb[start:start + 3] for start in range(0, len(rgb), 3)}
    if not out or len(inks) > 2:
        fail(f"a 1-bit render holds {len(inks)} colours")


def said(scratch, name, *extra):
    """What the harness says of the document draw() wrote as `name`."""
    run = subprocess.run([str(HARNESS), "--doc", str(scratch / f"{name}.lumi.json"), "--size", "240x240", "--out", str(scratch / f"{name}.png"), *extra],
                         capture_output=True, text=True)
    if run.returncode:
        fail(f"{name}: render_harness exit {run.returncode}: {run.stderr[-300:]}")
    return run.stdout + run.stderr


def mono(scratch):
    doc = every_kind()
    inks_of(scratch, doc)
    log = said(scratch, "mono", "--theme-display", "mono", "--verdict")
    middle_stops = sum("gradient-via" in body for body in doc["classes"].values())
    named = log.count("the middle stop is dropped")
    verdict = next((json.loads(line.split(" ", 1)[1]) for line in log.splitlines() if line.startswith("@@VERDICT ")), {})
    if (named, verdict.get("ignored_props")) != (middle_stops, middle_stops):
        fail(f"a 1-bit panel names {named} dropped middle stops and counts {verdict.get('ignored_props')}; the document has {middle_stops}")


def ground(scratch):
    doc = {"lumilang": 1, "id": "g", "classes": {"f": {"background-color": "#102030", "gradient-to": "#a0b0c0", "gradient-shape": "radial", "border-radius": 10}},
           "root": {"type": "box", "class": "f", "width": "fill", "height": "fill", "children": [{"type": "label", "id": "t", "text": "x"}]}}
    draw(scratch, doc, "ground", "240x240", "--dump", str(scratch / "ground.json"))
    dump = json.loads((scratch / "ground.json").read_text())
    nodes = dump["nodes"] if isinstance(dump, dict) else dump
    label = next((node for node in nodes if node.get("type") == "label"), {})
    if (label.get("bg"), label.get("bg2")) != ("#102030", "#a0b0c0"):
        fail(f"a label over a fill is graded on {label.get('bg')} and {label.get('bg2')}, not its two stops")


KIND_GROUNDS = {**{name: FILLS[name] for name in ("ramp", "sweep", "lines", "rings", "spokes", "round", "faint")},
                "edge": {"background-color": "#304050", "border-width": 3, "border-color": "#e0e0e0", "border-radius": 8},
                "half": {"background-color": "#d03030", "background-opacity": 40}, "bare": {"fill-pattern": "spokes", "fill-count": 12}}
EMPTY = {"bar": {"value": 0}, "slider": {"value": 0}, "toggle": {"value": 0}, "input": {"value": ""}, "shapes": {"children": []},
         "line": {"points": [[0, 0], [0, 100]]}, "polygon": {"points": [[0, 0], [10, 0], [0, 10]]}}


def kinds(scratch):
    """Each kind beside a box of the same class: the right 40 % of the two, where the kind's knob, fill or text is not, match."""
    width, height, side = 180, 36, 480
    for kind, empty in EMPTY.items():
        rows = [{"type": "row", "gap": 60, "height": height, "children": [box(name, width, height, id=f"box_{name}"),
                 {"type": kind, "id": f"kind_{name}", "class": name, "width": width, "height": height, **empty}]} for name in KIND_GROUNDS]
        doc = {"lumilang": 1, "id": f"kind_{kind}", "classes": {name: {"border-radius": 0, "border-width": 0, **look} for name, look in KIND_GROUNDS.items()},
               "root": {"type": "col", "gap": 8, "padding": 10, "children": rows}}
        if not draw(scratch, doc, f"kind_{kind}", f"{side}x{side}", "--dump", str(scratch / f"kind_{kind}.json")):
            continue
        rgb, dump = png_rgb(scratch / f"kind_{kind}.png", side, side), json.loads((scratch / f"kind_{kind}.json").read_text())
        placed = {node["name"]: node for node in (dump["nodes"] if isinstance(dump, dict) else dump) if node.get("name")}
        for name in KIND_GROUNDS:
            ours, theirs = placed.get(f"kind_{name}"), placed[f"box_{name}"]
            spots = [(x, y) for y in range(height) for x in range(int(width * 0.6), width)]
            apart = ours is None or sum(rgb[3 * ((theirs["y"] + y) * side + theirs["x"] + x):][:3] != rgb[3 * ((ours["y"] + y) * side + ours["x"] + x):][:3] for x, y in spots)
            if apart:
                fail(f"class {name} paints a {kind} unlike a box: {apart} of {len(spots)} pixels differ")
    value_fills(scratch, width, height, side)


def value_fills(scratch, width, height, side):
    """A bar's or slider's value fill ramps under a class's `gradient-to` only where the class states no fill key, as main draws it."""
    for name, ramps in (("filled", False), ("plain", True)):
        for kind in ("bar", "slider"):
            look = {"background-color": "#202020", "gradient-to": "#ff0000", **({} if ramps else {"fill-dither": False})}
            doc = {"lumilang": 1, "id": "v", "classes": {name: look}, "root": {"type": "col", "padding": 10, "children": [
                {"type": kind, "id": "valued", "class": name, "width": width, "height": height, "value": 60}]}}
            if not draw(scratch, doc, f"value_{name}_{kind}", f"{side}x{side}", "--dump", str(scratch / f"value_{kind}.json")):
                continue
            rgb, dump = png_rgb(scratch / f"value_{name}_{kind}.png", side, side), json.loads((scratch / f"value_{kind}.json").read_text())
            ours = next(node for node in (dump["nodes"] if isinstance(dump, dict) else dump) if node.get("name") == "valued")
            row = 3 * ((ours["y"] + height // 2) * side + ours["x"])
            colours = {bytes(rgb[row + 3 * x:row + 3 * x + 3]) for x in range(int(width * 0.15), int(width * 0.4))}
            if (len(colours) > 1) != ramps:
                fail(f"class {name} draws a {kind}'s value fill {'flat' if ramps else 'ramped'}: {len(colours)} colours along it")


def cached(scratch):
    fills = {"faint": {"background-color": "#d03030", "gradient-to": "#3040d0", "background-opacity": 50, "fill-dither": True},
             "glow": {"background-color": "#fff0b0", "fill-glow": 70},
             "covers": {"background-color": "#1b2030", "gradient-to": "#8aa0c8", "fill-dither": True}}

    def tile_on(name, ground, **surface):
        tile = box(name, 120, 60, **surface, children=[{"type": "label", "text": name}])
        return {"lumilang": 1, "id": "c", "classes": fills, "root": {"type": "box", **ground, "width": "fill", "height": "fill", "children": [tile]}}

    for name in ("faint", "glow"):
        pictures = [draw(scratch, tile_on(name, {}, **surface), f"cache_{name}_{len(surface)}", "240x240") for surface in ({}, {"cache": True})]
        if not pictures[0] or pictures[0] != pictures[1]:
            fail(f"a {name} fill kept as a cache surface is not the picture it draws uncached")
    draw(scratch, tile_on("covers", {"class": "covers"}, cache=True), "cache_covers", "240x240")
    if "cache:" in said(scratch, "cache_covers"):
        fail("a fill that covers its box is refused as a cache surface over a ramp")


def refused(scratch):
    bad = {"lumilang": 1, "id": "r", "classes": {"f": {"background-color": "#000000", "gradient-to": "#ffffff", "fill-grain": 99}}, "root": box("f", 40, 40)}
    src = scratch / "bad.lumi.json"
    src.write_text(json.dumps(bad))
    run = subprocess.run([str(LUMILANGCHECK), str(src)], capture_output=True, text=True)
    if run.returncode == 0:
        fail("lumilangcheck accepts fill-grain 99")
    good = {**bad, "classes": {"f": {**bad["classes"]["f"], "fill-grain": 8}}}
    src.write_text(json.dumps(good))
    if subprocess.run([str(LUMILANGCHECK), str(src)], capture_output=True, text=True).returncode:
        fail("lumilangcheck refuses fill-grain 8")


ROUNDED = HERE / "fixtures" / "paint_rounded.golden"
ROUNDED_SIZES = ((40, 40, 1), (40, 40, 2), (40, 40, 7), (40, 40, 20), (1, 40, 0), (40, 1, 0), (33, 27, 7), (31, 31, 15), (17, 9, 4), (9, 9, 4))


def rounded_doc(ramp):
    classes, rows = {}, []
    for index, (width, height, radius) in enumerate(ROUNDED_SIZES):
        classes[f"r{index}"] = {"background-color": "#3a6ea5", "border-radius": radius, "fill-dither": True, **({"gradient-to": "#e0c070", "gradient-direction": "to-bottom"} if ramp else {})}   # fill-dither: a flat fill is the kernel's only so
        if index % 5 == 0:
            rows.append({"type": "row", "width": "fill", "height": 44, "children": []})
        rows[-1]["children"].append(box(f"r{index}", width, height))
    return {"lumilang": 1, "id": "rounded", "classes": classes, "root": {"type": "col", "width": "fill", "height": "fill", "children": rows}}


def rounded(scratch):
    """An opaque rounded fill, flat or a plain ramp down, is the pixels the blend of every row gave: its whole stretch is written, its edges mixed at the same weights.
    The golden holds the hashes of the frames drawn before the row was written whole between its edges (RGB565 native); native and byte-swapped boards must draw it alike, the swapped one blending every row."""
    want = dict(line.split() for line in ROUNDED.read_text().splitlines())
    for name, ramp in (("flat", False), ("ramp", True)):
        doc = rounded_doc(ramp)
        if draw(scratch, doc, f"rounded_{name}", "240x240", "--color", "rgb565") != draw(scratch, doc, f"rounded_{name}_swapped", "240x240", "--color", "rgb565s"):
            fail(f"an opaque rounded {name} fill draws differently on a byte-swapped board, which blends every row")
        got = hashlib.sha256(png_rgb(scratch / f"rounded_{name}.png", 240, 240)).hexdigest()
        if got != want.get(name):
            fail(f"an opaque rounded {name} fill is not the pixels of the blended rows ({got[:12]}, golden {str(want.get(name))[:12]})")


def shapes_flat(scratch):
    """An image built without fills draws a shapes box's gradient-to as its near colour and says so: one warning and one ignored property."""
    cell = {"type": "box", "style": {"background-color": "#3a6ea5", "gradient-to": "#e0c070", "gradient-direction": "to-bottom"}, "at": {"x": 10, "y": 10}}
    doc = {"lumilang": 1, "id": "shapes_flat", "classes": {}, "root": {"type": "shapes", "width": 100, "height": 100, "children": [cell]}}
    executable = HERE / "render_harness" / "build" / "render_harness-fill0"
    build = subprocess.run([sys.executable, str(HERE / "render_harness" / "build.py"), "--fill", "0"], capture_output=True, text=True)
    if build.returncode or not executable.exists():
        return fail(f"render_harness --fill 0 does not build:\n{build.stderr[-400:]}")
    draw(scratch, doc, "shapes_flat", "240x240", executable=executable)
    run = subprocess.run([str(executable), "--doc", str(scratch / "shapes_flat.lumi.json"), "--size", "240x240", "--out", str(scratch / "shapes_flat.png"), "--verdict"],
                         capture_output=True, text=True)
    if run.returncode:
        return fail(f"shapes_flat: render_harness exit {run.returncode}")
    log = run.stdout + run.stderr
    verdict = next((json.loads(line.split(" ", 1)[1]) for line in log.splitlines() if line.startswith("@@VERDICT ")), {})
    if log.count("this panel has no ramp to draw") != 1 or verdict.get("ignored_props") != 1:
        fail(f"a shapes box's gradient-to on an image without fills is named {log.count('this panel has no ramp to draw')} times and counted {verdict.get('ignored_props')}; want 1 and 1")


COVER = HERE / "fixtures" / "cover"


def cover_made(scratch, overlay):
    """The kernel pixels the first draw of fixtures/cover's conic background makes under `overlay`, and the laid-out boxes."""
    name = f"cover_conic_{overlay}"
    dump = scratch / f"{name}.dump.json"
    run = subprocess.run([str(HARNESS), "--doc", str(COVER / f"{name}.lumi.json"), "--state", str(COVER / f"{name}.state.json"), "--size", "480x480", "--dpi", "150",
                          "--band", "51", "--counters", "--dump", str(dump), "--out", str(scratch / f"{name}.png")], capture_output=True, text=True)
    meter = next((json.loads(line.split(" ", 1)[1]) for line in run.stderr.splitlines() if line.startswith("@@PIXEL_METER ")), None)
    if run.returncode or not meter:
        fail(f"{name}: render_harness exit {run.returncode}, no pixel meter: {run.stderr[-300:]}")
        return None, []
    return meter["first"]["kernel"], json.loads(dump.read_text())["nodes"][3:]   # past the screen, the root and the background


def covers(scratch):
    """COVERS: what a costly fill leaves out under later boxes, counted by the pixel meter; the pictures are the bands' and the corpus's."""
    whole = 480 * 480
    made, boxes = cover_made(scratch, "rect")
    under = sum(box["w"] * box["h"] for box in boxes[:3])   # the three opaque boxes; none overlaps
    if made is not None and (len(boxes) < 3 or made != whole - under):
        fail(f"a conic fill under three opaque boxes makes {made} px; want {whole} less the boxes' {under}")
    made, boxes = cover_made(scratch, "rounded")
    if made is not None:   # a card of 6 mm (35 px) and a pill stated 50 mm, drawn at half its height: each hides its box less four corners
        radii = [35, boxes[1]["h"] // 2]
        under = sum(box["w"] * box["h"] - (4 - 3.14159) * radius * radius for box, radius in zip(boxes, radii))
        if not 0.95 * under <= whole - made <= under:
            fail(f"a conic fill under a rounded card and a pill leaves out {whole - made} px; want 95 % or more of the {under:.0f} they hide, and no more")
    for overlay in ("translucent", "faded", "hidden", "polygon"):
        made, _ = cover_made(scratch, overlay)
        if made is not None and made != whole:
            fail(f"a conic fill under a {overlay} overlay makes {made} px; want all {whole}: nothing there hides it as a box")


def main(name="test_paint", steps=None, kernel_step=None, doc=__doc__):
    parser = argparse.ArgumentParser(description=doc, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep")
    parser.add_argument("--write", action="store_true", help="replace the kernel golden")
    args = parser.parse_args()
    if not HARNESS.exists():
        sys.exit(f"{HARNESS} is not built: python3 lumilang/render_harness/build.py")
    (kernel_step or kernel)(args.write)
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(args.keep or scratch)
        scratch.mkdir(exist_ok=True)
        for step in steps or (bands, patched, ground, kinds, cached, ramp_bands, translucent, translucent_grounds, swapped, levels, mono, refused, rounded, shapes_flat, covers):
            step(scratch)
    print(f"{name}:", "FAILED" if FAILS else "ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
