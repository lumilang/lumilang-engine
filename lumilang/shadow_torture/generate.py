#!/usr/bin/env python3
# @req UI-137
"""The documents of the shadow torture test, generated: every axis of UI-137's soft shadow swept to its edge and past it.

    python3 lumilang/shadow_torture/generate.py [--full] [--out DIR] [--list]

`cases(full)` is what lumilang/test_shadow_torture.py judges; `--out DIR` writes each case's document, its state steps and an
index (`cases.json`) so a finding is a file. The default is the small set CI runs; `--full` the whole sweep. Nothing here
is random: a sweep is the same documents on every run (the one pseudo-random axis, `mutations()`, is seeded).
"""
import argparse
import copy
import json
import math
import random
import sys
from dataclasses import dataclass
from pathlib import Path

import kind_table
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
sys.path.insert(0, str(ROOT / "tools"))
from lumilangvalues import calc, pick, read  # noqa: E402

PAGE, CARD, INK, LIT = "#c8ccd4", "#f4f6fa", "#1c2433", "#ffb84a"
BANDS = (1, 7, 24, 51, 80)   # draw-buffer lines: 1 and 7 odd, 24 the 240 round board's, 51 the 480x320's, 80 two of 40
# board: harness size, shape, dpi, extra harness arguments (the 1-bit board draws FULL: no bands)
BOARDS = {
    "round240": ("240x240", "round", 188, ()),
    "round466": ("466x466", "round", 300, ()),
    "rect320": ("320x240", "rect", 167, ()),
    "rect480": ("480x320", "rect", 165, ()),
    "mono": ("320x240", "rect", 167, ("--color", "i1", "--theme-display", "mono")),
    "tiny": ("128x64", "rect", 130, ()),
}
FIXED_BOARDS = tuple(BOARDS)   # the boards a random document is drawn on, whatever else is added to BOARDS later
# a shadow key's range (SPEC.md section 5): the schema's and the engine's
RANGES = {"shadow-x": (-64, 64), "shadow-y": (-64, 64), "shadow-blur": (0, 64), "shadow-spread": (-32, 32), "shadow-opacity": (0, 100)}


@dataclass
class Case:
    name: str
    axis: str
    doc: dict
    board: str = "rect320"
    full: bool = False                     # only in the full sweep
    bands: tuple = BANDS                   # the draw-buffer sizes compared with the whole draw; () for none
    states: list = None                    # state steps patched in order; the last is compared with a fresh load
    steps_each: bool = False               # every prefix of the steps, not only the whole
    ticks: tuple = ()                      # settle times (ms) drawn whole and banded
    visible: bool = None                   # the shadow shows (True), or the picture is the unshadowed one (False)
    translucent: bool = False              # the node lets the page through: nothing of the shadow under its box
    accept: bool = True                    # lumilangcheck accepts it (a key in its range, a form it takes), and the engine then holds nothing
    check: bool = True                     # lumilangcheck's and the engine's verdicts are judged against `accept`
    reach: bool = True                     # the picture differs from the unshadowed one only within the declared reach
    mono: bool = False                     # a 1-bit render holds two inks
    quiet: bool = False                    # the engine may take what lumilangcheck refuses without a word: every key's rule, not the shadow's
    note: str = ""
    pool: int = 0                          # an LVGL pool of this many bytes (--pool)
    unshadowed: dict = None                # a second document the last frame must equal (the unshadowed twin)
    harness: tuple = ()                    # more render_harness arguments
    scene: list = None                     # the overlap axis: the nodes in draw order, the picture composited from them is the reference (overlap.py)
    blend_tolerance: int = 0               # the most a channel of the picture may differ from that reference
    order_matters: bool = False            # the reference composed in the reverse draw order must NOT match: it can tell the order


def shadow(**keys):
    return {f"shadow-{key}": value for key, value in keys.items()}


def page(children, classes=None, **root):
    """The board filled by one page-coloured box `p`: the clip every child has."""
    body = {"type": "box", "id": "p", "width": "fill", "height": "fill", "style": {"background-color": PAGE}, "children": children, **root}
    return {"lumilang": 1, "id": "torture", **({"classes": classes} if classes else {}), "root": body}


def card(width=60, height=60, radius=14, at=(50, 50), kind="box", **keys):
    """One shadowed node `s` in the middle of the page; `keys` are the class's, shadow-* or not."""
    body = {"background-color": CARD, "border-radius": radius}
    body.update({key if key.startswith(("shadow-", "background-", "border-", "gradient-", "fill-")) else f"shadow-{key}": value for key, value in keys.items()})
    node = {"type": kind, "id": "s", "class": "f", "width": width, "height": height, "at": list(at)}
    if kind == "button":
        node["text"] = "OK"
    return page([kind_table.tidy_node(node, kind)], {"f": body})


def plain(doc):
    """The document with every shadow key taken out: the picture a shadow is judged against."""
    def strip(value):
        if isinstance(value, dict):
            return {key: strip(item) for key, item in value.items() if not str(key).startswith("shadow-")}
        if isinstance(value, list):
            return [strip(item) for item in value]
        return value
    return strip(doc)


TOKENS = ("bg", "surface-1", "surface-2", "surface-3", "outline", "muted", "fg", "accent", "on-accent", "accent-container", "on-accent-container", "ok", "warn", "danger",
          "heat", "cool", "water", "grass", "light", "shade")


def colour_ok(value):
    """A colour the schema takes: #rrggbb or a theme token."""
    return isinstance(value, str) and (value in TOKENS or (len(value) == 7 and value[0] == "#" and all(digit in "0123456789abcdefABCDEF" for digit in value[1:])))


def within_ranges(keys, dpi):
    """Whether every shadow key is inside the range SPEC.md section 5 states, a whole number, a blur in pixels or in millimetres that make up to 64 pixels at `dpi`."""
    for key, value in keys.items():
        if key == "shadow-color":
            if not colour_ok(value):
                return False
            continue
        low, high = RANGES[key]
        if isinstance(value, str) and key == "shadow-blur" and value.endswith("mm"):
            if round(float(value[:-2]) * dpi / 25.4) > high:
                return False
            continue
        if isinstance(value, bool) or not isinstance(value, int) or not low <= value <= high:
            return False
    return True


def style_keys(doc):
    return {key: value for key, value in doc["classes"]["f"].items() if key.startswith("shadow-")}


def swept(case, **more):
    """`case` with `accept` read off the shadow keys it states, against its board's dpi."""
    case.accept = within_ranges(style_keys(case.doc), BOARDS[case.board][2])
    for key, value in more.items():
        setattr(case, key, value)
    return case


# ------------------------------------------------------------------ parameters --

def symmetry(full):
    """Centred even shapes, no offset: a shadow that is its own mirror image."""
    out = []
    shapes = [(60, 60, 14, 8, 0), (60, 60, 30, 10, 3), (60, 40, 0, 0, 0), (60, 40, 20, 24, -4), (100, 20, 10, 30, 0), (2, 2, 1, 5, 0), (16, 16, 8, 64, 0), (118, 118, 20, 10, 0)]
    if full:
        shapes += [(width, height, radius, blur, spread) for width in (4, 30, 90, 200) for height in (4, 30, 90) for radius, blur, spread in ((0, 1, 0), (6, 12, 2), (200, 40, -6))]
    for width, height, radius, blur, spread in shapes:
        for board in (("rect320", "round240") if width == height else ("rect320",)):
            case = card(width, height, radius, **{"shadow-blur": blur}, **{"shadow-spread": spread}, **{"shadow-color": INK}, **{"shadow-opacity": 70})
            out.append(Case(f"symmetric_{width}x{height}_r{radius}_b{blur}_s{spread}_{board}", "symmetry", case, board=board, bands=(7,), full=(width, height, radius, blur, spread) not in shapes[:6]))
    return out


def blur_cases(full):
    blur_ci = (0, 1, 2, 10, 63, 64, 65, 200)
    blur_all = sorted(set(blur_ci) | set(range(0, 65, 4)) | {3, 5, 31, 32, 33, 66, 100, 127, 128, 255, 256, 1000, -1, -64, 1.5, 63.5})
    out = [swept(Case(f"blur_{blur}", "parameters", card(**{"shadow-blur": blur}, **{"shadow-y": 6}, **{"shadow-opacity": 60}, **{"shadow-color": INK}), full=blur not in blur_ci)) for blur in (blur_all if full else blur_ci)]
    for millimetres in ("0mm", "1mm", "3mm", "10mm", "11mm", "20mm") if full else ("1mm", "20mm"):
        for board in ("rect320", "round240"):
            out.append(swept(Case(f"blur_{millimetres}_{board}", "parameters", card(**{"shadow-blur": millimetres}, **{"shadow-y": 4}, **{"shadow-color": INK}), board=board, full=millimetres not in ("1mm", "20mm"))))
    return out


def spread_cases(full):
    edges = (-33, -32, 0, 32, 33)
    return [swept(Case(f"spread_{spread}", "parameters", card(**{"shadow-spread": spread}, **{"shadow-blur": 4}, **{"shadow-y": 3}, **{"shadow-color": INK}), full=spread not in edges))
            for spread in ((-33, -32, -30, -16, -1, 0, 1, 16, 32, 33, 100, -100) if full else edges)]


def offset_cases(full):
    edges = (-65, -64, 64, 65, 1000)
    return [swept(Case(f"offset_{offset}", "parameters", card(**{"shadow-x": offset}, **{"shadow-y": offset if isinstance(offset, int) else 0}, **{"shadow-blur": 6}, **{"shadow-color": INK}), full=offset not in edges))
            for offset in ((-65, -64, -1, 0, 1, 63, 64, 65, 100, 1000, -1000, 0.5) if full else edges)]


def opacity_cases(full):
    out = []
    for opacity in ((0, 1, 2, 50, 99, 100, 101, 200, -1, 1000) if full else (0, 1, 100, 101)):
        case = swept(Case(f"opacity_{opacity}", "parameters", card(**{"shadow-opacity": opacity}, **{"shadow-y": 5}, **{"shadow-blur": 6}, **{"shadow-color": INK}), full=opacity not in (0, 1, 100, 101)))
        case.visible = False if opacity <= 0 else None
        if opacity == 0:
            case.unshadowed = plain(case.doc)
        out.append(case)
    return out


def vanish_cases(full):
    """A vanishing shadow: spread past minus half the shape, with the offset that takes it out from under the box."""
    return [swept(Case(f"vanish_{spread}_blur{blur}", "parameters", card(**{"shadow-spread": spread}, **{"shadow-blur": blur}, **{"shadow-x": 40}, **{"shadow-color": INK}, **{"shadow-opacity": 100}),
                       full=spread not in (-30, -31) or blur not in (0, 2)))
            for spread in (-28, -29, -30, -31, -32) for blur in ((0, 1, 2, 10) if full else (0, 2))]


def colour_cases(full):
    """The colour's spellings: the schema's two, and the forms it refuses (the engine takes those as it takes any colour it has no name for)."""
    colours = {"hex": INK, "hex_upper": INK.upper(), "hex_short": "#123", "hex_alpha": INK + "80", "token_fg": "fg", "token_accent": "accent", "token_unknown": "red",
               "transparent": "transparent", "page": PAGE, "bound": read("c"), "empty": "", "number": 255}
    out = []
    for name, colour in colours.items():
        case = Case(f"colour_{name}", "parameters", card(**{"shadow-y": 6}, **{"shadow-blur": 6}, **{"shadow-opacity": 80}, **{"shadow-color": colour}), full=name not in ("hex", "transparent", "page", "hex_short", "token_fg"))
        case.accept = name in ("hex", "hex_upper", "token_fg", "token_accent", "page")
        case.quiet = not case.accept
        case.visible = False if name == "page" else None
        out.append(case)
    return out


def ink_cases(full):
    return [Case(f"ink_{colour[1:]}", "parameters", card(**{"shadow-y": 5}, **{"shadow-x": 5}, **{"shadow-blur": 8}, **{"shadow-opacity": 70}, **{"shadow-color": colour}), board="mono", bands=(), full=colour not in (INK, "#ffffff"))
            for colour in ((INK, "#ffffff", "#808080", PAGE, CARD) if full else (INK, "#ffffff", PAGE))]


def parameters(full):
    return [case for build in (blur_cases, spread_cases, offset_cases, opacity_cases, vanish_cases, colour_cases, ink_cases) for case in build(full)]


# ---------------------------------------------------------------------- shapes --

def box_shapes(full):
    out = []
    glow = {"shadow-blur": 8, "shadow-y": 4, "shadow-color": INK, "shadow-opacity": 70}
    sizes = [("r0", 60, 60, 0), ("r7", 60, 60, 7), ("half", 60, 60, 30), ("over_half", 60, 60, 31), ("r4096", 60, 60, 4096),
             ("wide_pill", 120, 20, 10), ("wide_over", 120, 20, 40), ("tall", 20, 120, 9), ("one_px", 1, 1, 0), ("two_by_one", 2, 1, 0),
             ("zero", 0, 0, 0), ("zero_wide", 0, 40, 0), ("zero_tall", 40, 0, 0), ("three", 3, 3, 1),
             ("board", 320, 240, 20), ("past_board", 600, 500, 20), ("huge", 4096, 4096, 40), ("huge_r4096", 4096, 4096, 4096), ("very_wide", 4096, 8, 4)]
    keep = {"r0", "over_half", "one_px", "zero", "huge", "past_board", "half"}
    for name, width, height, radius in sizes:
        out.append(Case(f"box_{name}", "shapes", card(width, height, radius, **glow), accept=radius <= 512, quiet=radius > 512, full=name not in keep))
    for name, width, height, radius in (("round240_huge", 4096, 4096, 120), ("round240_past", 400, 400, 30)):
        out.append(Case(f"box_{name}", "shapes", card(width, height, radius, **glow), board="round240", full=name != "round240_huge"))
    for kind in ("button", "label", "arc", "scale", "row", "col", "bar", "slider", "toggle", "spacer"):
        doc = card(60, 36, 10, **glow, kind=kind) if kind not in ("label", "row", "col") else card(60, 36, 10, **glow)
        case = Case(f"kind_{kind}", "shapes", doc, full=kind not in ("button", "label", "arc"))
        if kind == "label":
            case.doc["root"]["children"][0].pop("width")   # content-sized, as in drift: the case under test
            case.doc["root"]["children"][0].pop("height")
            case.doc["root"]["children"][0].update({"type": "label", "text": "Shadow"})
        elif kind in ("row", "col"):
            case.doc["root"]["children"][0]["type"] = kind
        out.append(case)
    out.append(Case("kind_image", "shapes", page([{"type": "image", "id": "s", "class": "f", "src": "play", "alt": "play", "width": 32, "height": 32, "at": [50, 50]}],
                                                  {"f": {"background-color": CARD, "border-radius": 8, **glow}}), full=True))
    return out


def lines_and_polygons(full):
    out = []
    stroke = {"stroke-color": CARD, "stroke-width": 5, "shadow-x": 3, "shadow-y": 4, "shadow-blur": 5, "shadow-opacity": 70, "shadow-color": INK}

    def line(points, width=100, height=100, **more):
        node = {"type": "line", "id": "s", "class": "f", "width": width, "height": height, "at": [50, 50], "points": points, **more}
        return page([node], {"f": dict(stroke)})

    def polygon(points, width=100, height=100, **more):
        node = {"type": "polygon", "id": "s", "class": "f", "width": width, "height": height, "at": [50, 50], "points": points, **more}
        return page([node], {"f": {"fill-color": CARD, "shadow-x": 3, "shadow-y": 4, "shadow-blur": 5, "shadow-opacity": 70, "shadow-color": INK}})

    out.append(Case("line_two", "shapes", line([[10, 80], [90, 20]])))
    out.append(Case("line_one_point", "shapes", line([[50, 50]]), accept=False, quiet=True, full=True))
    out.append(Case("line_same_two", "shapes", line([[50, 50], [50, 50]]), full=True))
    out.append(Case("line_horizontal", "shapes", line([[0, 50], [100, 50]]), full=True))
    out.append(Case("line_vertical", "shapes", line([[50, 0], [50, 100]]), full=True))
    out.append(Case("line_diagonal_4096", "shapes", line([[0, 0], [100, 100]], 4096, 4096)))
    out.append(Case("line_4096_horizontal", "shapes", line([[0, 50], [100, 50]], 4096, 8), full=True))
    out.append(Case("polygon_4096", "shapes", polygon([[0, 0], [100, 30], [60, 100]], 4096, 4096), full=True))
    out.append(Case("polygon_4096_thin", "shapes", polygon([[0, 0], [100, 100], [100, 98]], 4096, 4096)))
    corner = {"type": "polygon", "id": "s", "class": "f", "width": 4096, "height": 4096, "points": [[100, 0], [0, 0], [100, 100]]}   # no `at`: the box's corner is the board's
    out.append(Case("polygon_4096_corner", "shapes", page([corner], {"f": {"fill-color": CARD, "shadow-x": 3, "shadow-y": 4, "shadow-blur": 5, "shadow-opacity": 70, "shadow-color": INK}})))
    out.append(Case("line_wide_stroke", "shapes", page([{"type": "line", "id": "s", "class": "f", "width": 200, "height": 100, "at": [50, 50], "points": [[10, 50], [90, 50]]}],
                                                          {"f": {**stroke, "stroke-width": 60}}), full=True))
    out.append(Case("line_three_refused", "shapes", line([[10, 80], [50, 20], [90, 80]]), accept=False, note="a polyline casts none: lumilangcheck refuses"))
    out.append(Case("line_ticks_refused", "shapes", page([{"type": "line", "id": "s", "class": "f", "width": 100, "height": 100, "at": [50, 50],
                                                          "ticks": {"count": 8, "inner": 30, "outer": 45}}], {"f": dict(stroke)}), accept=False, quiet=True,
                    note="lumilangcheck refuses a shadow on ticks; the panel is sent them lowered to lines, which cast one"))
    out.append(Case("needle", "shapes", page([{"type": "line", "id": "s", "class": "f", "width": 120, "height": 120, "at": [50, 50],
                                               "needle": {"length": 50, "from": 0, "to": 270, "value": 0.3}}], {"f": dict(stroke)})))
    for count in (3, 4, 8, 15, 16):
        ring = [[50 + 40 * math.cos(2 * math.pi * index / count), 50 + 40 * math.sin(2 * math.pi * index / count)] for index in range(count)]
        out.append(Case(f"polygon_convex_{count}", "shapes", polygon([[round(x, 2), round(y, 2)] for x, y in ring]), full=count not in (3, 16)))
    shapes = {"arrow": [[50, 5], [95, 60], [60, 60], [60, 95], [40, 95], [40, 60], [5, 60]],
              "star": [[50, 2], [61, 35], [98, 38], [69, 59], [79, 95], [50, 74], [21, 95], [31, 59], [2, 38], [39, 35]],
              "dart": [[10, 90], [50, 10], [90, 90], [50, 60]],
              "collinear": [[10, 50], [50, 50], [90, 50]],
              "collinear_diagonal": [[10, 10], [50, 50], [90, 90]],
              "duplicates": [[50, 50], [50, 50], [50, 50]],
              "two_same": [[20, 20], [20, 20], [80, 80]],
              "sliver": [[10, 50], [90, 50], [50, 50.1]],
              "bowtie": [[10, 10], [90, 90], [90, 10], [10, 90]],
              "square_with_midpoints": [[10, 10], [50, 10], [90, 10], [90, 50], [90, 90], [50, 90], [10, 90], [10, 50]],
              "repeated_vertex": [[10, 10], [90, 10], [90, 10], [90, 90], [10, 90]],
              "outside_box": [[-50, -50], [150, 20], [20, 150]],   # points are 0 to 100 of the box
              "one": [[50, 50]], "two": [[10, 10], [90, 90]]}
    for name, points in shapes.items():
        out.append(Case(f"polygon_{name}", "shapes", polygon(points), accept=name not in ("outside_box", "one", "two"), quiet=name in ("outside_box", "one", "two"), full=name not in ("arrow", "collinear", "duplicates", "star", "outside_box")))
    for count in (16, 17, 32, 64, 65, 128, 129):
        blocks = [{"repeat": {"count": min(16, count - first), "x": calc(f"50 + 40 * cos(({first} + i) * 360 / {count})"), "y": calc(f"50 + 40 * sin(({first} + i) * 360 / {count})")}}
                  for first in range(0, count, 16)]
        out.append(Case(f"polygon_points_{count}", "shapes", polygon(blocks), accept=count <= 16, quiet=count > 16, full=count not in (17, 64), note="more points than a hull takes: no shadow, named once"))
    out.append(Case("polygon_rotated", "shapes", polygon([[50, 10], [90, 90], [10, 90]], rotate=33), full=False))
    for angle in range(0, 360, 45 if full else 120):
        out.append(Case(f"polygon_turn_{angle}", "shapes", polygon([[50, 10], [90, 90], [10, 90]], rotate=angle), full=angle not in (0, 120, 240)))
    for angle in ((0, 30, 90, 135, 200, 359, 360, 720, -45) if full else (30,)):
        out.append(Case(f"line_turn_{angle}", "shapes", line([[10, 50], [90, 50]], rotate=angle), full=angle != 30))
    return out


def shape_repeats(count, shape):
    """`count` copies of `shape` in a group: rows of 127 as a grid of repeats (`r` the row, `i` the column) and a last row."""
    rows, rest = divmod(count, 127)
    kids = []
    if rows:
        kids.append({"type": "repeat", "as": "r", "count": rows, "children": [{"type": "repeat", "count": 127, "children": [
            {**shape, "at": [calc("3 + 94 * i / 127"), calc(f"3 + 88 * r / {rows}")]}]}]})
    if rest:
        kids.append({"type": "repeat", "count": rest, "children": [{**shape, "at": [calc(f"3 + 94 * i / {rest}"), 96]}]})
    return kids


def groups(full):
    """Shapes groups: a shadow on a shape, many of them, a repeat's hundreds, the six a group takes, a nest."""
    out = []

    def group(children, classes, width=200, height=200, **more):
        return page([{"type": "shapes", "id": "s", "width": width, "height": height, "at": [50, 50], "children": children, **more}], classes)

    soft = {"background-color": CARD, "border-radius": 6, "shadow-blur": 4, "shadow-y": 2, "shadow-opacity": 60, "shadow-color": INK}
    out.append(Case("group_box", "groups", group([{"type": "box", "class": "f", "at": [50, 50], "width": 40, "height": 40}], {"f": soft})))
    out.append(Case("group_polygon", "groups", group([{"type": "polygon", "class": "f", "points": [[50, 10], [90, 90], [10, 90]]}], {"f": {"fill-color": CARD, **{key: value for key, value in soft.items() if key.startswith("shadow")}}})))
    out.append(Case("group_line", "groups", group([{"type": "line", "class": "f", "points": [[10, 50], [90, 50]]}], {"f": {"stroke-color": CARD, "stroke-width": 4, **{key: value for key, value in soft.items() if key.startswith("shadow")}}})))
    out.append(Case("group_label", "groups", group([{"type": "label", "class": "f", "text": "x", "at": [50, 50]}], {"f": soft}), full=True))
    for count in (1, 5, 6, 7, 8, 12):
        classes = {f"c{index}": {**soft, "shadow-blur": 2 + index, "shadow-y": 1 + index, "shadow-opacity": 30 + 3 * index} for index in range(count)}
        children = [{"type": "box", "class": f"c{index}", "at": [20 + 30 * (index % 3), 14 + 24 * (index // 3)], "width": 20, "height": 20} for index in range(count)]
        out.append(Case(f"group_distinct_{count}", "groups", group(children, classes), full=count not in (6, 7), note="a group takes six different shadows"))
    for count in (1, 8, 64, 127, 508, 1000, 1024, 1025, 2000):
        shape = {"type": "box", "class": "f", "width": 6, "height": 6}
        out.append(Case(f"group_repeat_{count}", "groups", group(shape_repeats(count, shape), {"f": {**soft, "border-radius": 2, "shadow-blur": 2, "shadow-y": 1}}, 300, 220),
                        accept=count <= 1024, full=count not in (8, 127, 1024, 1025), bands=BANDS if count <= 1025 else (7,), note="a group holds 1024 shapes"))
    # the nest: shadows in a box in a box
    nest = {"type": "box", "class": "f", "width": 180, "height": 160, "at": [50, 50], "children": [
        {"type": "box", "class": "g", "width": 120, "height": 100, "at": [50, 50], "children": [
            {"type": "box", "class": "h", "width": 60, "height": 50, "at": [50, 50]}]}]}
    out.append(Case("nest_boxes", "groups", page([nest], {"f": {**soft, "shadow-blur": 12, "shadow-y": 8}, "g": {**soft, "background-color": "#dfe4ee", "shadow-blur": 8, "shadow-y": 5},
                                                         "h": {**soft, "background-color": "#ffffff", "shadow-blur": 4}}), reach=False))
    nested_group = group([{"type": "box", "class": "f", "at": [30, 30], "width": 30, "height": 30}], {"f": soft}, 120, 120)
    inner = nested_group["root"]["children"][0]
    out.append(Case("nest_group_in_card", "groups", page([{"type": "box", "class": "c", "width": 200, "height": 170, "at": [50, 50], "children": [inner]}],
                                                         {"c": {**soft, "shadow-blur": 10, "shadow-y": 6}, "f": soft}), reach=False))
    return out


def node_kinds(full):
    """Hidden, translucent and zero-opacity nodes, a label's shadow, a deep tree."""
    out = []
    base = {"background-color": CARD, "border-radius": 14, "shadow-blur": 8, "shadow-y": 5, "shadow-opacity": 70, "shadow-color": INK}
    hidden = card(**{"shadow-blur": 8}, **{"shadow-y": 5}, **{"shadow-color": INK})
    hidden["root"]["children"][0]["hidden"] = True
    out.append(Case("hidden", "shapes", hidden, visible=False, unshadowed=plain(hidden)))
    zero = card(**{"shadow-blur": 8}, **{"shadow-y": 5}, **{"shadow-color": INK})
    zero["classes"]["f"]["opacity"] = 0
    out.append(Case("node_opacity_0", "shapes", zero, note="a node's opacity 0 hides its shadow too"))
    half = card(**{"shadow-blur": 8}, **{"shadow-y": 5}, **{"shadow-color": INK})
    half["classes"]["f"]["opacity"] = 50
    out.append(Case("node_opacity_50", "shapes", half, full=True))
    faint = card(**{"shadow-blur": 8}, **{"shadow-y": 5}, **{"shadow-color": INK})
    faint["classes"]["f"]["background-opacity"] = 0
    out.append(Case("background_opacity_0", "shapes", faint, translucent=True, full=True))
    ghost = card(**{"shadow-blur": 8}, **{"shadow-y": 5}, **{"shadow-color": INK})
    ghost["classes"]["f"]["background-opacity"] = 50
    out.append(Case("background_opacity_50", "shapes", ghost, translucent=True))
    bordered = card(**{"shadow-blur": 8}, **{"shadow-y": 5}, **{"shadow-color": INK}, **{"border-width": 6}, **{"border-color": "#202020"})
    out.append(Case("border_6", "shapes", bordered, full=True))
    depth = 12 if full else 8
    node = {"type": "box", "id": "s", "class": "f", "width": 40, "height": 40, "at": [50, 50]}
    for _ in range(depth):
        node = {"type": "box", "class": "f", "width": 300, "height": 220, "at": [50, 50], "children": [node]}
    out.append(Case("deep_tree", "shapes", page([node], {"f": {**base, "shadow-blur": 3, "shadow-y": 1}}), reach=False))
    return out


# --------------------------------------------------------------------- context --

def contexts(full):
    out = []
    glow = {"shadow-blur": 14, "shadow-y": 8, "shadow-color": INK, "shadow-opacity": 70}
    soft = {"background-color": CARD, "border-radius": 14, **glow}

    # a parent that clips: a smaller box, the shadow reaching past it
    for name, size in (("room", 200), ("tight", 70), ("exact", 60), ("smaller", 40)):
        parent = {"type": "box", "id": "q", "width": size, "height": size, "at": [50, 50], "style": {"background-color": "#aab0bc", "border-radius": 0},
                  "children": [{"type": "box", "id": "s", "class": "f", "width": 60, "height": 60, "at": [50, 50]}]}
        out.append(Case(f"clip_parent_{name}", "context", page([parent], {"f": soft}), full=name == "smaller"))
    for name, at in (("top_left", (0, 0)), ("bottom_right", (100, 100)), ("top_edge", (50, 0)), ("right_edge", (100, 50)), ("beyond", (100, 100))):
        for board in ("rect320", "round240") if full else ("round240",):
            out.append(Case(f"edge_{name}_{board}", "context", card(60, 60, 14, at=at, **glow), board=board, full=full and name == "beyond"))
    out.append(Case("round_corner", "context", card(40, 40, 8, at=(8, 8), **{"shadow-blur": 30}, **{"shadow-x": -20}, **{"shadow-y": -20}, **{"shadow-color": INK}, **{"shadow-opacity": 100}), board="round240"))
    scroller = {"type": "col", "id": "q", "width": 160, "height": 120, "at": [50, 50], "scroll": "y", "gap": 8, "padding": 6, "style": {"background-color": "#aab0bc"},
                "children": [{"type": "box", "class": "f", "width": "fill", "height": 40} for _ in range(6)]}
    out.append(Case("scroll_container", "context", page([scroller], {"f": soft})))
    scrolled = copy.deepcopy(scroller)
    scrolled["scroll-snap"] = "child"
    out.append(Case("scroll-snap", "context", page([scrolled], {"f": soft}), full=True))
    cached = {"type": "box", "id": "q", "cache": True, "width": 200, "height": 160, "at": [50, 50], "style": {"background-color": "#aab0bc"},
              "children": [{"type": "box", "id": "s", "class": "f", "width": 60, "height": 60, "at": [50, 50]}]}
    out.append(Case("cache_surface", "context", page([cached], {"f": soft})))
    casting = copy.deepcopy(cached)
    casting["style"] = {"background-color": "#aab0bc", "shadow-blur": 10, "shadow-y": 6}
    out.append(Case("cache_surface_casting", "context", page([casting], {"f": soft}), full=True))
    cached_group = {"type": "shapes", "id": "q", "cache": True, "width": 200, "height": 160, "at": [50, 50], "style": {"background-color": "#aab0bc"},
                    "children": [{"type": "box", "class": "f", "at": [50, 50], "width": 60, "height": 60}]}
    out.append(Case("cache_shapes", "context", page([cached_group], {"f": soft}), full=True))
    # under and over siblings, and cards whose shadows overlap
    over = [{"type": "box", "id": "s", "class": "f", "width": 80, "height": 80, "at": [45, 45]}, {"type": "box", "class": "o", "width": 80, "height": 80, "at": [58, 58]}]
    out.append(Case("sibling_over", "context", page(over, {"f": soft, "o": {"background-color": "#7b8ca8", "border-radius": 14}})))
    under = [{"type": "box", "class": "o", "width": 120, "height": 120, "at": [50, 50]}, {"type": "box", "id": "s", "class": "f", "width": 60, "height": 60, "at": [50, 50]}]
    out.append(Case("sibling_under", "context", page(under, {"f": soft, "o": {"background-color": "#7b8ca8", "border-radius": 14}}), full=True))
    for count in ((3, 12, 40) if full else (3, 12)):
        cards = [{"type": "box", "class": "f", "width": 64, "height": 64, "at": [round(10 + 80 * ((index * 7) % count) / count, 2), round(12 + 76 * ((index * 5) % count) / count, 2)]} for index in range(count)]
        out.append(Case(f"overlap_{count}", "context", page(cards, {"f": soft}), full=count == 40, note="shadows of overlapping cards: each over the one below"))
    # the board classes, every one drawn whole and banded
    for board in BOARDS:
        case = Case(f"board_{board}", "context", card(60, 60, 14, **glow), board=board, bands=BANDS if board != "mono" else (), full=board in ("tiny", "round466"))
        out.append(case)
    out.append(Case("board_tiny_big", "context", card(40, 30, 6, **{"shadow-blur": 64}, **{"shadow-y": 30}, **{"shadow-color": INK}), board="tiny", full=True))
    return out


# -------------------------------------------------------------------- dynamics --

def dynamics(full):
    out = []
    base = {"background-color": CARD, "border-radius": 14, "shadow-blur": 10, "shadow-y": 6, "shadow-opacity": 60, "shadow-color": INK}

    def moving(width_expression=None, at=None, **more):
        node = {"type": "box", "id": "s", "class": "f", "width": width_expression or 60, "height": 60, "at": at or [50, 50], **more}
        return page([node], {"f": base})

    moves = [{"x": 0}, {"x": 20}, {"x": 40}, {"x": 5}, {"x": 60}]
    out.append(Case("patch_resize", "dynamics", moving(calc("40 + x")), states=moves, steps_each=True))
    out.append(Case("patch_move", "dynamics", moving(at=[calc("20 + x"), 50]), states=moves, steps_each=True))
    out.append(Case("patch_move_xy", "dynamics", moving(at=[calc("20 + x"), calc("20 + x * 0.5")]), states=moves, steps_each=True, board="round240"))
    out.append(Case("patch_move_banded", "dynamics", moving(at=[calc("20 + x"), 50]), states=moves, bands=(1, 7), harness=("--band", "7"), full=True))
    out.append(Case("patch_move_far", "dynamics", moving(at=[calc("x"), 50]), states=[{"x": 0}, {"x": 100}, {"x": 0}, {"x": 100}], steps_each=True, full=True))
    # a state-picked class: none, some and back, and the swap that removes a shadow leaves no residue
    classes = {"lit": base, "dim": {"background-color": CARD, "border-radius": 14}, "glow": {**base, "shadow-blur": 30, "shadow-spread": 4, "shadow-y": 0, "shadow-color": LIT, "shadow-opacity": 90}}
    swap = page([{"type": "box", "id": "s", "class": [pick(read("mode", eq=1), "lit", pick(read("mode", eq=2), "glow", "dim"))], "width": 70, "height": 70, "at": [50, 50]}], classes)
    out.append(Case("class_none_some_none", "dynamics", swap, states=[{"mode": 0}, {"mode": 1}, {"mode": 0}], steps_each=True, unshadowed=plain(swap)))
    out.append(Case("class_some_none_some", "dynamics", swap, states=[{"mode": 1}, {"mode": 0}, {"mode": 1}], steps_each=True))
    out.append(Case("class_three_ways", "dynamics", swap, states=[{"mode": 0}, {"mode": 2}, {"mode": 1}, {"mode": 0}, {"mode": 2}], steps_each=True, full=True))
    out.append(Case("class_removed_residue", "dynamics", swap, states=[{"mode": 2}, {"mode": 0}], unshadowed=plain(swap), note="no residue of the removed glow"))
    # a key bound to state: lumilangcheck refuses, the engine takes the key's default
    for key, value in (("shadow-blur", read("x")), ("shadow-y", calc("x")), ("shadow-opacity", read("x")), ("shadow-color", read("x"))):
        doc = card(**{"shadow-y": 4}, **{"shadow-blur": 8}, **{"shadow-color": INK})
        doc["classes"]["f"][key] = value
        out.append(Case(f"bound_{key}", "dynamics", doc, states=[{"x": 5}, {"x": 20}], accept=False, note="a shadow key is not bindable (DEC-234)", full=key != "shadow-blur"))
    # a hand over a dial, the hand turning with its shadow
    hand = {"type": "polygon", "class": "hand", "points": [[52, 56], [53, 40], [50, 18], [47, 40], [48, 56]], "rotate": calc("a")}
    dial = {"type": "box", "class": "dial", "at": [50, 50], "width": 130, "height": 130}
    group = {"type": "shapes", "id": "s", "width": 140, "height": 140, "at": [50, 50], "children": [hand]}
    over = page([dial, group], {"dial": {"background-color": "#e8ebf2", "border-radius": 65, "border-width": 3, "border-color": "#8890a0"},
                                "hand": {"fill-color": "#243050", "shadow-x": 4, "shadow-y": 5, "shadow-blur": 5, "shadow-opacity": 60, "shadow-color": INK}})
    out.append(Case("hand_over_dial", "dynamics", over, states=[{"a": 0}, {"a": 30}, {"a": 95}, {"a": 200}, {"a": 359}], steps_each=True, board="round240"))
    out.append(Case("hand_over_dial_banded", "dynamics", over, states=[{"a": 0}, {"a": 30}, {"a": 95}], harness=("--band", "24"), board="round240", full=True))
    # animation: a node moving on the clock, drawn at 30 fps ticks
    clock = page([{"type": "shapes", "id": "s", "width": "fill", "height": 100, "at": [50, 50], "children": [
        {"type": "box", "class": "f", "width": 50, "height": 50, "at": [calc("15 + wrap(g.uptime / 40, 70)"), 50]}]}], {"f": base})
    out.append(Case("tick_move", "dynamics", clock, ticks=(0, 33, 66, 100, 500, 1000) if full else (33, 100, 1000), bands=(7, 24)))
    spin = {"type": "shapes", "id": "s", "width": 140, "height": 140, "at": [50, 50], "children": [
        {"type": "polygon", "class": "hand", "points": [[52, 56], [53, 40], [50, 18], [47, 40], [48, 56]], "rotate": calc("g.uptime * 0.1")}]}
    out.append(Case("tick_hand", "dynamics", page([spin], {"hand": {"fill-color": "#ffffff", "shadow-x": 4, "shadow-y": 5, "shadow-blur": 5, "shadow-opacity": 60, "shadow-color": INK}}),
                    ticks=(33, 100, 1000), bands=(7,), full=True))
    return out


# ------------------------------------------------------------------- resources --

def many_nodes(count, shadowed=True, blur=6):
    """`count` shadowed boxes, a repeat of 127 and more: the pool's and the checker's bytes for them."""
    classes = {"f": {"background-color": CARD, "border-radius": 4, **(shadow(blur=blur, y=2, opacity=40, color=INK) if shadowed else {})}}
    cells = []
    full, rest = divmod(count, 127)
    if full:
        cells.append({"type": "repeat", "count": 127, "children": [{"type": "box", "class": "f", "width": 6, "height": 6}]} if full == 1 else
                     {"type": "repeat", "count": full, "children": [{"type": "repeat", "count": 127, "children": [{"type": "box", "class": "f", "width": 6, "height": 6}]}]})
    if rest:
        cells.append({"type": "repeat", "count": rest, "children": [{"type": "box", "class": "f", "width": 6, "height": 6}]})
    body = {"type": "row", "id": "p", "width": "fill", "height": "fill", "wrap": True, "gap": 2, "style": {"background-color": PAGE}, "children": cells}
    return {"lumilang": 1, "id": "many", "classes": classes, "root": body}


def distinct_nodes(count, blur=6, shadowed=True):
    """`count` boxes written out, none repeated: the node budget without a repeat's help."""
    classes = {"f": {"background-color": CARD, "border-radius": 4, **(shadow(blur=blur, y=2, opacity=40, color=INK) if shadowed else {})}}
    kids = [{"type": "box", "class": "f", "width": 6, "height": 6} for _ in range(count)]
    return {"lumilang": 1, "id": "distinct", "classes": classes, "root": {"type": "row", "id": "p", "width": "fill", "height": "fill", "wrap": True, "gap": 2, "style": {"background-color": PAGE}, "children": kids}}


def group_shapes(count, shadowed=True, blur=4):
    """One shapes group of `count` boxes, each shadowed or not, a repeat's own."""
    classes = {"f": {"background-color": CARD, "border-radius": 2, **(shadow(blur=blur, y=1, opacity=40, color=INK) if shadowed else {})}}
    inner = min(127, count)
    kids = [{"type": "repeat", "count": inner, "children": [{"type": "box", "class": "f", "at": [calc(f"3 + 94 * i / {inner}"), 50], "width": 4, "height": 4}]}]
    return page([{"type": "shapes", "id": "s", "width": "fill", "height": 40, "children": kids}], classes)


def many_shapes(count, shadowed=True, blur=2):
    """One shapes group of `count` boxes of 6 px in rows of 127 (up to the group's 1,024), each casting a shadow or none."""
    keys = shadow(blur=blur, y=1, opacity=40, color=INK) if shadowed else {}
    classes = {"f": {"background-color": CARD, "border-radius": 2, **keys}}
    return page([{"type": "shapes", "id": "s", "width": 300, "height": 220, "at": [50, 50], "children": shape_repeats(count, {"type": "box", "class": "f", "width": 6, "height": 6})}], classes)


def cost_card(width=118, height=118, radius=20, blur=10, spread=0, offset_y=6, offset_x=0, shadowed=True, steps=False):
    """The card of benchmarks/shadow.yml: what a shadow's blur and size cost to draw, with the shadow keys left out for the baseline."""
    keys = shadow(blur=blur, spread=spread, y=offset_y, x=offset_x, opacity=40, color=INK) if shadowed else {}
    node = {"type": "box", "id": "s", "class": "f", "width": width, "height": height, "at": [calc("50 + x"), 50] if steps else [50, 50]}
    return page([node], {"f": {"background-color": CARD, "border-radius": radius, **keys}})


def resources(full):
    out = []
    for count in ((1, 8, 40, 100) if full else (8, 40)):
        out.append(Case(f"nodes_{count}", "resources", many_nodes(count), board="rect480", bands=(7,), full=count not in (8, 40), check=False))
    return out


def mutations(count, seed=137):
    """Documents of the existing example shapes with shadow keys mixed into random classes and nodes: seeded, so reproducible."""
    random_source = random.Random(seed)
    keys = [("shadow-x", range(-70, 71)), ("shadow-y", range(-70, 71)), ("shadow-blur", list(range(0, 70)) + [100, 255, 256, 1000, -5]),
            ("shadow-spread", range(-40, 41)), ("shadow-opacity", list(range(0, 105, 5)) + [-1, 255, 1000]), ("shadow-color", [INK, "fg", "accent", PAGE, "#ffffff", "x"])]
    kinds = ["box", "row", "col", "button", "label", "arc", "bar", "slider", "toggle", "scale", "line", "polygon", "shapes", "spacer"]
    for index in range(count):
        classes, children = {}, []
        for number in range(random_source.randint(1, 12)):
            kind = random_source.choice(kinds)
            body = {"background-color": random_source.choice([CARD, "#203050", "#ffb84a"]), "border-radius": random_source.choice([0, 4, 12, 40, 400]), "fill-color": CARD, "stroke-color": CARD, "stroke-width": random_source.randint(1, 12)}
            for key, values in random_source.sample(keys, random_source.randint(1, 6)):
                body[key] = random_source.choice(list(values))
            classes[f"c{number}"] = body
            node = {"type": kind, "class": f"c{number}", "width": random_source.choice([0, 1, 4, 20, 60, 140, 400, 5000 % 4097]), "height": random_source.choice([0, 1, 4, 20, 60, 140, 400])}
            if kind in ("line", "polygon"):
                node["points"] = [[random_source.randint(-20, 120), random_source.randint(-20, 120)] for _ in range(random_source.choice([2, 3, 4, 7, 16]))]
            if kind == "shapes":
                node["children"] = [{"type": random_source.choice(["box", "polygon", "line"]), "class": f"c{random_source.randrange(number + 1)}", "points": [[random_source.randint(0, 100), random_source.randint(0, 100)] for _ in range(3)]} for _ in range(random_source.randint(1, 8))]
                for child in node["children"]:
                    if child["type"] == "box":
                        child.pop("points")
            if kind in ("label", "button"):
                node["text"] = "ab"
            if random_source.random() < 0.5:
                node["at"] = [random_source.randint(0, 100), random_source.randint(0, 100)]
            if random_source.random() < 0.1:
                node["hidden"] = True
            children.append(node)
        yield Case(f"mutation_{index:03d}", "mutation", page(children, classes), board=random_source.choice(FIXED_BOARDS), bands=(7, 24), check=False, reach=False)


# ----------------------------------------------------------------------- drift --

ODD = [True, None, "x", [1], read("x"), 1.5, -0.5, "", "5px", "2mm", 10 ** 12, -10 ** 12]


def drift(count, seed=3608):
    """Documents with shadow keys at random, in range, out of it and of the wrong type, on every node kind: lumilangcheck's verdict beside the engine's."""
    random_source = random.Random(seed)
    kinds = ["box", "row", "col", "button", "label", "arc", "bar", "slider", "toggle", "scale", "spacer", "line", "polygon", "image"]
    good = {"shadow-x": range(-64, 65), "shadow-y": range(-64, 65), "shadow-blur": range(0, 65), "shadow-spread": range(-32, 33), "shadow-opacity": range(0, 101),
            "shadow-color": [INK, "fg", "accent", PAGE]}
    bad = {"shadow-x": (-65, 65, 1000), "shadow-y": (-65, 65, -1000), "shadow-blur": (65, 100, -1, 4096), "shadow-spread": (-33, 33, 100), "shadow-opacity": (-1, 101, 255, 1000), "shadow-color": ("nope", "#12", 7)}
    for index in range(count):
        keys = {}
        for key in random_source.sample(list(good), random_source.randint(1, 6)):
            roll = random_source.random()
            keys[key] = random_source.choice(list(good[key])) if roll < 0.55 else random_source.choice(bad[key]) if roll < 0.85 else random_source.choice(ODD)
        if "shadow-blur" in keys and random_source.random() < 0.15:
            keys["shadow-blur"] = f"{random_source.choice([0, 1, 2, 5, 8, 12, 20])}mm"
        kind = random_source.choice(kinds)
        node = {"type": kind, "id": "s", "class": "f", "width": random_source.choice([20, 40, 60, 100]), "height": random_source.choice([20, 40, 60]), "at": [random_source.randint(5, 95), random_source.randint(5, 95)]}
        body = {"background-color": CARD, "border-radius": random_source.choice([0, 4, 12, 30]), "fill-color": CARD, "stroke-color": CARD, "stroke-width": 3, **keys}
        if kind in ("line", "polygon"):
            node["points"] = [[10, 10], [90, 40], [30, 90]] if kind == "polygon" else [[10, 10], [90, 90]]
        elif kind == "label":
            node.pop("width")   # a content-sized label is the case under test (the table lets a label read a size)
            node.pop("height")
            node["text"] = "ab"
        elif kind == "button":
            node["text"] = "OK"
        elif kind == "image":
            node.update(src="play", alt="play")
        board = random_source.choice(FIXED_BOARDS)
        case = Case(f"drift_{index:03d}_{kind}", "drift", page([kind_table.tidy_node(node, kind)], {"f": body}), board=board, bands=(7,), full=index >= 24, reach=False)
        case.accept = within_ranges(keys, BOARDS[board][2])
        case.quiet = True   # which key an engine reads out of a malformed value is not the finding: that it does not crash is
        yield case


STYLED = ("box", "row", "col", "button", "label", "arc", "bar", "slider", "toggle", "line", "polygon", "shapes", "image", "scale", "input")


def inject(value, keys):
    """The document with `keys` (shadow-*) added to every class body and every node's own style: a shadow on everything."""
    if isinstance(value, dict):
        out = {key: inject(item, keys) for key, item in value.items()}
        if "classes" in value and isinstance(value["classes"], dict):
            out["classes"] = {name: ({**body, **keys} if isinstance(body, dict) else body) for name, body in out["classes"].items()}
        if value.get("type") in STYLED:
            style = out.get("style") if isinstance(out.get("style"), dict) else {}
            out["style"] = {**style, **keys}
        return out
    if isinstance(value, list):
        return [inject(item, keys) for item in value]
    return value


CORPUS_SHADOW = {"shadow-blur": 12, "shadow-spread": 2, "shadow-y": 4, "shadow-x": 2, "shadow-opacity": 60, "shadow-color": "#000000"}
CORPUS_EXTREME = {"shadow-blur": 64, "shadow-spread": 32, "shadow-y": 64, "shadow-x": -64, "shadow-opacity": 100, "shadow-color": "#ff00ff"}


def example_geometry(folder):
    """(size, shape) of an example's first render in its renders.configuration, else 480 x 320."""
    configuration = folder / "renders.configuration"
    first = next((line.split() for line in configuration.read_text().splitlines() if line.strip() and not line.startswith("#")), None) if configuration.exists() else None
    return (first[0].rstrip("r"), "round" if first[0].endswith("r") else "rect") if first else ("480x320", "rect")


def corpus_files(root):
    """(name, document path, state path or None, geometry) of every fuzz corpus document and example the repo keeps."""
    found = []
    for folder in ("regress", "worst", "differential"):
        for path in sorted((root / "fuzz" / folder).glob("*.doc.json")):
            state = path.with_name(path.name.replace(".doc.json", ".state.json"))
            found.append((f"fuzz_{folder}_{path.name[:-9]}", path, state if state.exists() else None, ("320x240", "rect")))
    for folder in sorted((root / "examples").iterdir()):
        document, state = folder / f"{folder.name}.lumi.json", folder / f"{folder.name}.state.json"
        if document.exists():
            found.append((f"example_{folder.name}", document, state if state.exists() else None, example_geometry(folder)))
    return found


def corpus_documents():
    """(name, document, state or None, geometry) for the fuzz corpus and every example: what the repo already draws."""
    root = Path(__file__).absolute().parent.parent
    sys.path.insert(0, str(root))
    import libdoc
    for name, path, state, geometry in corpus_files(root):
        try:
            yield name, json.loads(libdoc.resolved_text(path)), (json.loads(state.read_text()) if state else None), geometry
        except (SystemExit, ValueError, OSError, TypeError):
            continue


def corpus(count):
    """Each corpus document with a shadow on everything at opacity 0 (the picture of the original, to the byte) and drawn."""
    every = [item for item in corpus_documents() if isinstance(item[1], dict) and isinstance(item[1].get("root"), (dict, list))]
    if len(every) < 200:   # 262 today: a corpus that shrinks must not pass as a sweep of it
        raise SystemExit(f"generate.py: only {len(every)} fuzz and example documents could be read, 200 or more expected")
    step = max(1, len(every) // count) if count else 1
    for number, (name, document, state, geometry) in enumerate(every):
        chosen = number % step == 0 if count else True
        if not chosen:
            continue
        size, shape = geometry
        board = f"corpus_{size}_{shape}"
        BOARDS.setdefault(board, (size, shape, 165, ()))
        states_shadow = "shadow-" in json.dumps(document)   # a document that casts its own: zero opacity on top is not its picture
        zero = Case(f"corpus_{name}_zero", "corpus", inject(document, {**CORPUS_SHADOW, "shadow-opacity": 0}), board=board, bands=(), unshadowed=document, check=False, reach=False, full=count != 0 and number % step != 0)
        lit = Case(f"corpus_{name}_on", "corpus", inject(document, CORPUS_SHADOW), board=board, bands=(7, 24), check=False, reach=False)
        heavy = Case(f"corpus_{name}_extreme", "corpus", inject(document, CORPUS_EXTREME), board=board, bands=(7,), check=False, reach=False, full=True)
        for case in ((lit, heavy) if states_shadow else (zero, lit, heavy)):
            if state is not None:
                case.states = [state]
            yield case


def cases(full=False, soak=0):
    """The cases of the default set, or with `full` the whole sweep; `soak` more seeded mutation, drift and overlap documents (another seed from the sweep's) for a longer hunt."""
    import overlap   # it builds its cases from this module's page() and Case
    out = []
    for build in (symmetry, parameters, box_shapes, lines_and_polygons, groups, node_kinds, contexts, dynamics, overlap.overlaps, resources):
        out.extend(build(full))
    out.extend(mutations(200 if full else 12))
    out.extend(drift(300 if full else 24))
    out.extend(corpus(0 if full else 6))
    out.extend(overlap.randoms(150 if full else 6))
    out.extend(soaked(soak))
    names = [case.name for case in out]
    assert len(names) == len(set(names)), sorted({name for name in names if names.count(name) > 1})
    return [case for case in out if full or not case.full]


def soaked(soak):
    """`soak` more of each seeded kind, under a seed of their own: mutated documents, drifting keys and random overlapping scenes."""
    import overlap
    if not soak:
        return []
    return [replace_name(case, "soak_") for kind in (mutations(soak, seed=SOAK_SEED), drift(soak, seed=SOAK_SEED), overlap.randoms(soak, seed=SOAK_SEED)) for case in kind]


# ----------------------------------------------------------------------- sheet --

def sheet():
    """One page of six tiles (the four cases where a shadow looks worst, twenty overlapping cards, three overlapping glows; a 466 x 700 board): the document `BOUNDARIES.md`'s contact sheet is drawn from."""
    ink = {"shadow-color": INK, "shadow-opacity": 85}
    tiles = [
        ("blur 40, 40 px box: creased", {"background-color": CARD, "border-radius": 0, "shadow-blur": 40, "shadow-x": 34, **ink},
         {"type": "box", "width": 40, "height": 40, "at": [42, 50]}),
        ("blur 64 at 40 %: 12 px steps", {"background-color": CARD, "border-radius": 10, "shadow-blur": 64, "shadow-color": "#000000", "shadow-opacity": 40},
         {"type": "box", "width": 50, "height": 50, "at": [50, 50]}),
        ("sharp box, spread 20: round corner", {"background-color": CARD, "border-radius": 0, "shadow-blur": 0, "shadow-spread": 20, **ink},
         {"type": "box", "width": 50, "height": 50, "at": [50, 50]}),
        ("past its parent: cut at its edge", {"background-color": CARD, "border-radius": 14, "shadow-blur": 24, "shadow-y": 20, **ink},
         {"type": "box", "width": 40, "height": 30, "at": [50, 50]}),
    ]
    cells, classes = [], {}
    for number, (caption, body, node) in enumerate(tiles):
        classes[f"c{number}"] = body
        shadowed = {**node, "class": f"c{number}"}
        if number == 3:   # the node in a smaller parent: the shadow reaches past it
            shadowed = {"type": "box", "width": 110, "height": 90, "at": [50, 45], "style": {"background-color": "#aab0bc"}, "children": [{**shadowed, "at": [50, 50]}]}
        inner = {"type": "box", "id": f"t{number}", "width": "fill", "height": 200, "style": {"background-color": PAGE}, "children": [shadowed]}
        cells.append({"type": "col", "width": "fill", "gap": 4, "children": [inner, {"type": "label", "text": caption, "style": {"font": "caption", "color": "#e8ecf4"}}]})
    for caption, tile_classes, nodes in overlap_tiles():
        classes.update(tile_classes)
        inner = {"type": "box", "id": f"t{len(cells)}", "width": "fill", "height": 200, "style": {"background-color": PAGE}, "children": nodes}
        cells.append({"type": "col", "width": "fill", "gap": 4, "children": [inner, {"type": "label", "text": caption, "style": {"font": "caption", "color": "#e8ecf4"}}]})
    grid = {"type": "row", "columns": 2, "width": "fill", "height": "fill", "gap": 6, "padding": 8, "style": {"background-color": "#151822"}, "children": cells}
    return {"lumilang": 1, "id": "shadow_boundaries", "classes": classes, "root": grid}


def overlap_tiles():
    """The two overlap tiles of the sheet, (caption, classes, nodes) each, in a tile of 222 x 200 px: twenty cards in a pile, and three glows."""
    cards, classes = [], {}
    for index in range(20):
        classes[f"p{index}"] = {"background-color": ("#f4f6fa", "#7b8ca8", "#e8c4a0", "#a8d0b4")[index % 4], "border-radius": 10, "shadow-blur": 8, "shadow-y": 4, "shadow-opacity": 90, "shadow-color": INK}
        cards.append({"type": "box", "class": f"p{index}", "width": 52, "height": 52, "at": [round((24 + 6 * index + 26) * 100 / 222, 2), round((16 + 6 * index + 26) * 100 / 200, 2)]})
    lamps = []
    for index in range(3):
        classes[f"l{index}"] = {"background-color": "#fff0c8", "border-radius": 20, "shadow-blur": 26, "shadow-spread": 6, "shadow-opacity": 80, "shadow-color": LIT}
        lamps.append({"type": "box", "class": f"l{index}", "width": 40, "height": 40, "at": [round((52 + 58 * index) * 100 / 222, 2), 50]})
    return [("20 cards, each with a shadow", classes, cards), ("3 glows overlapping", {key: value for key, value in classes.items() if key.startswith("l")}, lamps)]


SOAK_SEED = 20261029


def replace_name(case, prefix):
    case.name = prefix + case.name
    case.full = False
    return case


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--soak", type=int, default=0, help="this many more seeded mutation and drift documents")
    parser.add_argument("--out")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--sheet", help="write the contact sheet's document to this path")
    args = parser.parse_args()
    if args.sheet:
        Path(args.sheet).write_text(json.dumps(sheet(), indent=1))
        return 0
    chosen = cases(args.full, args.soak)
    if args.list or not args.out:
        for case in chosen:
            print(f"{case.axis:11} {case.name:36} {case.board}")
        print(f"{len(chosen)} cases")
    if args.out:
        out = Path(args.out)
        out.mkdir(parents=True, exist_ok=True)
        index = []
        for case in chosen:
            (out / f"{case.name}.lumi.json").write_text(json.dumps(case.doc, indent=1))
            if case.states:
                (out / f"{case.name}.states.json").write_text(json.dumps(case.states))
            index.append({"name": case.name, "axis": case.axis, "board": case.board, "bands": case.bands, "ticks": case.ticks, "accept": case.accept, "note": case.note})
        (out / "cases.json").write_text(json.dumps(index, indent=1))
        print(f"wrote {len(chosen)} documents to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
