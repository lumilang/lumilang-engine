#!/usr/bin/env python3
# @req UI-137
"""A shadow is a function of its place, so how LVGL slices the draw changes no pixel; a node that states none draws as before.

    python3 lumilang/test_shadow.py [--keep DIR] [--write]

KERNEL: lumilang_shadow_math.h's alpha planes, drawn whole, from other columns and by the level path, hash to the committed golden
(fixtures/shadow_kernel.golden; `--write` replaces it). BANDS: one document of every kind (box, disc, pill, glow, a line's
capsule, a needle, a polygon's hull, shapes in a group, a label that states one) renders to the same PNG in bands of 1, 7, 80 lines
and whole, and a patch that moves a shadowed node, or swaps its class, equals the frame built fresh; a wide line moved between two frames is repainted with its shadow, as is one whose reach passes the 255 px a line keeps. WIDE: wide
cards, whose rows hold flat runs and share blocks, are the same in bands of 1, 7, 80 lines and whole, in rgb565, swapped and l8. INKED: on a 1-bit panel a wide half-opaque
shadow stays dithered. DEFAULT: a shadow of opacity 0 is the picture with no
shadow key, and a stated one is not. MONO: a 1-bit render holds two inks. REFUSE: lumilangcheck refuses a
shadow on ticks and a key out of range. LINES: a line's capsule is the same across and down and whole where its points sit on its
box's edge or a turn takes them past it, ticks and a polyline cast none and say so once. RANGE: a box past the kernel's range casts none and says so once. WITHOUT: an image built with LUMILANG_SHADOW 0 draws a document of no shadow the same
and refuses a shadowed one. Needs `python3 lumilang/render_harness/build.py`.
"""
from pathlib import Path
import json
import math
import sys
import subprocess

import test_paint as paint
from test_paint import box, draw, fail, inks_of
from render_test_util import png_rgb
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc, pick, read  # noqa: E402

HERE = Path(__file__).absolute().parent
HARNESS = paint.HARNESS
GOLDEN = HERE / "fixtures" / "shadow_kernel.golden"
LUMILANGCHECK = paint.LUMILANGCHECK


def kernel(write):
    paint.kernel(write, "test_shadow_kernel.c", GOLDEN, ("-I", str(HERE), "-I", str(HERE / "include")), ("-lm",))


SHADOWS = {
    "card": {"background-color": "#f4f6fa", "border-radius": 14, "shadow-y": 5, "shadow-blur": 9, "shadow-opacity": 45, "shadow-color": "#1c2433"},
    "disc": {"background-color": "#f4f6fa", "border-radius": 30, "shadow-x": 4, "shadow-y": 4, "shadow-blur": 6, "shadow-spread": 1, "shadow-color": "#202020"},
    "pill": {"background-color": "#f4f6fa", "border-radius": 12, "shadow-blur": 4, "shadow-color": "#000000", "shadow-opacity": 70},
    "glow": {"background-color": "#ffd060", "border-radius": 20, "shadow-blur": 14, "shadow-spread": 3, "shadow-color": "#ff9020", "shadow-opacity": 80},
    "tight": {"background-color": "#f4f6fa", "shadow-blur": 0, "shadow-x": 3, "shadow-y": 3, "shadow-color": "#000000"},
    "hand": {"fill-color": "#ffffff", "shadow-x": 5, "shadow-y": 5, "shadow-blur": 5, "shadow-opacity": 80, "shadow-color": "#000000"},
    "stroke": {"stroke-color": "#ffffff", "stroke-width": 4, "shadow-x": 3, "shadow-y": 4, "shadow-blur": 4, "shadow-color": "#000000"},
    "off": {"background-color": "#f4f6fa", "shadow-blur": 9, "shadow-y": 5, "shadow-opacity": 0},
}


def every_kind(moved=0):
    group = {"type": "shapes", "width": 110, "height": 100, "children": [
        {"type": "polygon", "at": [50 + moved, 50], "width": "100%", "height": "100%", "rotate": 40, "class": "hand",
         "points": [[52.25, 56.55], [53.45, 41], [50, 24.18], [46.55, 41], [47.75, 56.55]]},
        {"type": "line", "class": "stroke", "points": [[12, 80], [60, 90]]},
        {"type": "box", "class": "card", "at": [20, 24], "width": 28, "height": 22}]}
    needle = {"type": "line", "class": "stroke", "width": 60, "height": 60, "needle": {"length": 40, "from": 0, "to": 270, "value": 0.3}}
    label = {"type": "label", "class": "card", "text": "x", "style": {"color": "#102030"}}
    rows = [{"type": "row", "width": "fill", "height": 70, "gap": 14, "children": [box("card", 46 + moved, 46), box("disc", 60, 60), box("pill", 70, 24)]},
            {"type": "row", "width": "fill", "height": 70, "gap": 14, "children": [box("glow", 40, 40), box("tight", 40, 40), needle, label]},
            {"type": "row", "width": "fill", "height": 100, "gap": 14, "children": [group, box("off", 40, 40)]}]
    return {"lumilang": 1, "id": "shadows", "classes": SHADOWS,
            "root": {"type": "col", "width": "fill", "height": "fill", "gap": 6, "style": {"background-color": "#c8ccd4"}, "children": rows}}


def bands(scratch):
    doc = every_kind()
    for size in ("240x240", "320x240"):
        whole = draw(scratch, doc, f"whole{size}", size)
        if not whole:
            return
        for lines in (1, 7, 80):
            if draw(scratch, doc, f"band{lines}{size}", size, "--band", str(lines)) != whole:
                fail(f"a draw buffer of {lines} lines differs from the whole draw at {size}")
    plain = json.loads(json.dumps(doc))
    plain["classes"] = {name: {key: value for key, value in body.items() if not key.startswith("shadow-")} for name, body in SHADOWS.items()}
    if draw(scratch, plain, "plain", "240x240") == draw(scratch, doc, "whole240x240", "240x240"):
        fail("the shadows draw nothing")


def wide(scratch):
    """Wide shadowed cards (flat runs of 16+ columns, a box hiding the middle of a row, straight rows that fade) draw the same in bands of 1 line, which cannot share rows, as in bands of 7, 80 lines and whole, in each colour format."""
    classes = {"wide": {"background-color": "#f4f6fa", "border-radius": 18, "shadow-y": 6, "shadow-blur": 12, "shadow-opacity": 60, "shadow-color": "#101828"},
               "sharp": {"background-color": "#f4f6fa", "shadow-x": 5, "shadow-y": 5, "shadow-blur": 0, "shadow-color": "#000000"},
               "soft": {"background-color": "#f4f6fa", "border-radius": 0, "shadow-y": 6, "shadow-blur": 24, "shadow-opacity": 80, "shadow-color": "#101828"}}
    doc = {"lumilang": 1, "id": "wide", "classes": classes, "root": {"type": "col", "width": "fill", "height": "fill", "gap": 20,
           "style": {"background-color": "#c8ccd4"}, "children": [box("wide", 400, 60), box("sharp", 300, 30), box("wide", 450, 90), box("soft", 400, 60)]}}
    for color in ("rgb565", "rgb565s", "l8"):
        whole = draw(scratch, doc, f"wide_{color}", "480x320", "--color", color)
        if not whole:
            return
        for lines in (1, 7, 80):
            if draw(scratch, doc, f"wide_{color}_{lines}", "480x320", "--color", color, "--band", str(lines)) != whole:
                fail(f"wide shadows in bands of {lines} lines differ from the whole draw at {color}")
    plain = json.loads(json.dumps(doc))
    plain["classes"] = {name: {key: value for key, value in body.items() if not key.startswith("shadow-")} for name, body in classes.items()}
    if draw(scratch, plain, "wide_plain", "480x320") == draw(scratch, doc, "wide_rgb565", "480x320"):
        fail("the wide shadows draw nothing")


def inked(scratch):
    """On a 1-bit panel a half-opaque shadow's straight rows stay dithered: no flat run of it is filled as one span."""
    classes = {"card": {"background-color": "#ffffff", "shadow-y": 20, "shadow-blur": 0, "shadow-opacity": 50, "shadow-color": "#000000"}}
    doc = {"lumilang": 1, "id": "inked", "classes": classes, "root": {"type": "col", "width": "fill", "height": "fill",
           "style": {"background-color": "#ffffff"}, "children": [box("card", 300, 40)]}}
    if not draw(scratch, doc, "inked", "480x320", "--theme-display", "mono", "--color", "i1"):
        return
    rgb = png_rgb(scratch / "inked.png", 480, 320)
    pixels = [sum(rgb[start:start + 3]) for start in range(0, len(rgb), 3)]
    black = min(pixels)
    rows = ["".join("#" if pixel == black else "." for pixel in pixels[start:start + 480]) for start in range(0, len(pixels), 480)]
    dark, longest = sum(row.count("#") for row in rows), max(len(run) for row in rows for run in row.split("."))
    if dark < 1000 or longest >= 16:
        fail(f"a 1-bit shadow is not dithered: {dark} dark pixels, a dark run of {longest}")


def patched(scratch):
    (scratch / "seq.json").write_text(json.dumps([{"x": 0}, {"x": 20}]))
    (scratch / "last.json").write_text(json.dumps({"x": 20}))
    moved = json.loads(json.dumps(every_kind()))
    moved["root"]["children"][0]["children"][0]["width"] = calc("46 + x")
    for size, extra in (("240x240", ()), ("320x240", ("--band", "7"))):
        sequence = draw(scratch, moved, "p_seq", size, "--state", str(scratch / "seq.json"), *extra)
        last = draw(scratch, moved, "p_last", size, "--state", str(scratch / "last.json"), *extra)
        if not sequence or sequence != last:
            fail(f"a shadowed box patched to a new width at {size} is not the frame built fresh")
    group = json.loads(json.dumps(every_kind()))
    shapes = group["root"]["children"][2]["children"][0]["children"]
    shapes[0]["at"] = [calc("50 + x / 4"), 50]   # the hand, then the card, moved inside their group
    shapes[2]["at"] = [calc("20 + x / 2"), 24]
    sequence = draw(scratch, group, "g_seq", "240x240", "--state", str(scratch / "seq.json"), "--band", "7")
    last = draw(scratch, group, "g_last", "240x240", "--state", str(scratch / "last.json"), "--band", "7")
    if not sequence or sequence != last:
        fail("a shadowed shape moved inside its group is not the frame built fresh")


def repainted(scratch):
    """A line that casts, moved by a patch drawn in a frame of its own (--step-ms), is repainted as far as its shadow reaches, 255 px at most: the frame built fresh."""
    casts = {"wide": {"stroke-width": 13, "shadow-x": 12, "shadow-y": 12},
             "huge": {"stroke-width": 190, "shadow-x": 64, "shadow-y": 64, "shadow-blur": 64, "shadow-spread": 32}}   # a reach of 256 px
    line = {"type": "line", "class": "f", "width": 60, "height": 44, "at": [50, 50], "points": [[10, 50], [90, read("level")]]}
    (scratch / "repainted_seq.json").write_text(json.dumps([{"level": 20}, {"level": 80}]))
    (scratch / "repainted_last.json").write_text(json.dumps({"level": 80}))
    for name, cast in casts.items():
        classes = {"f": {"stroke-color": "#ffffff", **cast, "shadow-color": "#000000", "shadow-opacity": 100}}
        doc = {"lumilang": 1, "id": "repainted", "classes": classes, "root": {"type": "box", "width": "fill", "height": "fill", "children": [line]}}
        sequence = draw(scratch, doc, f"rp_seq_{name}", "240x240", "--state", str(scratch / "repainted_seq.json"), "--step-ms", "500", "--band", "7")
        last = draw(scratch, doc, f"rp_last_{name}", "240x240", "--state", str(scratch / "repainted_last.json"), "--band", "7")
        if not sequence or sequence != last:
            fail(f"a {name} shadowed line moved by a patch between two frames is not the frame built fresh")


def swapped(scratch):
    """A state that swaps the class a node wears takes its shadow away and gives it back."""
    classes = {"lit": {**SHADOWS["card"], "background-color": "#f4f6fa"}, "dim": {"background-color": "#f4f6fa", "border-radius": 14}}
    node = {"type": "box", "width": 90, "height": 90, "at": [50, 50], "class": [pick(read("on", eq=1), "lit", "dim")]}
    doc = {"lumilang": 1, "id": "swap", "classes": classes, "root": {"type": "box", "width": "fill", "height": "fill", "children": [node]}}
    for first, last in ((1, 0), (0, 1)):
        (scratch / "swap_seq.json").write_text(json.dumps([{"on": first}, {"on": last}]))
        (scratch / "swap_fresh.json").write_text(json.dumps({"on": last}))
        if draw(scratch, doc, "swap_a", "240x240", "--state", str(scratch / "swap_seq.json")) != draw(scratch, doc, "swap_b", "240x240", "--state", str(scratch / "swap_fresh.json")):
            fail(f"a class swapped from on={first} to on={last} is not the frame built fresh")
    (scratch / "swap_on.json").write_text(json.dumps({"on": 1}))
    (scratch / "swap_off.json").write_text(json.dumps({"on": 0}))
    if draw(scratch, doc, "swap_on", "240x240", "--state", str(scratch / "swap_on.json")) == draw(scratch, doc, "swap_off", "240x240", "--state", str(scratch / "swap_off.json")):
        fail("the class with a shadow draws what the one without does")


def defaults(scratch):
    classes = {"plain": {"background-color": "#f4f6fa", "border-radius": 14}, "off": {**SHADOWS["off"], "border-radius": 14}}
    plain = {"lumilang": 1, "id": "d", "classes": classes, "root": {"type": "col", "width": "fill", "height": "fill", "children": [box("plain", 60, 60)]}}
    off = json.loads(json.dumps(plain))
    off["root"]["children"] = [box("off", 60, 60)]
    if draw(scratch, plain, "d_plain", "240x240") != draw(scratch, off, "d_off", "240x240"):
        fail("a shadow of opacity 0 changes the picture")
    inline = json.loads(json.dumps(plain))   # no class states a shadow: the node's own style still does
    inline["root"]["children"] = [{**box("plain", 60, 60), "style": {"shadow-blur": 9, "shadow-y": 4}}]
    if draw(scratch, inline, "d_inline", "240x240") == draw(scratch, plain, "d_plain", "240x240"):
        fail("a shadow stated in a node's own style draws nothing")
    nine = json.loads(json.dumps(plain))
    nine["classes"]["plain"]["shadow-blur"] = 9
    if draw(scratch, nine, "d_nine", "240x240") == draw(scratch, plain, "d_plain", "240x240"):
        fail("a stated blur draws nothing")


def mono(scratch):
    inks_of(scratch, every_kind())


def refused(scratch):
    bad = {"lumilang": 1, "id": "r", "classes": {"f": {"background-color": "#000000", "shadow-blur": 99}}, "root": box("f", 40, 40)}
    src = scratch / "bad.lumi.json"
    src.write_text(json.dumps(bad))
    if subprocess.run([str(LUMILANGCHECK), str(src)], capture_output=True, text=True).returncode == 0:
        fail("lumilangcheck accepts shadow-blur 99")
    ticks = {"lumilang": 1, "id": "r", "classes": {"f": {"shadow-blur": 9}}, "root": {"type": "line", "class": "f", "width": 40, "height": 40,
             "ticks": {"count": 8, "inner": 30, "outer": 45}}}
    src.write_text(json.dumps(ticks))
    if subprocess.run([str(LUMILANGCHECK), str(src)], capture_output=True, text=True).returncode == 0:
        fail("lumilangcheck accepts a shadow on ticks")
    good = {**bad, "classes": {"f": {"background-color": "#000000", "shadow-blur": 9}}}
    src.write_text(json.dumps(good))
    if subprocess.run([str(LUMILANGCHECK), str(src)], capture_output=True, text=True).returncode:
        fail("lumilangcheck refuses shadow-blur 9")


def lines(scratch):
    """A line casts the capsule of its two points, as much sideways as down; ticks and a polyline cast none, said once; an outline of 16 points casts."""
    shadow = {"shadow-blur": 6, "shadow-color": "#000000", "shadow-opacity": 100}
    page = {"stroke-color": "#ffffff", "stroke-width": 4}

    def line_doc(extra, shadowed=True):
        node = {"type": "line", "class": "f", "width": 100, "height": 100, "at": [50, 50], **extra}
        return {"lumilang": 1, "id": "l", "classes": {"f": {**page, **shadow} if shadowed else page}, "root": {"type": "box", "width": "fill", "height": "fill", "children": [node]}}

    def rgb(name, points, shadowed=True):
        draw(scratch, line_doc({"points": points}, shadowed), name, "240x240")
        return png_rgb(scratch / f"{name}.png", 240, 240)

    forward = rgb("l_forward", [[20, 30], [80, 70]])
    if forward == rgb("l_plain", [[20, 30], [80, 70]], False):
        fail("a two-point line casts no shadow")
    across, down = rgb("l_across", [[20, 50], [80, 50]]), rgb("l_down", [[50, 20], [50, 80]])
    transposed = max(abs(across[(y * 240 + x) * 3 + channel] - down[(x * 240 + y) * 3 + channel]) for y in range(240) for x in range(240) for channel in range(3))
    if transposed > 3:   # the row kernels round alike to a few levels, not to the byte
        fail(f"a line across and the same line down are not each other's transpose (worst channel {transposed})")
    forms = {"ticks": {"ticks": {"count": 8, "inner": 30, "outer": 45}}, "polyline": {"points": [[10, 80], [50, 20], [90, 80]]}}
    for name, extra in forms.items():
        if draw(scratch, line_doc(extra), f"l_{name}", "240x240") != draw(scratch, line_doc(extra, False), f"l_{name}_plain", "240x240"):
            fail(f"a line of {name} casts a shadow")
    ring = [[50 + round(40 * math.cos(angle * math.pi / 8), 1), 50 + round(40 * math.sin(angle * math.pi / 8), 1)] for angle in range(16)]
    outline = line_doc({})
    outline["root"]["children"] = [{"type": "polygon", "class": "f", "width": 100, "height": 100, "at": [50, 50], "points": ring}]
    unshadowed = json.loads(json.dumps(outline))
    unshadowed["classes"]["f"] = page
    if draw(scratch, outline, "l_ring", "240x240") == draw(scratch, unshadowed, "l_ring_plain", "240x240"):
        fail("an outline of 16 points casts no shadow")
    (scratch / "l_said.lumi.json").write_text(json.dumps(line_doc(forms["polyline"])))
    said = subprocess.run([str(HARNESS), "--doc", str(scratch / "l_said.lumi.json"), "--size", "240x240", "--dpi", "150", "--band", "7", "--out", str(scratch / "l_said.png")],
                          capture_output=True, text=True)
    count = (said.stdout + said.stderr).count("draws none")
    if said.returncode or count != 1:
        fail(f"a polyline's shadow draw exits {said.returncode} and names it {count} times in bands, not once")


def room(scratch):
    """A line's capsule is whole where its points sit on its box's edge or a turn takes them past it: the pixels the same points draw from inside a larger box."""
    wide = {"f": {"stroke-color": "#ffffff", "stroke-width": 17, "shadow-x": 4, "shadow-y": 4, "shadow-color": "#000000", "shadow-opacity": 100}}
    for name, turn, edge, inside in (("across", {}, (40, 40, [[0, 50], [100, 50]]), (80, 40, [[25, 50], [75, 50]])), ("down", {}, (40, 40, [[50, 0], [50, 100]]), (40, 80, [[50, 25], [50, 75]])),
                                     ("turned", {"rotate": 90}, (70, 16, [[0, 50], [100, 50]]), (70, 70, [[0, 50], [100, 50]]))):   # on end, 27 px out of its flat box
        drawn = []
        for at, (width, height, points) in enumerate((edge, inside)):
            node = {"type": "line", "class": "f", "width": width, "height": height, "at": [50, 50], "points": points, **turn}
            drawn.append(draw(scratch, {"lumilang": 1, "id": "r", "classes": wide, "root": {"type": "box", "width": "fill", "height": "fill", "children": [node]}}, f"r_{name}{at}", "240x240"))
        if not drawn[0] or drawn[0] != drawn[1]:
            fail(f"a wide line {name}, its points on its box's edge or turned past it, casts another shadow than the same points inside a larger box")


def past_range(scratch):
    """A shadow past the kernel's range is not drawn, said once however many bands it crosses, and the node draws as with none."""
    card = {"background-color": "#f4f6fa"}
    long_row = {"type": "row", "class": "f", "at": [50, 50], "children": [{"type": "box", "width": 4096, "height": 20} for _ in range(3)]}

    def doc(shadowed):
        style = {**card, "shadow-blur": 6, "shadow-color": "#000000"} if shadowed else card
        return {"lumilang": 1, "id": "p", "classes": {"f": style}, "root": {"type": "box", "width": "fill", "height": "fill", "children": [long_row]}}

    if draw(scratch, doc(True), "p_long", "240x240") != draw(scratch, doc(False), "p_long_plain", "240x240"):
        fail("a shadow on a box past 11000 px is drawn")
    (scratch / "p_said.lumi.json").write_text(json.dumps(doc(True)))
    said = subprocess.run([str(HARNESS), "--doc", str(scratch / "p_said.lumi.json"), "--size", "240x240", "--dpi", "150", "--band", "7", "--out", str(scratch / "p_said.png")],
                          capture_output=True, text=True)
    count = (said.stdout + said.stderr).count("casts none")
    if said.returncode or count != 1:
        fail(f"a shadow past the range exits {said.returncode} and is named {count} times in bands, not once")


def without(scratch):
    """An image built without shadows draws a document of none as the full one does and refuses one stating any."""
    executable = HERE / "render_harness" / "build" / "render_harness-shadow0"
    build = subprocess.run([sys.executable, str(HERE / "render_harness" / "build.py"), "--shadow", "0"], capture_output=True, text=True)
    if build.returncode or not executable.exists():
        return fail(f"render_harness --shadow 0 does not build:\n{build.stderr[-400:]}")
    plain = {"lumilang": 1, "id": "w", "classes": {"plain": {"background-color": "#f4f6fa", "border-radius": 14}},
             "root": {"type": "col", "width": "fill", "height": "fill", "children": [box("plain", 60, 60)]}}
    if draw(scratch, plain, "w_full", "240x240") != draw(scratch, plain, "w_none", "240x240", executable=executable):
        fail("an image built without shadows draws a document of none differently")
    src = scratch / "w_shadowed.lumi.json"
    src.write_text(json.dumps(every_kind()))
    run = subprocess.run([str(executable), "--doc", str(src), "--size", "240x240", "--dpi", "150", "--out", str(scratch / "w_shadowed.png")],
                         capture_output=True, text=True)
    if run.returncode == 0 or "F182" not in run.stderr + run.stdout and "built without shadows" not in run.stderr + run.stdout:
        fail(f"an image built without shadows does not refuse a shadowed document (exit {run.returncode}): {run.stderr[-300:]}")


def main():
    return paint.main("test_shadow", (bands, wide, inked, patched, repainted, swapped, defaults, mono, refused, lines, room, past_range, without), kernel, __doc__)


if __name__ == "__main__":
    sys.exit(main())
