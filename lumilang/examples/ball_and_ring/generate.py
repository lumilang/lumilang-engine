#!/usr/bin/env python3
"""Generate ball_and_ring.lumi.json - a thermostat for round glass with no words on it. The ball is the room, the ring is
the wish, and the lit pits between them are the way still to go: red where it warms, blue where it cools.

One unit, u = 1/24 of the glass. 32 pits would close the circle 10 u from the middle; 25 are drilled, one per half
degree from 16 to 28, and the ball lies in the quarter without pits when nobody knows the room's temperature.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

GLASS, UNIT_MM = (24, 24), 1.0698
INK, PAPER = "#191410", "#FFFBF7"

# The figures 0-2, 3-5, 6-8 and 9-0, each strip one under the other in cells of 64 x 128.
FIGURES = [(
    "M0 48C0 30 14 16 32 16C50 16 64 30 64 48L64 80C64 98 50 112 32 112C14 112 0 98 0 80ZM12 48L12 80C12 91 21 100 32"
    " 100C43 100 52 91 52 80L52 48C52 37 43 28 32 28C21 28 12 37 12 48ZM12 158L30 144L42 144L42 240L30 240L30 160L12 "
    "173ZM0 297C3 284 14 274 28 272C41 271 55 278 60 291C66 304 63 318 52 328L21 356L62 356L62 368L1 368L1 358L44 "
    "319C51 313 53 304 49 296C46 288 38 283 29 284C20 285 13 291 11 300Z"), (
    "M8 32C13 20 25 14 37 17C48 19 56 31 55 43C53 55 43 64 31 64L31 52C37 52 42 47 43 41C44 35 40 30 34 28C28 27 22 "
    "30 20 36ZM31 52C46 52 59 64 61 79C62 94 52 108 37 111C22 115 7 106 2 91L14 88C17 96 26 102 35 100C44 98 50 89 49"
    " 80C48 71 40 64 31 64ZM41 144L53 144L53 240L41 240ZM0 208L64 208L64 220L0 220ZM39 144L53 144L7 220L-7 220ZM9 "
    "272L57 272L57 284L9 284ZM9 272L21 272L17 323L5 320ZM5 320C13 308 28 303 41 308C54 312 63 325 62 339C61 354 50 "
    "365 36 368C22 370 8 363 3 350L14 345C17 353 26 357 34 356C43 354 49 347 50 338C51 330 45 322 37 319C29 316 20 "
    "319 15 327Z"), (
    "M0 80C0 62 14 48 32 48C50 48 64 62 64 80C64 98 50 112 32 112C14 112 0 98 0 80ZM12 80C12 91 21 100 32 100C43 100 "
    "52 91 52 80C52 69 43 60 32 60C21 60 12 69 12 80ZM42 16L58 16L19 64L4 64ZM0 144L63 144L63 156L0 156ZM51 150L63 "
    "150L28 240L15 240ZM8 296C8 283 19 272 32 272C45 272 56 283 56 296C56 309 45 320 32 320C19 320 8 309 8 296ZM20 "
    "296C20 303 25 308 32 308C39 308 44 303 44 296C44 289 39 284 32 284C25 284 20 289 20 296ZM2 338C2 321 15 308 32 "
    "308C49 308 62 321 62 338C62 355 49 368 32 368C15 368 2 355 2 338ZM14 338C14 348 22 356 32 356C42 356 50 348 50 "
    "338C50 328 42 320 32 320C22 320 14 328 14 338Z"), (
    "M64 48C64 66 50 80 32 80C14 80 0 66 0 48C0 30 14 16 32 16C50 16 64 30 64 48ZM52 48C52 37 43 28 32 28C21 28 12 37"
    " 12 48C12 59 21 68 32 68C43 68 52 59 52 48ZM22 112L6 112L45 64L60 64ZM0 176C0 158 14 144 32 144C50 144 64 158 64"
    " 176L64 208C64 226 50 240 32 240C14 240 0 226 0 208ZM12 176L12 208C12 219 21 228 32 228C43 228 52 219 52 208L52 "
    "176C52 165 43 156 32 156C21 156 12 165 12 176Z")]


def short(value):
    return int(round(value)) if abs(value - round(value)) < .005 else float(f"{value:.2f}")


def at(x, y, box=GLASS):
    """u from a box's middle, as percent of it."""
    return [short(50 + x / box[0] * 100), short(50 + y / box[1] * 100)]


def size(width, height, box=GLASS):
    return {"width": f"{short(width / box[0] * 100)}%", "height": f"{short(height / box[1] * 100)}%"}


def grow(diameter, box=GLASS):
    return {side: f"{{{short(100 / length)}% * {diameter}}}" for side, length in zip(("width", "height"), box)}


SLIDE = {"duration": 700, "timing-function": "ease-in-out"}

# `heat` is 1, 0 or -1, and `heat || held` keeps that value: where it is drawn with, it is compared first.
ACTIVE = "(heat || held)"
AWAKE = f"({ACTIVE} != 0)"
THERE = "(known && heat && held == 0 && abs(target - room) < 0.15)"
APART = f"({ACTIVE} && known && {THERE} == 0)"
SHOWN = f"{ACTIVE} || known == 0 ? target : room"

ROUND, BEDDED = {"border-radius": 100}, {"border-radius": "40mm"}


def line(units):
    return {"border-width": f"{short(units * UNIT_MM)}mm"}


# Worn by one node each, so written on it (UI-52).
OWN = {
    "plate": {"background-color": "#EFE7DE"},
    "light": {"background-color": "#FFFFFF", **BEDDED}, "deep": {"background-color": "#B5AA9C", **BEDDED},
    "shadow": {"background-color": "#CEC2B5", **BEDDED}, "groove": {"background-color": "#DED7CE", **BEDDED},
    "face": {"background-color": PAPER, **BEDDED, "shadow-y": 6, "shadow-blur": 7, "shadow-color": "#6A5338", "shadow-opacity": 45},
    "pit": {"background-color": "#94897A", **ROUND}, "lip": {"background-color": "#FFFFFF", **ROUND},
    "ball": {"background-color": INK, **ROUND, "shadow-y": 4, "shadow-blur": 6, "shadow-opacity": 45},
    "ring": {"border-color": INK, **line(.5), **ROUND, "shadow-y": 5, "shadow-blur": 8, "shadow-opacity": 30},
    "shade": {"border-color": "#524142", **line(.5), **ROUND, "opacity": 40},
    "degree": {"border-color": INK, **line(.25), **ROUND},
}


def place(index, lift=0):
    """Where dot number `index` lies: 0 is 16 degrees, 24 is 28."""
    if not lift:
        return {"radius": 41.67, "angle": f"{{135 + ({index}) * 11.25}}"}
    return [f"{{50 + 41.67 * cos(135 + ({index}) * 11.25)}}", f"{{50 + 41.67 * sin(135 + ({index}) * 11.25) + {lift}}}"]


def paint(look):
    """A look one node alone wears is that node's `style`; a shared one stays a class."""
    return {"style": OWN[look]} if look in OWN else {"class": look}


def ride(look, diameter, index, lift=0):
    side = grow(diameter) if isinstance(diameter, str) else size(diameter, diameter)
    return {"type": "box", **paint(look), **side, "at": place(index, lift)}


def disc(look, diameter, drop=0):
    return {"type": "box", **paint(look), **size(diameter, diameter), "at": at(0, drop)}


# The dots between ball and ring, whichever of the two is further on; one changes its colour only while it has no size.
WAY = ("(i < want || cool || heat < 0 ? 1 : 0.75) * clamp((want - i) * sign(want - here) * 2 - 1.4, 0, 1)"
       " * clamp((i - here) * sign(want - here) * 2.5 - 0.75, 0, 1) * (1 - lost)")
# Their light reaches two dots behind the ball and is out while the ring crosses it.
LIGHT = ("2.5 * (want > here || cool || heat < 0) * clamp(abs(want - here) * 4, 0, 1)"
         " * clamp((want - i) * sign(want - here) * 2 - 1.2, 0, 1) * clamp((i - here) * sign(want - here) / 2 + 1, 0, 1)"
         " * open * (1 - lost) * (1 - abs(drop))")
# After the arrival the light runs out from the ring both ways: dot i comes on as the front passes and dies over the next six.
PASSED = "abs(drop) * 32 - abs(i - want)"
WAVE = f"clamp(min(({PASSED}) * 2 - 2, (8 + abs(i - want) - abs(drop) * 32) / 6), 0, 1) * (near > 0.99)"
# The ball is caught by a ring that is near and rattles three times in its bore; lost, it lies at the bottom.
ROOM = "(here + (want - here) * near + 0.11 * near * sin(drop * 1440) * pow(1 - abs(drop), 2)) * (1 - lost) - 4 * lost"
GOAL = "want - 0.14 * sin(want * 360)"  # the ring rests over a pit and slips between two
RING = "(1.4 + 1.6 * open + 0.25 * grip) * (open > 0.02)"

# The finger's part of the glass: the rim, eight pieces round.
RIM = [{"shape": "poly", "points": points} for points in (
    [[50, -3], [87.5, 12.5], [72.6, 27.4], [50, 18]], [[87.5, 12.5], [103, 50], [82, 50], [72.6, 27.4]],
    [[103, 50], [87.5, 87.5], [72.6, 72.6], [82, 50]], [[87.5, 87.5], [50, 103], [50, 82], [72.6, 72.6]],
    [[50, 103], [12.5, 87.5], [27.4, 72.6], [50, 82]], [[12.5, 87.5], [-3, 50], [18, 50], [27.4, 72.6]],
    [[-3, 50], [12.5, 12.5], [27.4, 27.4], [18, 50]], [[12.5, 12.5], [50, -3], [50, 18], [27.4, 27.4]])]
DIAL = {
    "type": "box", "id": "dial", "hit": RIM, "width": "fill", "height": "fill",
    "drag": {"mode": "relative", "start": "press", "pressed": "held",
             "angle": {"set": "target", "min": 16, "max": 28, "step": 0.5, "ease": {"duration": 240}, "gesture": "circle",
                       "min-angle": 135, "max-angle": 45}},
    "on": {"drag-end": "target.set"},
    "children": [{"type": "shapes", "width": "fill", "height": "fill",
    "binding": {
        "here": {"expr": "(room - 16) * 2", "ease": {"duration": 900, "timing-function": "linear"}},
        "want": {"expr": f"(({SHOWN}) - 16) * 2", "ease": SLIDE},
        "open": {"expr": AWAKE, "ease": {"duration": 500, "timing-function": "ease-in-out"}},
        "grip": {"expr": "held", "ease": {"duration": 180}},
        "cool": "{cools}",  # a server that never sends `cools` leaves this one 0; read in a dot, it would put the dot out
        "lost": {"expr": "known ? 0 : 1", "ease": {"duration": 1400, "timing-function": "bounce"}},
        "near": {"expr": THERE, "ease": {"duration": 200, "timing-function": "ease-in"}},
        # the two seconds after the arrival, below 0 where it cooled: the wave keeps its colour when `heat` is 0 again
        "drop": {"expr": f"{THERE} * heat", "ease": {"duration": 1800, "timing-function": "linear"}},
    },
    "children": [
        {"type": "repeat", "count": 25, "children": [
            ride("{want > here ? 'glow' : 'chill'}", LIGHT, "i"),
            ride("{i < want ? 'ember' : cool || heat < 0 ? 'frost' : 'ash'}", WAY, "i"),
            ride("{drop < 0 ? 'chill' : 'glow'}", f"2.5 * {WAVE} * ({PASSED} < 5)", "i"),
            ride("{drop < 0 ? 'frost' : 'ember'}", WAVE, "i"),
        ]},
        ride("ball", 1.45, ROOM),
        ride("shade", RING, GOAL, "0.9 + 0.7 * grip"),
        ride("ring", RING, GOAL),
        {**ride("shine", 1.8, GOAL, -5.1), "height": grow("0.5 * open")["height"]},
        ride("shine", .9, ROOM, -1.4),
    ]}],
}
BED = [disc("light", 22, .12), disc("deep", 22), disc("shadow", 21.8, .1), disc("groove", 21.5, .25), disc("face", 18)]
PITS = {"type": "shapes", "width": "fill", "height": "fill", "children": [
    {"type": "repeat", "count": 25, "children": [ride("lip", .5, "i", .4292), ride("pit", .5, "i")]}]}

# A drum of ten figures behind a window. `turn` is an odometer's: the last wheel turns with the value, the next one only
# while the last goes from 9 to 0; `detent` holds the value at each half degree, as a pit holds the ring.
DRUM = {
    "params": {"shows": None, "place": None, "detent": 0,
               "value": "{(v - detent * 0.07 * sin(v * 720)) / place}",
               "turn": "{floor(value) + clamp((value % 1 - 1) * place * 10 + 1, 0, 1)}"},
    "root": {"type": "shapes", "binding": {"v": {"expr": "shows", "ease": SLIDE}}, "children": [
        {"type": "path", "class": "ink", "height": f"{{{cells}00%}}", "at": [50, f"{{({first} - turn % 10) * 100}}"],
         "anchor": [50, 0], "rotate": 0, "view": [0, 0, 64, 128 * cells], "d": outlines}
        for first, cells, outlines in zip((0, 3, 6, 9), (3, 3, 3, 2), FIGURES)]},
}
BIG, SMALL, WELL = (12.5, 8), (5.25, 2.75), (1, 6)


def block(box, x, y, children):
    return {"type": "box", **size(*box), "at": at(x, y), "children": children}


def group(children, **binding):
    return {"type": "shapes", "width": "fill", "height": "fill", **({"binding": binding} if binding else {}),
            "children": children}


def drum(name, shows, digit, x, y, cap, box, **more):
    return {"type": "drum", "id": name, "shows": f"{{{shows}}}", "place": digit, **more,
            **size(cap * 2 / 3, cap * 4 / 3, box), "at": at(x, y, box)}


def point(diameter, x, y, box):
    return {"type": "box", "class": "ink", **size(diameter, diameter, box), "at": at(x, y, box)}


def veil(rest, when, then, duration):
    """Paper over the figures: a path does not take its box's opacity."""
    return {"type": "box", "class": "paper", "width": "fill", "height": "fill", "at": [50, 50],
            "style": {"background-opacity": rest},
            "while": [{"state": f"{{{when}}}", "background-opacity": then, "duration": duration}]}


ASLEEP = veil(0, f"{ACTIVE} == 0", 50, 700)
HOLD = {"detent": "{held || heat != 0}"}  # AWAKE without its brackets: a drum's `at` written out stays within 8 levels
WANTED = block(BIG, 0, 0, [
    drum("ten", SHOWN, 10, -4, 0, 6, BIG, **HOLD), drum("one", SHOWN, 1, .5, 0, 6, BIG, **HOLD),
    drum("half", SHOWN, .1, 5, 1.5, 3, BIG, **HOLD),
    group([point(.75, 3.25, 2.625, BIG), {"type": "box", **paint("degree"), **grow("1.5 * open", BIG), "at": at(5, -2.25, BIG)}],
          open={"expr": AWAKE, "ease": {"duration": 500}}), ASLEEP])
NOW = block(SMALL, 1.85, -5, [
    drum("ten_now", "room", 10, -1.85, 0, 2, SMALL), drum("one_now", "room", 1, -.25, 0, 2, SMALL),
    drum("tenth_now", "room", .1, 1.75, 0, 2, SMALL), group([point(.36, .75, .82, SMALL)]), veil(100, APART, 0, 250)])
# The room's dot: the small number's degree sign while the two differ, then it falls into the large one's ring.
DOT = block(WELL, 5, -3.4375, [
    group([{"type": "box", "class": "ink", **grow("0.775 * seen", WELL), "at": [50, "{13.54 + fall * 56.25}"]}],
          fall={"expr": f"{APART} ? 0 : 1", "ease": {"duration": 900, "timing-function": "bounce"}},
          seen={"expr": "known", "ease": {"duration": 300}}), ASLEEP])

CLASSES = {
    "paper": {"background-color": PAPER},
    "ember": {"background-color": "#E5401F", **ROUND}, "ash": {"background-color": "#B3A794", **ROUND},
    "glow": {"background-color": "#FF7A3C", "fill-glow": 100, "opacity": 75},
    "frost": {"background-color": "#1C6FDC", **ROUND}, "chill": {"background-color": "#3C9BFF", "fill-glow": 100, "opacity": 75},
    "ink": {"background-color": INK, "fill-color": INK, **ROUND},
    "shine": {"background-color": "#FFFFFF", "fill-glow": 100, "opacity": 60},
}


def build_doc():
    return {"lumilang": 1, "id": "ball_and_ring", "components": {"drum": DRUM}, "classes": CLASSES,
            "root": {"type": "box", "width": "fill", "height": "fill", **paint("plate"),
                     "children": [*BED, PITS, DIAL, NOW, WANTED, DOT]}}


STATE = {"target": 21.5, "room": 19.5, "heat": 1, "cools": 1, "known": 1, "held": 0}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
