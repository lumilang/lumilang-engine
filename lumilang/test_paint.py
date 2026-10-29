#!/usr/bin/env python3
# @req UI-134
"""A procedural fill is a function of its place in the box, so how LVGL slices the draw changes no pixel.

    python3 lumilang/test_paint.py [--keep DIR] [--write]

KERNEL: lumilang_paint_math.h's pixels, drawn whole and from other columns, hash to the committed golden
(fixtures/paint_kernel.golden; `--write` replaces it). BANDS: one document of every kind, rounded and translucent
ones too, renders to the same PNG in bands of 1, 7, 80 lines and whole, a label patched over a fill equals the same
frame built fresh, and a rounded fill under 1-line bands is the whole one. GROUND: the tree dump gives a label over a fill its near and far stop. DITHER: a 480 px ramp has no equal-mean run wider
than 6 px, and 15+ without it. LEVELS: an image built with LUMILANG_FILL 1 draws a pattern as its ramp, one built with 0 draws no fill. MONO: a 1-bit render holds two inks. REFUSE: a key out of range is refused by
lumilangcheck. Needs `python3 lumilang/render_harness/build.py`.
"""
from pathlib import Path
import argparse
import json
import sys
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "plugin" / "host" / "render"))
from render_test_util import png_rgb  # noqa: E402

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
    "ramp": {"background_color": "#1b2030", "gradient_to": "#8aa0c8", "gradient_direction": "to_bottom", "fill_dither": True},
    "glow": {"background_color": "#fff0b0", "gradient_to": "#101018", "gradient_shape": "radial"},
    "sweep": {"background_color": "#d03030", "gradient_via": "#e0d040", "gradient_to": "#3040d0", "gradient_shape": "conic", "fill_grain": 8, "fill_seed": 5},
    "lines": {"background_color": "#202830", "fill_pattern": "lines", "fill_color": "#c0c8d8", "fill_pitch": 6, "fill_level": 30, "fill_jitter": 30},
    "grid": {"background_color": "#202830", "fill_pattern": "grid", "fill_color": "#c0c8d8", "fill_pitch": 9, "fill_angle": 0},
    "metal": {"background_color": "#707478", "gradient_to": "#b0b4b8", "fill_pattern": "streaks", "fill_color": "#ffffff", "fill_pitch": 2, "fill_level": 50, "fill_seed": 3, "fill_angle": 0},
    "brushed": {"background_color": "#707478", "gradient_to": "#b0b4b8", "fill_pattern": "streaks", "fill_color": "#000000", "fill_pitch": 3, "fill_level": 40, "fill_angle": 90},
    "rings": {"background_color": "#303848", "gradient_to": "#101820", "gradient_shape": "radial", "fill_pattern": "rings", "fill_color": "#e0e8f0", "fill_pitch": 7, "fill_level": 20, "fill_alpha": 60},
    "spokes": {"background_color": "#1c1c28", "fill_pattern": "spokes", "fill_color": "#f0c850", "fill_count": 24, "fill_level": 30},
    "dots": {"background_color": "#1e3c32", "fill_pattern": "dots", "fill_color": "#c8e6d2", "fill_pitch": 8, "fill_level": 40},
    "dither": {"background_color": "#141414", "fill_pattern": "dither", "fill_color": "#e6e6e6", "fill_level": 50},
    "round": {"background_color": "#fff0b0", "gradient_to": "#101018", "gradient_shape": "radial", "border_radius": 40, "border_width": 3, "border_color": "#ffffff"},
    "faint": {"background_color": "#d03030", "gradient_to": "#3040d0", "gradient_shape": "conic", "background_opacity": 50, "border_radius": 24},
}


def every_kind():
    names = list(FILLS)
    rows = [{"type": "row", "width": "fill", "height": 61, "children": [box(name, 59, 59) for name in names[first:first + 4]]} for first in range(0, len(names), 4)]
    return {"lumilang": 1, "id": "fit", "classes": FILLS, "root": {"type": "col", "width": "fill", "height": "fill", "children": rows}}


def over_label():
    classes = {"back": {"background_color": "#202830", "gradient_to": "#8090b0", "gradient_shape": "radial", "fill_pattern": "lines", "fill_color": "#ffffff", "fill_alpha": 30}}
    label = {"type": "label", "text": {"$": "n"}, "reserve": "00000", "style": {"color": "#ffffff"}}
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
    flat["classes"] = {name: {"background_color": FILLS[name]["background_color"]} for name in FILLS}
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
    ramp = {"background_color": "#10181c", "gradient_to": "#305060", "gradient_direction": "to_right"}
    result = {}
    for name, cls in (("plain", ramp), ("dither", {**ramp, "fill_dither": True})):
        doc = {"lumilang": 1, "id": "b", "classes": {"f": cls}, "root": box("f", "fill", "fill")}
        draw(scratch, doc, f"ramp_{name}", f"{width}x16")
        result[name] = widest_band(png_rgb(scratch / f"ramp_{name}.png", width, 16), width, 16, 4)
    if result["dither"] > 6:
        fail(f"a dithered ramp has a band {result['dither']} px wide")
    if result["plain"] < 15:
        fail(f"the undithered ramp's band is {result['plain']} px: the measure sees no banding to cure")
    print(f"bands over 480 px: gradient_to alone {result['plain']} px, dithered {result['dither']} px")


RAMPS = ("ramp", "glow", "round")
PATTERN_KEYS = ("fill_pattern", "fill_color", "fill_pitch", "fill_level", "fill_angle", "fill_jitter", "fill_alpha", "fill_count")


def lacking(doc, keep):
    """The document as an image without patterns draws it: each pattern key and the conic shape gone, the fill kept."""
    out = json.loads(json.dumps(doc))
    for name, body in out["classes"].items():
        if name in keep:
            continue
        for key in PATTERN_KEYS:
            body.pop(key, None)
        if body.get("gradient_shape") == "conic":
            del body["gradient_shape"]
        body.setdefault("fill_seed", 0)   # still a fill, so still painted by the kernel
    return out


def levels(scratch):
    """An image built with LUMILANG_FILL 1 draws ramps as the full one does and the rest as its ramp; 0 draws none."""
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
                for key in ("gradient_shape", "gradient_via", "gradient_via_at", "fill_dither", "fill_grain", "fill_seed", *PATTERN_KEYS):
                    body.pop(key, None)
            if drawn != draw(scratch, flat, "level0_want", "240x240"):
                fail("an image built without fills does not draw a fill's node as its near colour and gradient_to")
    if drawn == full:
        fail("the fill levels draw the same")


def inks_of(scratch, doc):
    out = draw(scratch, doc, "mono", "240x240", "--theme-display", "mono", "--color", "i1")
    rgb = png_rgb(scratch / "mono.png", 240, 240)
    inks = {rgb[start:start + 3] for start in range(0, len(rgb), 3)}
    if not out or len(inks) > 2:
        fail(f"a 1-bit render holds {len(inks)} colours")


def mono(scratch):
    inks_of(scratch, every_kind())


def ground(scratch):
    doc = {"lumilang": 1, "id": "g", "classes": {"f": {"background_color": "#102030", "gradient_to": "#a0b0c0", "gradient_shape": "radial", "border_radius": 10}},
           "root": {"type": "box", "class": "f", "width": "fill", "height": "fill", "children": [{"type": "label", "id": "t", "text": "x"}]}}
    draw(scratch, doc, "ground", "240x240", "--dump", str(scratch / "ground.json"))
    dump = json.loads((scratch / "ground.json").read_text())
    nodes = dump["nodes"] if isinstance(dump, dict) else dump
    label = next((node for node in nodes if node.get("type") == "label"), {})
    if (label.get("bg"), label.get("bg2")) != ("#102030", "#a0b0c0"):
        fail(f"a label over a fill is graded on {label.get('bg')} and {label.get('bg2')}, not its two stops")


def refused(scratch):
    bad = {"lumilang": 1, "id": "r", "classes": {"f": {"background_color": "#000000", "gradient_to": "#ffffff", "fill_grain": 99}}, "root": box("f", 40, 40)}
    src = scratch / "bad.lumi.json"
    src.write_text(json.dumps(bad))
    run = subprocess.run([str(LUMILANGCHECK), str(src)], capture_output=True, text=True)
    if run.returncode == 0:
        fail("lumilangcheck accepts fill_grain 99")
    good = {**bad, "classes": {"f": {**bad["classes"]["f"], "fill_grain": 8}}}
    src.write_text(json.dumps(good))
    if subprocess.run([str(LUMILANGCHECK), str(src)], capture_output=True, text=True).returncode:
        fail("lumilangcheck refuses fill_grain 8")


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
        for step in steps or (bands, patched, ground, ramp_bands, levels, mono, refused):
            step(scratch)
    print(f"{name}:", "FAILED" if FAILS else "ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
