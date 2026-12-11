#!/usr/bin/env python3
# @req UI-155
"""An over-specified layout is cut, never shrunk, and each case lands where SPEC.md says.

    python3 lumilang/test_overspecified_layout.py [--slips] [--only TEXT]

Each case is a small document whose children ask for more than their parent has, drawn by the real renderer (LVGL) and
judged against what `SPEC.md` section 3 says, worked out by hand beside it: the rectangle of every child, the whole
picture (black, then each coloured box in tree order, cut by every ancestor's box), what `lumilangcheck` says by rule name,
and that no size is negative or not a number. Nothing here reads a value string: lengths are numbers and millimetres.

BENCH is 320x240 at 167 dpi, where 1 mm is 7 px, 2 mm 14, 3 mm 20, 5 mm 33, 7 mm 46, 9 mm 60, 10 mm 66, 15 mm 99,
20 mm 132 and 40 mm 263 (SPEC section 3, Units: mm x dpi / 25.4, rounded up past a twentieth of a pixel). A case's boxes
are written relative to its `frame`, the node under test, which sits at `origin` on the screen; `root` is absolute.
KNOWN lists what the engine or the checker does not do yet: the case runs, prints XFAIL, and fails only once it passes.
--slips draws each case again with every size in its document raised and demands that it goes red. Needs
`python3 lumilang/render_harness/build.py` and `npm ci`; LUMILANG_RENDER_HARNESS names another binary.
"""
import argparse
import copy
import json
import math
import os
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402

BENCH = (320, 240, 167, "rect")
ROUND = (240, 240, 167, "round")
BLACK = (0, 0, 0)
PALETTE = ["#ff0000", "#00ff00", "#3030ff", "#ffff00", "#ff00ff", "#00ffff", "#ff8000", "#8000ff", "#80ff00", "#0080ff"]
SIZE_KEYS = ("width", "height", "gap", "padding", "margin", "margin-left", "margin-right", "margin-top", "margin-bottom",
             "min-width", "max-width", "min-height", "max-height")

# Case name -> the open issue and what happens instead of what SPEC says.
KNOWN = {
    "row, justify end with overflow": "#3984: the line ends at the box's end, so a starts 100 before the start edge",
    "col, justify end with overflow": "#3984: the line ends at the box's end, so a starts 100 before the start edge",
    "row, justify space-between with overflow": "#3985: the negative space is spread, b and c are pulled back over a",
    "col, justify space-between with overflow": "#3985: the negative space is spread, b and c are pulled back over a",
}


@dataclass
class Case:
    name: str
    citation: str                       # the SPEC sentence the numbers come from
    frame: dict                     # the node under test, child of a root col that holds it at `origin`
    boxes: dict                     # id -> (x, y, w, h) relative to the frame, None where SPEC leaves it open
    origin: int = 24
    board: tuple = BENCH
    findings: object = ()           # "severity:rule" lumilangcheck reports, and nothing else; None where SPEC does not say
    picture: str = "paint"          # paint: the whole picture; outside: nothing outside the frame; none
    check: object = None            # check(nodes, picture) -> list of problems, for what a rectangle cannot say
    root_keys: dict = field(default_factory=dict)
    counted: tuple = ()             # verdict counters that must be above 0
    logged: tuple = ()              # what the panel must say in its log, and nothing else
    masked: tuple = ()              # ids whose text ink is not predicted: the picture is held outside their boxes


CASES = []


def node(kind, name, width=None, height=None, ink=False, **keys):
    out = {"type": kind, "id": name}
    for key, value in (("width", width), ("height", height)):
        if value is not None:
            out[key] = value
    out.update({key.replace("_", "-"): value for key, value in keys.items() if value is not None})
    if ink:
        out["_ink"] = True
    return out


def painted(name, width=None, height=None, **keys):
    """A box that paints itself a colour of its own."""
    return node("box", name, width, height, ink=True, **keys)


def row_of(name, width, height, kids, **keys):
    return node("row", name, width, height, children=kids, **{"gap": 0, **keys})


def column_of(name, width, height, kids, **keys):
    return node("col", name, width, height, children=kids, **{"gap": 0, **keys})


def case(name, citation, frame, boxes, **options):
    CASES.append(Case(name, citation, frame, boxes, **options))


def whole(width, height):
    return (0, 0, width, height)


def at(*places):
    return {identifier: place for identifier, place in places}


# ---------------------------------------------------------------------------------------------------------------------
# What does not fit runs past the box and is cut: fixed lengths, gaps and margins that sum past the parent.
# SPEC 3 rule 4 "Nothing shrinks. What does not fit runs past the box and is cut off"; Put space between things:
# "margin ... never collapses: a child's margin-right, the gap and the next child's margin-left add up".
# ---------------------------------------------------------------------------------------------------------------------
# a 0..80; b starts after a's margin 20, the gap 10 and its own margin 5: 80+20+10+5 = 115..195; c after the gap: 205..285.
case("row, fixed children, gap and margins past the row, px", "rule 4; margins add to gap and never collapse",
     row_of("frame", 250, 40, [painted("a", 80, 20, margin_right=20), painted("b", 80, 20, margin_left=5), painted("c", 80, 20)], gap=10),
     at(("frame", whole(250, 40)), ("a", (0, 0, 80, 20)), ("b", (115, 0, 80, 20)), ("c", (205, 0, 80, 20))))
# the same down a col: 0..80, 115..195, 205..285 in a frame 250 high.
case("col, fixed children, gap and margins past the col, px", "rule 4; margins add to gap and never collapse",
     column_of("frame", 40, 250, [painted("a", 20, 80, margin_bottom=20), painted("b", 20, 80, margin_top=5), painted("c", 20, 80)], gap=10),
     at(("frame", whole(40, 250)), ("a", (0, 0, 20, 80)), ("b", (0, 115, 20, 80)), ("c", (0, 205, 20, 80))))
# 15 mm = 99, 5 mm = 33, 1 mm = 7, 2 mm = 14, 40 mm = 263. a 0..99; b at 99+7+14+7 = 127..226; c at 226+14 = 240..339.
case("row, fixed children, gap and margins past the row, mm", "rule 4; Units: mm rounds up",
     row_of("frame", "40mm", "10mm", [painted("a", "15mm", "5mm", margin_right="1mm"), painted("b", "15mm", "5mm", margin_left="1mm"), painted("c", "15mm", "5mm")], gap="2mm"),
     at(("frame", whole(263, 66)), ("a", (0, 0, 99, 33)), ("b", (127, 0, 99, 33)), ("c", (240, 0, 99, 33))))
case("col, fixed children, gap and margins past the col, mm", "rule 4; Units: mm rounds up",
     column_of("frame", "10mm", "40mm", [painted("a", "5mm", "15mm", margin_bottom="1mm"), painted("b", "5mm", "15mm", margin_top="1mm"), painted("c", "5mm", "15mm")], gap="2mm"),
     at(("frame", whole(66, 263)), ("a", (0, 0, 33, 99)), ("b", (0, 127, 33, 99)), ("c", (0, 240, 33, 99))))

# ---------------------------------------------------------------------------------------------------------------------
# Percent is of the content box; gaps are added after it.
# ---------------------------------------------------------------------------------------------------------------------
# 50% of 200 = 100 each; b starts after the gap at 110 and ends at 210, past the box.
case("row, two 50% and a gap, px", "'Two 50% children plus any gap overflow the row and the second is cut off'",
     row_of("frame", 200, 30, [painted("a", "50%", 20), painted("b", "50%", 20)], gap=10),
     at(("frame", whole(200, 30)), ("a", (0, 0, 100, 20)), ("b", (110, 0, 100, 20))), findings=("warning:percent",))
case("col, two 50% and a gap, px", "'Two 50% children plus any gap overflow ... and the second is cut off'",
     column_of("frame", 30, 200, [painted("a", 20, "50%"), painted("b", 20, "50%")], gap=10),
     at(("frame", whole(30, 200)), ("a", (0, 0, 20, 100)), ("b", (0, 110, 20, 100))), findings=("warning:percent",))
# content box 200-2*10 = 180, 50% = 90 each; a 10..100, b after the gap 110..200: it fills the box, the padding is gone.
case("row, two 50% inside padding", "'Percent is of the content box'; width is the whole box, padding inside",
     row_of("frame", 200, 40, [painted("a", "50%", 20), painted("b", "50%", 20)], gap=10, padding=10),
     at(("frame", whole(200, 40)), ("a", (10, 10, 90, 20)), ("b", (110, 10, 90, 20))), findings=("warning:percent",))
# 2 mm gap = 14: b at 100+14 = 114..214.
case("row, two 50% and a gap, mm", "'Two 50% children plus any gap overflow the row'",
     row_of("frame", 200, 30, [painted("a", "50%", 20), painted("b", "50%", 20)], gap="2mm"),
     at(("frame", whole(200, 30)), ("a", (0, 0, 100, 20)), ("b", (114, 0, 100, 20))), findings=("warning:percent",))

# ---------------------------------------------------------------------------------------------------------------------
# `fill` and `grow` share what is left; of nothing they get nothing, never a negative width.
# SPEC 3 rule 3 "Neither gives a parent a size it does not have"; Size a node: "What is shared is the content box less
# fixed children, gaps and margins".
# ---------------------------------------------------------------------------------------------------------------------
# 200-120-80 = 0 left: c is 0 wide at the end of b.
case("row, fill with fixed siblings using everything", "rule 3; fill shares what is left: nothing",
     row_of("frame", 200, 30, [painted("a", 120, 20), painted("b", 80, 20), painted("c", "fill", 20)]),
     at(("frame", whole(200, 30)), ("a", (0, 0, 120, 20)), ("b", (120, 0, 80, 20)), ("c", (200, 0, 0, 20))))
# 200-150-100-2*10 = -70 left: c is 0 wide, after b (160..260) and the gap: x 270.
case("row, fill with fixed siblings past the row", "rule 3; fill shares what is left: less than nothing is 0",
     row_of("frame", 200, 30, [painted("a", 150, 20), painted("b", 100, 20), painted("c", "fill", 20)], gap=10),
     at(("frame", whole(200, 30)), ("a", (0, 0, 150, 20)), ("b", (160, 0, 100, 20)), ("c", (270, 0, 0, 20))))
case("col, fill with fixed siblings past the col", "rule 3; fill shares what is left: less than nothing is 0",
     column_of("frame", 30, 200, [painted("a", 20, 150), painted("b", 20, 100), painted("c", 20, "fill")], gap=10),
     at(("frame", whole(30, 200)), ("a", (0, 0, 20, 150)), ("b", (0, 160, 20, 100)), ("c", (0, 270, 20, 0))))
# 15 mm = 99, 10 mm = 66, 20 mm = 132: 99+66 = 165 > 132, c gets 0 after them.
case("row, fill with fixed siblings past the row, mm", "rule 3; fill shares what is left: less than nothing is 0",
     row_of("frame", "20mm", "10mm", [painted("a", "15mm", "5mm"), painted("b", "10mm", "5mm"), painted("c", "fill", "5mm")]),
     at(("frame", whole(132, 66)), ("a", (0, 0, 99, 33)), ("b", (99, 0, 66, 33)), ("c", (165, 0, 0, 33))))
# 210-50-2*10 = 140 shared 1:3: b 35, c 105.
case("row, grow weights share what is left", "rule 3 'grow weights the shares'",
     row_of("frame", 210, 30, [painted("a", 50, 20), painted("b", None, 20, grow=1), painted("c", None, 20, grow=3)], gap=10),
     at(("frame", whole(210, 30)), ("a", (0, 0, 50, 20)), ("b", (60, 0, 35, 20)), ("c", (105, 0, 105, 20))))
# 200-200-2*10 = -20 left: both weights get 0, at 210 and 220.
case("row, grow weights with no room", "rule 3 'Neither gives a parent a size it does not have'",
     row_of("frame", 200, 30, [painted("a", 200, 20), painted("b", None, 20, grow=1), painted("c", None, 20, grow=3)], gap=10),
     at(("frame", whole(200, 30)), ("a", (0, 0, 200, 20)), ("b", (210, 0, 0, 20)), ("c", (220, 0, 0, 20))))
# b's min-width 30 is kept: 210..240; c, with nothing left after that, is 0 at 250.
case("row, grow weights with no room, one with a min-width", "'min-width ... bound the result, and a share they cut goes to the siblings'",
     row_of("frame", 200, 30, [painted("a", 200, 20), painted("b", None, 20, grow=1, min_width=30), painted("c", None, 20, grow=3)], gap=10),
     at(("frame", whole(200, 30)), ("a", (0, 0, 200, 20)), ("b", (210, 0, 30, 20)), ("c", (250, 0, 0, 20))))

# ---------------------------------------------------------------------------------------------------------------------
# min-* and max-* bound the result, min winning over max, whatever the size says and whatever room there is.
# ---------------------------------------------------------------------------------------------------------------------
case("row, min-width above a fixed width", "'min-width ... bound the result'",
     row_of("frame", 200, 30, [painted("a", 100, 20, min_width=150), painted("b", 100, 20)]),
     at(("frame", whole(200, 30)), ("a", (0, 0, 150, 20)), ("b", (150, 0, 100, 20))))
case("row, max-width below a fixed width", "'max-width ... bound the result'",
     row_of("frame", 200, 30, [painted("a", 120, 20, max_width=60), painted("b", 100, 20)]),
     at(("frame", whole(200, 30)), ("a", (0, 0, 60, 20)), ("b", (60, 0, 100, 20))))
case("row, min-width above max-width", "'min wins over max'",
     row_of("frame", 200, 30, [painted("a", 40, 20, min_width=50, max_width=20), painted("b", 100, 20)]),
     at(("frame", whole(200, 30)), ("a", (0, 0, 50, 20)), ("b", (50, 0, 100, 20))))
# the col is 150 wide, a stretches to 150 and its min-width 200 bounds that up: 200 wide, cut at 150.
case("col, min-width above the width a stretch gives", "'min-width ... bound the result'; stretch fills the parent",
     column_of("frame", 150, 100, [painted("a", None, 20, min_width=200)]),
     at(("frame", whole(150, 100)), ("a", (0, 0, 200, 20))))
# 15 mm = 99 high over 5 mm = 33; the frame is 10 mm = 66 high.
case("row, min-height above a fixed height, mm", "'min-height ... bound the result'",
     row_of("frame", "20mm", "10mm", [painted("a", "5mm", "5mm", min_height="15mm")]),
     at(("frame", whole(132, 66)), ("a", (0, 0, 33, 99))))
# 5 mm = 33 under 15 mm = 99.
case("col, max-width below a fixed width, mm", "'max-width ... bound the result'",
     column_of("frame", "10mm", "20mm", [painted("a", "15mm", "5mm", max_width="5mm")]),
     at(("frame", whole(66, 132)), ("a", (0, 0, 33, 33))))

# ---------------------------------------------------------------------------------------------------------------------
# A parent that hugs grows to its children, margins, gaps and padding; the nearest fixed ancestor cuts it.
# ---------------------------------------------------------------------------------------------------------------------
# hug1 = 4+120+5+10+5+120+4 = 268 wide, 40 high (stretched across); a at 4, b at 4+120+5+10+5 = 144..264.
case("row, a hugging parent past its fixed parent, px", "Layout resolution 5: a parent that hugs is measured from children, gaps, margins and padding",
     row_of("frame", 200, 40, [row_of("hug", None, None, [painted("a", 120, 20, margin_right=5), painted("b", 120, 20, margin_left=5)], padding=4, gap=10)]),
     at(("frame", whole(200, 40)), ("hug", (0, 0, 268, 40)), ("a", (4, 4, 120, 20)), ("b", (144, 4, 120, 20))))
case("col, a hugging parent past its fixed parent, px", "Layout resolution 5: a parent that hugs is measured from children, gaps, margins and padding",
     column_of("frame", 40, 200, [column_of("hug", None, None, [painted("a", 20, 120, margin_bottom=5), painted("b", 20, 120, margin_top=5)], padding=4, gap=10)]),
     at(("frame", whole(40, 200)), ("hug", (0, 0, 40, 268)), ("a", (4, 4, 20, 120)), ("b", (4, 144, 20, 120))))
# 7+132+7+14+7+132+7 = 306 wide: padding 1 mm = 7, a 20 mm = 132, margin 1 mm = 7, gap 2 mm = 14. b at 7+132+7+14+7 = 167.
case("row, a hugging parent past its fixed parent, mm", "Layout resolution 5; Units: mm rounds up",
     row_of("frame", "40mm", "10mm", [row_of("hug", None, None, [painted("a", "20mm", "5mm", margin_right="1mm"), painted("b", "20mm", "5mm", margin_left="1mm")], padding="1mm", gap="2mm")]),
     at(("frame", whole(263, 66)), ("hug", (0, 0, 306, 66)), ("a", (7, 7, 132, 33)), ("b", (167, 7, 132, 33))))
# three hugging levels each grow to the 500 px leaf; the fixed 200 px frame cuts them all.
case("row, three hugging levels past a fixed ancestor", "rule 4; the box that cuts is the nearest one with a length",
     row_of("frame", 200, 40, [row_of("h1", None, None, [row_of("h2", None, None, [row_of("h3", None, None, [painted("leaf", 500, 20)])])])]),
     at(("frame", whole(200, 40)), ("h1", (0, 0, 500, 40)), ("h2", (0, 0, 500, 40)), ("h3", (0, 0, 500, 40)), ("leaf", (0, 0, 500, 20))))
# the 200 px mid box is the nearest fixed one: the 500 px leaf is cut there, not at the frame's 400.
case("row, a fixed box inside a larger frame cuts a hugging chain", "rule 4; the box that cuts is the nearest one with a length",
     row_of("frame", 400, 100, [row_of("mid", 200, 80, [row_of("hug", None, None, [painted("leaf", 500, 40)])], ink=True)]),
     at(("frame", whole(400, 100)), ("mid", (0, 0, 200, 80)), ("hug", (0, 0, 500, 80)), ("leaf", (0, 0, 500, 40))))
# three fixed levels 300, 400, 500 wide inside 400: each is drawn whole, and the picture is cut at the 300 of the first.
case("row, three fixed levels, each wider than the one above", "rule 4; nothing shrinks, every ancestor cuts",
     row_of("frame", 400, 100, [row_of("l1", 300, 80, [row_of("l2", 400, 60, [painted("l3", 500, 40)], ink=True)], ink=True)]),
     at(("frame", whole(400, 100)), ("l1", (0, 0, 300, 80)), ("l2", (0, 0, 400, 60)), ("l3", (0, 0, 500, 40))), origin=24)
# a % child of a hugging col: the col is measured without them (100), then each takes 50% of it (50 each) and they run
# past it; the col stays 100 and cuts them off.
case("col, percent children of a hugging col", "Layout resolution: 'beside a 100 px sibling they are 50 px each (and overflow the col, which stays 100 px)'",
     column_of("frame", 60, 120, [column_of("hug", None, None, [painted("x", 20, 100), painted("a", 20, "50%"), painted("b", 20, "50%")])]),
     at(("frame", whole(60, 120)), ("hug", (0, 0, 60, 100)), ("x", (0, 0, 20, 100)), ("a", (0, 100, 20, 50)), ("b", (0, 150, 20, 50))),
     findings=("warning:percent-of-hug",), counted=("percent_of_content",))

# a row with no width inside a row hugs: 0+30 wide, so the child that grows in it gets a share of nothing; the track of the
# frame is as thick as the stretched inner row (30), so c, 20 high, is centred in it: (30-20)/2 = 5.
case("row, a grow child inside a hugging row gets a share of nothing", "'any fill child in it gets a share of nothing'; lumilangcheck warns of a grow-ing child (UI-7)",
     row_of("frame", 200, 30, [row_of("inner", None, None, [painted("a", None, 20, grow=1), painted("b", 30, 20)]), painted("c", "fill", 20)]),
     at(("frame", whole(200, 30)), ("inner", (0, 0, 30, 30)), ("a", (0, 0, 0, 20)), ("b", (0, 0, 30, 20)), ("c", (30, 5, 170, 20))), findings=("warning:grow",))
# the same with fill: SPEC's warning sentence names a `grow`-ing child; whether a fill one is meant is not said (findings=None).
case("row, a fill child inside a hugging row gets a share of nothing", "'any fill child in it gets a share of nothing'",
     row_of("frame", 200, 30, [row_of("inner", None, None, [painted("a", "fill", 20), painted("b", 30, 20)]), painted("c", "fill", 20)]),
     at(("frame", whole(200, 30)), ("inner", (0, 0, 30, 30)), ("a", (0, 0, 0, 20)), ("b", (0, 0, 30, 20)), ("c", (30, 5, 170, 20))), findings=None)
# the row version: the hugging row is 100 wide; each 50% is 50 of that, at 100 and 150, and the row cuts them off.
case("row, percent children of a hugging row", "Layout resolution: a parent that hugs is measured without its % children, which then take their share of that size",
     row_of("frame", 120, 60, [row_of("hug", None, None, [painted("x", 100, 20), painted("a", "50%", 20), painted("b", "50%", 20)])]),
     at(("frame", whole(120, 60)), ("hug", (0, 0, 100, 60)), ("x", (0, 0, 100, 20)), ("a", (100, 0, 50, 20)), ("b", (150, 0, 50, 20))),
     findings=("warning:percent-of-hug",), counted=("percent_of_content",))

# ---------------------------------------------------------------------------------------------------------------------
# Across the flow: a child bigger than its parent is kept, and a stretch stops at the margin.
# ---------------------------------------------------------------------------------------------------------------------
# no align: the track is as thick as the thickest child (70), at the start; a is 0..70, b is centred in it: (70-20)/2 = 25.
case("row, a child taller than the row, no align", "'With no align, items are centred in their track and the track is at the start'",
     row_of("frame", 200, 40, [painted("a", 40, 70), painted("b", 40, 20)]),
     at(("frame", whole(200, 40)), ("a", (0, 0, 40, 70)), ("b", (40, 25, 40, 20))))
# center aligns the whole block: (40-70)/2 = -15 for the track; b stays 25 inside it: 10.
case("row, a child taller than the row, align center", "'align aligns the whole block'; center overflows both ways",
     row_of("frame", 200, 40, [painted("a", 40, 70), painted("b", 40, 20)], align="center"), origin=40,
     boxes=at(("frame", whole(200, 40)), ("a", (0, -15, 40, 70)), ("b", (40, 10, 40, 20))))
# the track is as wide as the widest (100) at the left; b, 40 wide, is centred in it: (100-40)/2 = 30.
case("col, a child wider than the col, no align", "'In a col of leaves, the narrow ones centre against the widest and the block sits at the left'",
     column_of("frame", 60, 200, [painted("a", 100, 30), painted("b", 40, 30)]),
     at(("frame", whole(60, 200)), ("a", (0, 0, 100, 30)), ("b", (30, 30, 40, 30))))
# a box with no height stretches across to the row's 40 less its margins 6 and 4.
case("row, a stretch stops at the margins", "'A stretch stops at the node's own margin'",
     row_of("frame", 200, 40, [painted("a", 50, None, margin_top=6, margin_bottom=4)]),
     at(("frame", whole(200, 40)), ("a", (0, 6, 50, 30))))
# margins 30+30 exceed the row's 40: the stretch is 0 high, never negative.
case("row, margins larger than the stretch they stop", "'A stretch stops at the node's own margin'; nothing is negative",
     row_of("frame", 200, 40, [painted("a", 50, None, margin_top=30, margin_bottom=30)]),
     at(("frame", whole(200, 40)), ("a", (0, 30, 50, 0))))
# a taller child keeps its top margin across the flow: y 10.
case("row, a margin across the flow is kept on a taller child", "'Across the flow it is kept'",
     row_of("frame", 200, 40, [painted("a", 40, 70, margin_top=10)]),
     at(("frame", whole(200, 40)), ("a", (0, 10, 40, 70))))

# ---------------------------------------------------------------------------------------------------------------------
# justify past the end of the box: center overflows both ways; end and space-between start at the start edge.
# ---------------------------------------------------------------------------------------------------------------------
# (200-300)/2 = -50: a is -50..100, b 100..250.
case("row, justify center with overflow", "'past the end of the box, center overflows both ways'",
     row_of("frame", 200, 30, [painted("a", 150, 20), painted("b", 150, 20)], justify="center"), origin=60,
     boxes=at(("frame", whole(200, 30)), ("a", (-50, 0, 150, 20)), ("b", (100, 0, 150, 20))))
case("row, justify end with overflow", "'past the end of the box, ... end and space-between start at the start edge'",
     row_of("frame", 200, 30, [painted("a", 150, 20), painted("b", 150, 20)], justify="end"),
     at(("frame", whole(200, 30)), ("a", (0, 0, 150, 20)), ("b", (150, 0, 150, 20))))
# three 100 wide and two gaps of 10 are 320 > 200: space-between has nothing to spread, so a starts at 0.
case("row, justify space-between with overflow", "'past the end of the box, ... space-between start at the start edge'",
     row_of("frame", 200, 30, [painted("a", 100, 20), painted("b", 100, 20), painted("c", 100, 20)], justify="space-between", gap=10),
     at(("frame", whole(200, 30)), ("a", (0, 0, 100, 20)), ("b", (110, 0, 100, 20)), ("c", (220, 0, 100, 20))))
case("col, justify center with overflow", "'past the end of the box, center overflows both ways'",
     column_of("frame", 30, 200, [painted("a", 20, 150), painted("b", 20, 150)], justify="center"), origin=60,
     boxes=at(("frame", whole(30, 200)), ("a", (0, -50, 20, 150)), ("b", (0, 100, 20, 150))))
case("col, justify end with overflow", "'past the end of the box, ... end and space-between start at the start edge'",
     column_of("frame", 30, 200, [painted("a", 20, 150), painted("b", 20, 150)], justify="end"),
     at(("frame", whole(30, 200)), ("a", (0, 0, 20, 150)), ("b", (0, 150, 20, 150))))
case("col, justify space-between with overflow", "'past the end of the box, ... space-between start at the start edge'",
     column_of("frame", 30, 200, [painted("a", 20, 100), painted("b", 20, 100), painted("c", 20, 100)], justify="space-between", gap=10),
     at(("frame", whole(30, 200)), ("a", (0, 0, 20, 100)), ("b", (0, 110, 20, 100)), ("c", (0, 220, 20, 100))))

# ---------------------------------------------------------------------------------------------------------------------
# wrap breaks lines where the next does not fit; an item wider than the line has a line to itself.
# ---------------------------------------------------------------------------------------------------------------------
# a 0..80; b (260) cannot follow, so it takes line 2 at 20+10 = 30 and runs to 260; c takes line 3 at 60, d beside it at 90.
case("row wrap, an item wider than the row", "'wrap ... on a new line when the next does not fit'; 'gap applies across lines too'",
     row_of("frame", 200, 100, [painted("a", 80, 20), painted("b", 260, 20), painted("c", 80, 20), painted("d", 80, 20)], wrap=True, gap=10),
     at(("frame", whole(200, 100)), ("a", (0, 0, 80, 20)), ("b", (0, 30, 260, 20)), ("c", (0, 60, 80, 20)), ("d", (90, 60, 80, 20))))
# 80+10+80 = 170 per line: lines at 0, 40, 80; the third line is past the 70 high box.
case("row wrap, lines past the height", "'wrap ... on a new line when the next does not fit'; rule 4",
     row_of("frame", 200, 70, [painted("a", 80, 30), painted("b", 80, 30), painted("c", 80, 30), painted("d", 80, 30), painted("e", 80, 30)], wrap=True, gap=10),
     at(("frame", whole(200, 70)), ("a", (0, 0, 80, 30)), ("b", (90, 0, 80, 30)), ("c", (0, 40, 80, 30)), ("d", (90, 40, 80, 30)), ("e", (0, 80, 80, 30))))
# a col wraps down then across: a 0..30, b 40..70, then c starts the next column at 50+10 = 60; e's column is at 120.
case("col wrap, columns past the width", "'wrap on a col still does down-then-across'; rule 4",
     column_of("frame", 100, 70, [painted("a", 50, 30), painted("b", 50, 30), painted("c", 50, 30), painted("d", 50, 30), painted("e", 50, 30)], wrap=True, gap=10),
     at(("frame", whole(100, 70)), ("a", (0, 0, 50, 30)), ("b", (0, 40, 50, 30)), ("c", (60, 0, 50, 30)), ("d", (60, 40, 50, 30)), ("e", (120, 0, 50, 30))))
# the block of three lines is 3*30+2*10 = 110 high in 70: centred it starts at (70-110)/2 = -20.
case("row wrap, align center with lines past the height", "'on a wrapping row it also centres the block of lines in the height'",
     row_of("frame", 200, 70, [painted("a", 80, 30), painted("b", 80, 30), painted("c", 80, 30), painted("d", 80, 30), painted("e", 80, 30)], wrap=True, gap=10, align="center"), origin=40,
     boxes=at(("frame", whole(200, 70)), ("a", (0, -20, 80, 30)), ("b", (90, -20, 80, 30)), ("c", (0, 20, 80, 30)), ("d", (90, 20, 80, 30)), ("e", (0, 60, 80, 30))))


# ---------------------------------------------------------------------------------------------------------------------
# scroll: a trailing margin counts towards the end of the scroll; without scroll the same content is cut.
# ---------------------------------------------------------------------------------------------------------------------
def scrolls(axis, last_offset):
    def check(nodes, picture):
        got = nodes["frame"].get(f"scroll_{axis}_max")
        return [] if got == last_offset else [f"the scroll ends at {got}, SPEC arithmetic gives {last_offset}"]
    return check


def does_not_scroll(nodes, picture):
    seen = nodes["frame"]
    return [] if seen.get("scroll") == "" and "scroll_y_max" not in seen else [f"a node that does not scroll reports {seen.get('scroll')!r}"]


# content 60+10+60+30 = 160 in a viewport 100 high: the end of the scroll is 60 (the last 30 is the margin).
case("col scroll, a trailing margin counts at the end", "'A trailing margin counts towards the end of the scroll'",
     column_of("frame", 200, 100, [painted("a", 40, 60), painted("b", 40, 60, margin_bottom=30)], scroll="y", gap=10),
     at(("frame", whole(200, 100)), ("a", (0, 0, 40, 60)), ("b", (0, 70, 40, 60))), check=scrolls("y", 60), picture="outside")
# content 80+10+80+30 = 200 in a viewport 150 wide: the end is 50.
case("row scroll, a trailing margin counts at the end", "'A trailing margin counts towards the end of the scroll'",
     row_of("frame", 150, 60, [painted("a", 80, 20), painted("b", 80, 20, margin_right=30)], scroll="x", gap=10),
     at(("frame", whole(150, 60)), ("a", (0, 0, 80, 20)), ("b", (90, 0, 80, 20))), check=scrolls("x", 50), picture="outside")
case("col without scroll cuts the same content", "'Nothing scrolls unless it says so'; rule 4",
     column_of("frame", 200, 100, [painted("a", 40, 60), painted("b", 40, 60, margin_bottom=30)], gap=10),
     at(("frame", whole(200, 100)), ("a", (0, 0, 40, 60)), ("b", (0, 70, 40, 60))), check=does_not_scroll)
# a scroller that hugs is 60+10+60+30 = 160 high: the frame's 100 cuts it, and it has nothing to scroll.
case("col scroll that hugs grows and is cut", "'A node that hugs there grows to its content, is cut off by its parent and never scrolls'",
     column_of("frame", 200, 100, [column_of("scroller", None, None, [painted("a", 40, 60), painted("b", 40, 60, margin_bottom=30)], scroll="y", gap=10)]),
     at(("frame", whole(200, 100)), ("scroller", (0, 0, 200, 160)), ("a", (0, 0, 40, 60)), ("b", (0, 70, 40, 60))),
     check=lambda nodes, picture: [] if nodes["scroller"].get("scroll_y_max", 0) == 0 else ["a scroller that hugs scrolls"],
     picture="outside")

# ---------------------------------------------------------------------------------------------------------------------
# A margin where nothing keeps room for it is refused by lumilangcheck and ignored by the panel.
# ---------------------------------------------------------------------------------------------------------------------
# a fill child's share leaves no room for its own margin: b is 50..200, not 70..190.
case("row, a margin along the axis of a growing child", "'Along the main axis of a child that grows it is refused ... put it on a neighbour'",
     row_of("frame", 200, 30, [painted("a", 50, 20), painted("b", "fill", 20, margin_left=20, margin_right=10)]),
     at(("frame", whole(200, 30)), ("a", (0, 0, 50, 20)), ("b", (50, 0, 150, 20))), findings=("error:margin",), logged=("growing box's main axis",))
case("row, a margin along the axis of a grow child", "'Along the main axis of a child that grows it is refused'",
     row_of("frame", 200, 30, [painted("a", 50, 20), painted("b", None, 20, grow=1, margin_right=15)]),
     at(("frame", whole(200, 30)), ("a", (0, 0, 50, 20)), ("b", (50, 0, 150, 20))), findings=("error:margin",), logged=("growing box's main axis",))
case("col, a margin along the axis of a growing child", "'Along the main axis of a child that grows it is refused'",
     column_of("frame", 30, 200, [painted("a", 20, 50), painted("b", 20, "fill", margin_top=20)]),
     at(("frame", whole(30, 200)), ("a", (0, 0, 20, 50)), ("b", (0, 50, 20, 150))), findings=("error:margin",), logged=("growing box's main axis",))
# across the flow it is kept: the child stretches 60 - 10 - 8 = 42 high from y 10.
case("row, a margin across a growing child is kept", "'Across the flow it is kept'",
     row_of("frame", 200, 60, [painted("a", "fill", None, margin_top=10, margin_bottom=8)]),
     at(("frame", whole(200, 60)), ("a", (0, 10, 200, 42))))
case("box, a child's margin is refused and ignored", "'Only a row, col or grid keeps a margin; in a box ... lumilangcheck refuses it and the panel ignores it'",
     node("box", "frame", 100, 100, children=[painted("a", 40, 40, margin_left=20, margin_top=20)]),
     at(("frame", whole(100, 100)), ("a", (0, 0, 40, 40))), findings=("error:margin",), logged=("outside a row, col or grid",))
case("button, a child's margin is refused and ignored", "'Only a row, col or grid keeps a margin; in ... a button ... the panel ignores it'",
     node("button", "frame", 100, 60, padding=0, children=[painted("a", 40, 20, margin_left=12)]),
     at(("frame", whole(100, 60)), ("a", (0, 0, 40, 20))), findings=("error:margin",), logged=("outside a row, col or grid",), picture="outside")
# an arc centres its children: (100-20)/2 = 40.
case("arc, a child's margin is refused and ignored", "'Only a row, col or grid keeps a margin; in ... an arc ... the panel ignores it'",
     node("arc", "frame", 100, 100, value=50, children=[painted("a", 20, 20, margin_left=30)]),
     at(("frame", whole(100, 100)), ("a", (40, 40, 20, 20))), findings=("error:margin",), logged=("outside a row, col or grid",), picture="outside")
case("root, a margin is refused and ignored", "'Only a row, col or grid keeps a margin; ... on the root lumilangcheck refuses it and the panel ignores it'",
     row_of("frame", 100, 30, [painted("a", 40, 20)]),
     at(("root", (0, 0, 320, 240)), ("frame", whole(100, 30)), ("a", (0, 0, 40, 20))), root_keys={"margin": 10}, findings=("error:margin",), logged=("outside a row, col or grid",))

# ---------------------------------------------------------------------------------------------------------------------
# `at` is a percent of the content box, takes no space, and is cut by the box.
# ---------------------------------------------------------------------------------------------------------------------
# 100,100 puts the corner child's centre on the corner: 90..110, half of it past the box. SPEC (Place by position) says the
# panel holds 150 or -20 at the edge and the checker refuses them: only the row is held, and nothing is drawn outside the frame.
case("box, at beyond 0 to 100", "'`at` is a number from 0 to 100'; 'puts a child's centre at that percent of the box'",
     node("box", "frame", 100, 100, children=[painted("a", 20, 20, at=[150, 50]), painted("b", 20, 20, at=[-20, 50]), painted("c", 20, 20, at=[100, 100])]),
     at(("frame", whole(100, 100)), ("a", (None, 40, 20, 20)), ("b", (None, 40, 20, 20)), ("c", (90, 90, 20, 20))), origin=40,
     findings=("error:schema",), picture="outside")
# a 160 square centred in a 100 square is -30..130: it covers the box and is cut at its four sides.
case("box, an at child larger than its box", "'at' child sizes as in a box; rule 4",
     node("box", "frame", 100, 100, children=[painted("a", 160, 160, at=[50, 50])]),
     at(("frame", whole(100, 100)), ("a", (-30, -30, 160, 160))), origin=40)
# a box that holds only at children hugs to its padding: 10+0+10 = 20 square.
case("box, only at children and hugging", "'An at child takes no space, so a box that holds only at children needs its own size'",
     node("box", "frame", "hug", "hug", padding=10, children=[painted("a", 30, 30, at=[50, 50])]),
     at(("frame", whole(20, 20)), ("a", (-5, -5, 30, 30))), origin=40, findings=("warning:at",))

# ---------------------------------------------------------------------------------------------------------------------
# Padding and border sit inside the size: when they leave no room, the children keep their place and the shares are 0.
# ---------------------------------------------------------------------------------------------------------------------
# content box 100-2*60 = -20: a sits at the padding, 60..90; the fill after it is 0 wide.
case("row, padding that leaves no room", "rule 6 'width and height are the whole box: padding and border sit inside them'; rule 3",
     row_of("frame", 100, 100, [painted("a", 30, 30), painted("b", "fill", 30)], padding=60),
     at(("frame", whole(100, 100)), ("a", (60, 60, 30, 30)), ("b", (90, 60, 0, 30))))
case("col, padding that leaves no room", "rule 6; rule 3",
     column_of("frame", 100, 100, [painted("a", 30, 30), painted("b", 30, "fill")], padding=60),
     at(("frame", whole(100, 100)), ("a", (60, 60, 30, 30)), ("b", (60, 90, 30, 0))))
# 50% of a content box of -20 is nothing.
case("row, a percent of a content box with no room", "'Percent is of the content box'; nothing is negative",
     row_of("frame", 100, 100, [painted("a", "50%", 30)], padding=60),
     at(("frame", whole(100, 100)), ("a", (60, 60, 0, 30))), findings=())
# border 10 + padding 45 = 55 a side: the content box is 100-110 = -10, a sits at 55..75.
case("row, padding and border that leave no room", "rule 6; rule 3",
     row_of("frame", 100, 100, [painted("a", 20, 20), painted("b", "fill", 20)], padding=45, style={"border-width": 10, "border-color": "#000000"}),
     at(("frame", whole(100, 100)), ("a", (55, 55, 20, 20)), ("b", (75, 55, 0, 20))))
# padding 9 mm = 60, frame 15 mm = 99: content -21; a is 5 mm = 33 at 60..93.
case("row, padding that leaves no room, mm", "rule 6; Units: mm rounds up",
     row_of("frame", "15mm", "15mm", [painted("a", "5mm", "5mm"), painted("b", "fill", "5mm")], padding="9mm"),
     at(("frame", whole(99, 99)), ("a", (60, 60, 33, 33)), ("b", (93, 60, 0, 33))))

# ---------------------------------------------------------------------------------------------------------------------
# One round board: a class flips the row into a col, and the new main axis is the one that runs out.
# ---------------------------------------------------------------------------------------------------------------------
# 9 mm = 60, 2 mm = 14: as a col 66 wide and 200 high the kids sit at 0, 74, 148 and 222; the last is past the box.
case("round board, a row flipped into a col by the round class", "SPEC 4: 'round' is a class and `when` patches; Size a node: axes swap",
     row_of("frame", 200, 66, [painted("a", "9mm", "9mm"), painted("b", "9mm", "9mm"), painted("c", "9mm", "9mm"), painted("d", "9mm", "9mm")], gap="2mm",
         when={"round": {"type": "col", "width": 66, "height": 200}}),
     at(("frame", whole(66, 200)), ("a", (0, 0, 60, 60)), ("b", (0, 74, 60, 60)), ("c", (0, 148, 60, 60)), ("d", (0, 222, 60, 60))),
     board=ROUND, origin=20)

# ---------------------------------------------------------------------------------------------------------------------
# A label with no size keeps its text and pushes its siblings out; with fill it ends in an ellipsis; clip and wrap.
# The glyph widths are the font's, not SPEC's: what is held is the box, the text the dump reports and where ink is drawn.
# ---------------------------------------------------------------------------------------------------------------------
LONG = "x" * 80
WORDS = " ".join(["word"] * 20)


def label(name, text, width=None, **keys):
    return node("label", name, width, None, text=text, **keys)


def checks(*parts):
    def check(nodes, picture):
        return [problem for part in parts for problem in part(nodes, picture)]
    return check


def shows(identifier, text):
    def check(nodes, picture):
        got = nodes[identifier]["text"]
        return [] if got == text else [f"{identifier} shows {got!r}, SPEC keeps the whole text {text!r}"]
    return check


def ends_in_ellipsis(identifier, text):
    def check(nodes, picture):
        got = nodes[identifier]["text"]
        return [] if got.endswith("...") and len(got) < len(text) else [f"{identifier} shows {got!r}, SPEC cuts it with an ellipsis"]
    return check


def pushes_out(identifier, sibling, row_width):
    def check(nodes, picture):
        text, other = nodes[identifier], nodes[sibling]
        problems = [] if text["w"] > row_width else [f"{identifier} is {text['w']} wide, past the row's {row_width}, SPEC keeps its whole text"]
        return problems + ([] if other["x"] == text["x"] + text["w"] else [f"{sibling} is at {other['x']}, SPEC puts it where {identifier} ends"])
    return check


def draws_text(identifier):
    def check(nodes, picture):
        seen = nodes[identifier]
        ink = sum(1 for line in range(max(seen["y"], 0), min(seen["y"] + seen["h"], len(picture)))
                  for column in range(max(seen["x"], 0), min(seen["x"] + seen["w"], len(picture[0]) // 3)) if picture[line][3 * column:3 * column + 3] != bytes(BLACK))
        return [] if ink else [f"{identifier} draws no text"]
    return check


def lines_of(identifier, reference, lines):
    def check(nodes, picture):
        want = lines * nodes[reference]["h"]
        return [] if nodes[identifier]["h"] == want else [f"{identifier} is {nodes[identifier]['h']} high, SPEC caps it at {lines} lines of {nodes[reference]['h']}: {want}"]
    return check


# no size: the whole text, 640 px for 80 glyphs here, past the 200 px row; b starts where the label ends and is cut off.
case("row, a label with no size pushes its sibling out", "'A label with no size keeps its whole text and pushes its siblings out of the row'",
     row_of("frame", 200, 30, [label("l", LONG), painted("b", 40, 20)]),
     at(("frame", whole(200, 30)), ("l", (0, 0, None, 20)), ("b", (None, 0, 40, 20))),
     check=checks(pushes_out("l", "b", 200), shows("l", LONG), draws_text("l")), picture="outside")
# fill takes what is left, 200-40 = 160, and ends in an ellipsis.
case("row, a label with fill ends in an ellipsis", "'with width fill it takes what is left and ends in an ellipsis'",
     row_of("frame", 200, 30, [label("l", LONG, "fill"), painted("b", 40, 20)]),
     at(("frame", whole(200, 30)), ("l", (0, 0, 160, 20)), ("b", (160, 0, 40, 20))),
     check=checks(ends_in_ellipsis("l", LONG), draws_text("l")), masked=("l",))
# a length of 100 keeps the box; clip keeps all of the text and cuts the ink at the box's edge, b stays at 100.
case("row, a label with a length and text-overflow clip", "'Text that must not move a neighbour takes fill or a length'; text-overflow clip",
     row_of("frame", 200, 30, [label("l", LONG, 100, **{"text-overflow": "clip"}), painted("b", 40, 20)]),
     at(("frame", whole(200, 30)), ("l", (0, 0, 100, 20)), ("b", (100, 0, 40, 20))),
     check=checks(shows("l", LONG), draws_text("l")), masked=("l",))
# max-lines 2 turns wrapping on and caps the box at 2 lines of the one-line label beside it; b is centred in the 2-line track.
case("row, a label with max-lines 2 wraps and is capped", "'max-lines alone turns wrapping on; the box is capped at max-lines line-heights'",
     row_of("frame", 200, 90, [label("l", WORDS, 100, **{"max-lines": 2}), label("one", "one")]),
     at(("frame", whole(200, 90)), ("l", (0, 0, 100, None)), ("one", (100, None, None, None))),
     check=checks(lines_of("l", "one", 2), shows("l", WORDS), draws_text("l")), masked=("l", "one"))
# wrap with 3 lines is 3 line-heights, 60 where one is 20, in a frame 30 high: the frame cuts the lines.
case("row, wrapped lines past the height of the row", "'the box is capped at max-lines line-heights'; rule 4",
     row_of("frame", 200, 30, [label("l", WORDS, 100, **{"text-overflow": "wrap", "max-lines": 3}), label("one", "one")]),
     at(("frame", whole(200, 30)), ("l", (0, 0, 100, None)), ("one", (100, None, None, None))),
     check=checks(lines_of("l", "one", 3), draws_text("l")), masked=("l", "one"))

# ---------------------------------------------------------------------------------------------------------------------
# A grid's cells do not shrink for a child that is too big, and a span past the columns is refused.
# ---------------------------------------------------------------------------------------------------------------------
# cell width (190-3*10)/4 = 40, row height (100-10)/2 = 45; k1 states 70 wide and sits centred: (40-70)/2 = -15;
# k3's min-width does nothing on a stretched cell; k6 states 75 high: 55+(45-75)/2 = 40, and the frame cuts it at 100.
case("grid, a child bigger than its cell", "'one that does sits in the cell, centred'; 'min-width on a stretched child do nothing'; 'equal rows clip'",
     row_of("frame", 190, 100, [painted("k1", 70), painted("k2"), painted("k3", min_width=60), painted("k4"), painted("k5"), painted("k6", None, 75), painted("k7"), painted("k8")], columns=4, gap=10),
     at(("frame", whole(190, 100)), ("k1", (-15, 0, 70, 45)), ("k2", (50, 0, 40, 45)), ("k3", (100, 0, 40, 45)), ("k4", (150, 0, 40, 45)),
        ("k5", (0, 55, 40, 45)), ("k6", (50, 40, 40, 75)), ("k7", (100, 55, 40, 45)), ("k8", (150, 55, 40, 45))), origin=40)
# a span of 4 in 3 columns can never fit: the checker refuses it; the panel gives a a line of its own and starts b on the
# next: cell width (200-2*10)/3 = 60, two rows of (100-10)/2 = 45.
case("grid, a span larger than the columns", "'A child whose span does not fit what is left of the line starts the next line'; span is 1 to the column count",
     row_of("frame", 200, 100, [node("box", "a", span=4), painted("b"), painted("c")], columns=3, gap=10),
     at(("frame", whole(200, 100)), ("a", (0, 0, None, 45)), ("b", (0, 55, 60, 45)), ("c", (70, 55, 60, 45))), findings=("error:grid",))
# 120% is above the 100 the checker allows; the panel still draws a finite box, and the sibling follows it.
case("row, a percent above 100", "'a share of the parent's content box: above 0, at most 100'",
     row_of("frame", 200, 30, [painted("a", "120%", 20), painted("b", 40, 20)]),
     at(("frame", whole(200, 30)), ("a", (0, 0, None, 20)), ("b", (None, 0, 40, 20))), findings=("error:schema",), picture="outside")


# ---------------------------------------------------------------------------------------------------------------------
# The machinery: draw a case, read its tree and picture, and hold both to the numbers above.
# ---------------------------------------------------------------------------------------------------------------------
def panel_colour(hexcolour):
    """The colour as the 16-bit panel shows it: 5, 6 and 5 bits, widened back the way LVGL widens them."""
    red, green, blue = (int(hexcolour[index:index + 2], 16) for index in (1, 3, 5))
    return (((red >> 3) << 3) | (red >> 5), ((green >> 2) << 2) | (green >> 6), ((blue >> 3) << 3) | (blue >> 5))


def prepared(case, bump=False):
    """The document of `case` with each coloured box given its colour, and {id: colour}; `bump` raises every size."""
    frame = copy.deepcopy(case.frame)
    colours = {}

    def visit(entry):
        if entry.pop("_ink", False):
            colours[entry["id"]] = PALETTE[len(colours) % len(PALETTE)]
            entry["style"] = {**entry.get("style", {}), "background-color": colours[entry["id"]]}
        if bump:
            for key in SIZE_KEYS:
                value = entry.get(key)
                if isinstance(value, int) and not isinstance(value, bool):
                    entry[key] = value + 3
                elif isinstance(value, str) and value.endswith("mm"):
                    entry[key] = f"{int(value[:-2]) + 1}mm"
        for child in entry.get("children", []):
            visit(child)

    visit(frame)
    root = {"type": "col", "id": "root", "width": "fill", "height": "fill", "gap": 0, "align": "start", "padding": case.origin,
            "style": {"background-color": "#000000"}, **case.root_keys, "children": [frame]}
    return {"lumilang": 1, "id": "t", "root": root}, colours


def absolute(case):
    """The expected boxes in screen coordinates, `root` being the screen."""
    width, height = case.board[:2]
    shifted = {name: tuple(None if value is None else value + shift for value, shift in zip(place, (case.origin, case.origin, 0, 0)))
               for name, place in case.boxes.items() if name != "root"}
    return {"root": (0, 0, width, height), **shifted}


def clipped(box, clip):
    left, top = max(box[0], clip[0]), max(box[1], clip[1])
    right, bottom = min(box[0] + box[2], clip[0] + clip[2]), min(box[1] + box[3], clip[1] + clip[3])
    return (left, top, max(right - left, 0), max(bottom - top, 0))


def expected_picture(case, outcome, boxes):
    """Rows of RGB: black, then each coloured box in tree order, cut by the box of every ancestor and by the screen;
    {id: the area it shows}. Where a masked node's text is drawn, the picture is taken as drawn."""
    width, height = case.board[:2]
    rows = [bytearray(bytes(BLACK) * width) for _ in range(height)]
    colours, shown = outcome["colours"], {}

    def visit(entry, clip):
        place = boxes.get(entry["id"])
        if entry["id"] in colours:
            if place is None or None in place:
                raise SystemExit(f"{case.name}: the box of {entry['id']} is needed to draw the expected picture")
            area = clipped(place, clip)
            shown[entry["id"]] = area
            for line in range(area[1], area[1] + area[3]):
                rows[line][3 * area[0]:3 * (area[0] + area[2])] = bytes(panel_colour(colours[entry["id"]])) * area[2]
        if place is not None and None not in place:
            clip = clipped(place, clip)
        elif entry.get("children"):
            raise SystemExit(f"{case.name}: the box of {entry['id']} is needed, it cuts its children")
        for child in entry.get("children", []):
            visit(child, clip)

    visit(outcome["document"]["root"], (0, 0, width, height))
    for name in case.masked:
        seen = outcome["nodes"][name]
        area = clipped((seen["x"], seen["y"], seen["w"], seen["h"]), boxes["frame"])
        for line in range(area[1], area[1] + area[3]):
            rows[line][3 * area[0]:3 * (area[0] + area[2])] = outcome["picture"][line][3 * area[0]:3 * (area[0] + area[2])]
    return rows, shown


def differences(got, want):
    """What differs between two pictures, in one line; nothing when they are equal."""
    wrong = [(line, column) for line, (have, expect) in enumerate(zip(got, want)) if have != expect
             for column in range(len(have) // 3) if have[3 * column:3 * column + 3] != expect[3 * column:3 * column + 3]]
    if not wrong:
        return []
    line, column = wrong[0]
    return [f"the picture differs in {len(wrong)} pixels, first at ({column}, {line}): drawn {tuple(got[line][3 * column:3 * column + 3])}, "
            f"SPEC gives {tuple(want[line][3 * column:3 * column + 3])}"]


def mismatches(boxes, nodes):
    problems = []
    for name, place in boxes.items():
        seen = nodes.get(name)
        if seen is None:
            problems.append(f"no node {name}")
            continue
        got = tuple(seen[key] for key in ("x", "y", "w", "h"))
        if any(want is not None and want != have for want, have in zip(place, got)):
            problems.append(f"{name} is at {got}, SPEC arithmetic gives {place}")
    return problems


def finite(nodes):
    """Nothing negative, and every number a whole one."""
    problems = []
    for name, seen in nodes.items():
        for key in ("x", "y", "w", "h", "cx", "cy"):
            value = seen[key]
            if not isinstance(value, int) or isinstance(value, bool) or not math.isfinite(value):
                problems.append(f"{name}.{key} is {value!r}")
        if seen["w"] < 0 or seen["h"] < 0:
            problems.append(f"{name} is {seen['w']} x {seen['h']}")
    return problems


def render(case, directory, index, bump=False):
    """One case drawn at its board: its tree, picture, verdict, log lines, panel and what failed to run."""
    document, colours = prepared(case, bump)
    width, height, dpi, shape = case.board
    stem = Path(directory) / f"{index:03d}{'s' if bump else ''}"
    Path(f"{stem}.lumi.json").write_text(json.dumps(document), encoding="utf-8")
    outcome = {"document": document, "colours": colours, "failed": None}
    run = subprocess.run([str(BIN), "--doc", f"{stem}.lumi.json", "--size", f"{width}x{height}", "--dpi", str(dpi), "--shape", shape,
                          "--out", f"{stem}.png", "--dump", f"{stem}.json", "--verdict"], capture_output=True, text=True)
    if run.returncode:
        return {**outcome, "failed": f"the render exited {run.returncode}: {run.stderr[-300:]}"}

    def refuse(word):
        raise ValueError(f"{word} in the dump")

    dump = json.loads(Path(f"{stem}.json").read_text(), parse_constant=refuse)
    return {**outcome, "panel": dump["panel"], "nodes": {entry["name"]: entry for entry in dump["nodes"] if entry["name"]},
            "picture": read_png(Path(f"{stem}.png"))[2],
            "verdict": next((json.loads(line.split(" ", 1)[1]) for line in run.stderr.splitlines() if line.startswith("@@VERDICT ")), {}),
            "logs": [line for line in (run.stdout + run.stderr).splitlines() if line.startswith(("W (lumilang)", "E (lumilang)"))]}


def outside_frame(picture, edge):
    """The first drawn pixel outside the frame's box, or None."""
    for line, have in enumerate(picture):
        for column in range(len(have) // 3):
            inside = edge[0] <= column < edge[0] + edge[2] and edge[1] <= line < edge[1] + edge[3]
            if not inside and have[3 * column:3 * column + 3] != bytes(BLACK):
                return (column, line)
    return None


def panel_problems(case, outcome):
    """What the panel itself reported: the board it drew, its verdict, its log and its counters."""
    verdict, (width, height, dpi, shape) = outcome["verdict"], case.board
    problems = []
    if outcome["panel"] != {"w": width, "h": height, "dpi": dpi, "shape": shape}:
        problems.append(f"the board is {outcome['panel']}, the case asks for {case.board}")
    if verdict.get("result") != "ESP_OK" or not verdict.get("parsed"):
        problems.append(f"the panel answered {verdict.get('result')}")
    problems += [f"the panel did not log {word!r}" for word in case.logged if not any(word in line for line in outcome["logs"])]
    problems += [f"the panel logged: {line}" for line in outcome["logs"] if not any(word in line for word in case.logged)]
    return problems + [f"the panel did not count {counter}" for counter in case.counted if not verdict.get(counter)]


def picture_problems(case, outcome, boxes):
    if case.picture == "paint":
        return differences(outcome["picture"], expected_picture(case, outcome, boxes)[0])
    stray = outside_frame(outcome["picture"], boxes["frame"]) if case.picture == "outside" else None
    return [f"{stray} is outside the frame and is drawn"] if stray else []


def judge(case, outcome):
    """Every problem one drawn case has against SPEC, as text."""
    if outcome["failed"]:
        return [outcome["failed"]]
    nodes, boxes = outcome["nodes"], absolute(case)
    return (finite(nodes) + mismatches(boxes, nodes) + panel_problems(case, outcome) + picture_problems(case, outcome, boxes)
            + (case.check(nodes, outcome["picture"]) if case.check else []))


def size_classes(board):
    """SPEC 4's classes: round, the short side against 42 mm and 100 mm, the long side against 100 mm, the orientation."""
    width, height, dpi, shape = board
    short, long = (side * 25.4 / dpi for side in sorted((width, height)))
    return [name for name, on in (("round", shape == "round"), ("compact", short < 42), ("regular", 42 <= short <= 100), ("wide", long > 100),
                                  ("portrait", height > width), ("landscape", width >= height)) if on]


CHECK_JS = """import { readFileSync } from "node:fs";
import { checkText } from "@lumilang/check";
const jobs = JSON.parse(readFileSync(process.argv[1], "utf8"));
const out = {};
for (const [name, job] of Object.entries(jobs)) {
  out[name] = checkText(job.text, { manifest: job.manifest, libs: [] }).filter((found) => found.severity !== "info").map((found) => `${found.severity}:${found.rule}`);
}
console.log(JSON.stringify(out));
"""


def findings_of(documents, directory):
    """{index: ["severity:rule", ...]}: what the pinned lumilangcheck says of each document at its case's board, in one node run."""
    base = json.loads((HERE / "manifest.example.json").read_text())
    jobs = {}
    for index, (case, document) in documents.items():
        width, height, dpi, shape = case.board
        jobs[str(index)] = {"text": json.dumps(document), "manifest": {**base, "panel": {"w": width, "h": height, "dpi": dpi, "shape": shape}, "classes": size_classes(case.board)}}
    path = Path(directory) / "checks.json"
    path.write_text(json.dumps(jobs), encoding="utf-8")
    done = subprocess.run(["node", "--no-warnings", "--input-type=module", "-e", CHECK_JS, str(path)], cwd=ROOT, capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(f"lumilangcheck did not run (npm ci first): {done.stderr[-400:]}")
    return {int(index): found for index, found in json.loads(done.stdout).items()}


def judged_findings(case, found):
    if case.findings is None:
        return []
    got, want = sorted(set(found)), sorted(set(case.findings))
    return [] if got == want else [f"lumilangcheck says {got}, SPEC says {want}"]


def slip_unseen(case, outcome):
    """None when the expectation, moved one pixel, is reported by the tree and by the picture; else which was not."""
    boxes = absolute(case)
    name = next(identifier for identifier, place in boxes.items() if identifier not in ("root", "frame") and place[0] is not None)
    if not mismatches({**boxes, name: (boxes[name][0] + 1, *boxes[name][1:])}, outcome["nodes"]):
        return f"{name} moved a pixel in the expected tree is not reported"
    if case.picture == "paint":
        want, shown = expected_picture(case, outcome, boxes)
        area = next((place for place in shown.values() if place[2] and place[3]), None)
        if area:
            want[area[1]][3 * area[0]:3 * area[0] + 3] = bytes(255 - channel for channel in want[area[1]][3 * area[0]:3 * area[0] + 3])
            if not differences(outcome["picture"], want):
                return "a pixel changed in the expected picture is not reported"
    return None


def draw_all(chosen, slips):
    """(outcomes, outcomes with every size raised or [], lumilangcheck findings) of the chosen cases."""
    with tempfile.TemporaryDirectory() as directory, ThreadPoolExecutor(max_workers=4) as pool:
        outcomes = list(pool.map(lambda pair: render(pair[1], directory, pair[0]), chosen))
        raised = list(pool.map(lambda pair: render(pair[1], directory, pair[0], True), chosen)) if slips else []
        found = findings_of({index: (case, outcome["document"]) for (index, case), outcome in zip(chosen, outcomes)}, directory)
    return outcomes, raised, found


def report_known(case, problems):
    """Print a case marked known: red as marked is fine, passing is the failure. True on failure."""
    print(f"XFAIL {case.name}: {problems[0]} ({KNOWN[case.name]})" if problems else f"FAIL  {case.name}: passes now; take it out of KNOWN")
    return not problems


def slip_report(case, outcome, raised_outcome):
    """(the slip nobody saw or None, the first problem of the case with every size raised or None)."""
    slip = slip_unseen(case, outcome)
    if not raised_outcome:
        return slip, None
    raised = judge(case, raised_outcome)
    return slip or (None if raised else "raising every size did not turn the case red"), raised[0][:80] if raised else None


def report(case, outcome, found, raised_outcome):
    """Print one case; True when it counts as a failure."""
    problems = judge(case, outcome) + judged_findings(case, found)
    if case.name in KNOWN:
        return report_known(case, problems)
    slip, raised = (None, None) if problems else slip_report(case, outcome, raised_outcome)
    if problems or slip:
        print(f"FAIL  {case.name} [SPEC 3: {case.citation}]")
        for line in problems or [slip]:
            print(f"        {line}")
        return True
    print(f"ok    {case.name}" + (f"   [sizes raised, red: {raised}]" if raised else ""))
    return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--slips", action="store_true", help="raise every size in each document and demand that the case goes red")
    parser.add_argument("--only", default="", help="run the cases whose name contains this text")
    args = parser.parse_args()
    if not BIN.exists():
        sys.exit(f"{BIN} is not built: python3 lumilang/render_harness/build.py")
    started = time.time()
    chosen = [(index, case) for index, case in enumerate(CASES) if args.only in case.name]
    outcomes, raised, found = draw_all(chosen, args.slips)
    failures = sum(report(case, outcome, found[index], raised[position] if raised else None)
                   for position, ((index, case), outcome) in enumerate(zip(chosen, outcomes)))
    print(f"overspecified layout: {len(chosen)} cases, {failures} failure(s), {time.time() - started:.1f} s")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
