#!/usr/bin/env python3
# @req UI-30 @req UI-36
"""A bound value's range and reading are not cut to whole numbers: `{"$": "v", "min": 0, "max": 1}` on a bar draws 0.5
half full.

    python3 lumilang/test_bound_range.py [--keep DIR] [--print] [--san]

Each kind is drawn by render_harness over a sweep of ranges (0..1, 0..0.1, -1..1, 0..100000, 0.25..0.75, -0.5..0.5) and
fractions of them, and what it drew is read back off the pixels: a bar's fill and a slider's knob in pixels, an arc's
and a needle's angle in degrees. The reference is exact: computed here in Fraction arithmetic (a bar's fill is floor(span x fraction) pixels), or what the
same widget draws given the exact figure in whole numbers, which the renderer has always drawn right (an arc's sweep on a
0..270 range at floor(270 x fraction) degrees, as lv_arc truncates; a needle's tip the same; a slider's knob on
0..1000000). A fill is a whole number of pixels and an angle a whole number of degrees, so the error allowed is that
quantum and the Q16 grid (2^-16 of a unit, the grid expressions compute on): one floor under the exact value where a
decimal falls just short of a whole pixel or degree on it, and what the measuring itself reads (a quarter degree).
`--print` shows each kind's worst errors. Needs `python3 lumilang/render_harness/build.py` (and `--sanitize` for --san).
"""
import argparse
import json
import math
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

import test_while as while_tests
from displaysim import read_png
from test_while import Run, fail
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc  # noqa: E402
import libdoc  # noqa: E402

RANGES = ((0, 1), (0, Fraction(1, 10)), (-1, 1), (0, 100000), (Fraction(1, 4), Fraction(3, 4)), (Fraction(-1, 2), Fraction(1, 2)))
FRACTIONS = (Fraction(3, 100), Fraction(1, 10), Fraction(1, 4), Fraction(1, 3), Fraction(1, 2), Fraction(3, 5),
             Fraction(77, 100), Fraction(9, 10), Fraction(99, 100))
WHOLE = 1000000   # the whole-number twin of a range: 0..WHOLE
BACKGROUND = (24, 16, 8)
MILLIMETRE = 150 / 25.4   # the harness draws at 150 dpi
PAD = 3 * MILLIMETRE


def decimal(value):
    """A Fraction as the JSON number a document writes: at most six decimals, the exact text the state carries."""
    return float(round(Fraction(value), 6))


_SENT = {}


def sent(doc):
    """`doc` as a panel is sent it: a `needle` reaches it lowered to its std instance."""
    text = json.dumps(doc)
    if text not in _SENT:
        with tempfile.TemporaryDirectory() as scratch:
            written = Path(scratch) / "p.lumi.json"
            written.write_text(text)
            _SENT[text] = json.loads(libdoc.resolved_text(written))
    return _SENT[text]


def bound_doc(kind, low, high):
    value = {"$": "v", "min": decimal(low), "max": decimal(high)}
    if kind == "needle":
        node = {"type": "line", "id": "n", "width": "30mm", "height": "30mm", "style": {"stroke-color": "danger", "stroke-width": 3},
                "needle": {"value": value, "length": 90, "from": 0, "to": 270}}
    else:
        size = dict(width="50mm", height="8mm") if kind in ("bar", "slider") else dict(width="30mm", height="30mm")
        node = {"type": kind, "id": "w", "value": value, **size}
    doc = {"lumilang": 1, "id": "p", "root": {"type": "col", "padding": "3mm", "children": [node]}}
    return sent(doc) if kind == "needle" else doc


def distance(first, second):
    return sum((one - other) ** 2 for one, other in zip(first, second))


class Picture:
    """One document drawn at a reading: pixels by (x, y). `value` may be a list of readings applied 100 ms apart, each
    in a state of its own (`n`)."""

    def __init__(self, run, doc, value, *extra):
        steps = ("--step-ms", 100, "--tick", 100 * len(value) + 300) if isinstance(value, list) else ("--tick", 0)
        state = [{"v": reading, "n": n} for n, reading in enumerate(value)] if isinstance(value, list) else {"v": value}
        out = run.png(doc, "--state", run.state("bound", state), *steps, *extra)
        self.rows = read_png(out)[2] if out else None
        self.log = run.log

    def at(self, x, y):
        return tuple(self.rows[int(round(y))][int(round(x)) * 3:int(round(x)) * 3 + 3])

    def row(self, y):
        return [self.at(x, y) for x in range(320)]

    @staticmethod
    def at_row(run, doc, state, tick, y):
        out = run.png(doc, "--state", state, "--step-ms", 100, "--tick", tick)
        rows = read_png(out)[2]
        return [tuple(rows[int(round(y))][x * 3:x * 3 + 3]) for x in range(320)]


def neighbours(exact, unit):
    """The whole numbers a truncating widget may draw `exact` as: its floor, and the next where `exact` stands within a
    Q16 step's worth (0.05 of a pixel or degree) under it, or the one before where it stands that far over."""
    return math.floor((exact - Fraction(1, 20)) / unit) * unit, math.floor((exact + Fraction(1, 20)) / unit) * unit


def bar_fill(run):
    """Filled pixels along the bar's middle row: those nearer the full bar's fill than the empty bar's track."""
    y = PAD + 4 * MILLIMETRE
    whole = bound_doc("bar", 0, 100)
    track = next(colour for colour in Picture(run, whole, 0).row(y) if colour != BACKGROUND)
    fill = next(colour for colour in Picture(run, whole, 100).row(y) if colour not in (BACKGROUND, track))

    def measure(doc, value):
        shown = [colour for colour in Picture(run, doc, value).row(y) if colour != BACKGROUND]
        return float(sum(1 for colour in shown if distance(colour, fill) < distance(colour, track)))
    span = measure(whole, 100)
    return measure, lambda fraction: tuple(float(whole) for whole in neighbours(Fraction(span) * fraction, 1)), 0.0


def slider_knob(run):
    """The knob's middle along the slider's middle row: the brightest colour the full slider shows."""
    y = PAD + 4 * MILLIMETRE
    knob = max(set(Picture(run, bound_doc("slider", 0, 100), 100).row(y)) - {BACKGROUND}, key=sum)

    def measure(doc, value):
        columns = [x for x, colour in enumerate(Picture(run, doc, value).row(y)) if colour == knob]
        return (min(columns) + max(columns)) / 2 if columns else math.nan
    return measure, lambda fraction: (measure(bound_doc("slider", 0, WHOLE), math.floor(fraction * WHOLE)),) * 2, 1.3


def arc_degrees(run):
    """The swept part's end, in degrees round the ring's middle line from 135, the track's start."""
    centre = PAD + 15 * MILLIMETRE
    whole = bound_doc("arc", 0, 100)
    full, empty = Picture(run, whole, 100), Picture(run, whole, 0)
    ring = [along for along in range(100) if full.at(centre + along, centre) != BACKGROUND]
    middle = (ring[0] + ring[-1]) / 2
    sweep, track = full.at(centre + middle, centre), empty.at(centre + middle, centre)

    def measure(doc, value):
        shot, count = Picture(run, doc, value), 0
        for step in range(1080):
            angle = math.radians(135 + step * 0.25)
            colour = shot.at(centre + middle * math.cos(angle), centre + middle * math.sin(angle))
            if distance(colour, sweep) < distance(colour, track):
                count += 1
            elif count:
                break
        return count * 0.25
    # whole degrees on a 0..270 range are the sweep as lv_arc keeps it: floor(270 x fraction)
    return measure, lambda fraction: tuple(measure(bound_doc("arc", 0, 270), whole) for whole in neighbours(270 * fraction, 1)), 0.3


def needle_degrees(run):
    """The needle's tip, degrees clockwise from three o'clock: the stroke's pixel farthest from the box's middle."""
    centre = PAD + 15 * MILLIMETRE
    box = [(x, y) for y in range(int(PAD), int(PAD + 30 * MILLIMETRE)) for x in range(int(PAD), int(PAD + 30 * MILLIMETRE))]
    probe = Picture(run, bound_doc("needle", 0, 100), 100)
    stroke = max({probe.at(x, y) for x, y in box} - {BACKGROUND}, key=lambda colour: colour[0] - colour[1])

    def measure(doc, value):
        shot = Picture(run, doc, value)
        best = max(((math.hypot(x - centre, y - centre), x, y) for x, y in box if distance(shot.at(x, y), stroke) < 1500), default=None)
        return math.degrees(math.atan2(best[2] - centre, best[1] - centre)) % 360 if best else math.nan
    return measure, lambda fraction: tuple(measure(bound_doc("needle", 0, 270), whole) for whole in neighbours(270 * fraction, 1)), 0.6


def sweep(run, name, calibrate, show):
    """Every range at every fraction against the exact value: a pixel count or a whole degree the widget may truncate to."""
    measure, exact, noise = calibrate(run)
    worst = 0.0
    for low, high in RANGES:
        doc = bound_doc(name, low, high)
        for fraction in FRACTIONS:
            value = decimal(Fraction(low) + (Fraction(high) - Fraction(low)) * fraction)
            here = (Fraction(str(value)) - Fraction(low)) / (Fraction(high) - Fraction(low))   # the state's decimal text, not its float
            got, (near, far) = measure(doc, value), exact(here)
            if name == "bar" and far < 2:
                continue   # a fill of a pixel or none is not drawn, as lv_bar's
            worst = max(worst, near - got, got - far, 0.0)
            if math.isnan(got) or not near - noise <= got <= far + noise:
                fail(f"{name} {float(low)}..{float(high)} at {value}: drew {got}, exactly {float(near)} to {float(far)}")
    if show:
        print(f"  {name}: worst error {worst:.2f} {'px' if name in ('bar', 'slider') else 'degrees'} outside the exact value's truncations")


def differs(first, second):
    return sum(1 for row_first, row_second in zip(first.rows, second.rows) for x in range(0, len(row_first), 3)
               if row_first[x:x + 3] != row_second[x:x + 3])


def check_patch(run):
    """A reading that arrives after the build (a patch) draws what the same reading drew at the build, pixel for pixel."""
    for kind in ("bar", "slider", "arc", "needle"):
        for low, high, value in ((0, 1, 0.3), (0, Fraction(1, 10), 0.07), (-1, 1, -0.45), (0, 100000, 12345), (Fraction(1, 4), Fraction(3, 4), 0.6)):
            doc = bound_doc(kind, low, high)
            built, patched = Picture(run, doc, value), Picture(run, doc, [decimal(low), value])
            if differs(built, patched):
                fail(f"{kind} {float(low)}..{float(high)}: {value} patched in draws {differs(built, patched)} pixels other than built")


def check_ease(run):
    """An eased reading sweeps between fractions, not between whole numbers: half way on 0..1 is a quarter of the way to 0.5."""
    doc = bound_doc("bar", 0, 1)
    doc["root"]["children"][0]["value"]["ease"] = {"timing-function": "linear", "duration": 400}
    y = PAD + 4 * MILLIMETRE
    state = run.state("ease", [{"v": 0}, {"v": 0.5}])
    track = next(colour for colour in Picture(run, doc, 0).row(y) if colour != BACKGROUND)
    fill = next(colour for colour in Picture(run, doc, 1).row(y) if colour not in (BACKGROUND, track))
    reach = lambda tick: sum(1 for colour in Picture.at_row(run, doc, state, tick, y) if colour != BACKGROUND and distance(colour, fill) < distance(colour, track))
    span = sum(1 for colour in Picture(run, bound_doc("bar", 0, 1), 1).row(y) if colour == fill)
    quarter, done = reach(300), reach(900)
    if abs(quarter - span / 4) > 3 or abs(done - span / 2) > 1:
        fail(f"an eased bar 0..1 from 0 to 0.5 over 400 ms: {quarter} px at 200 ms of a {span} px bar (a quarter is {span / 4}), {done} px at rest (half is {span / 2})")


def with_change(doc):
    doc["root"]["children"][0]["on"] = {"change": "w.set"}   # a slider that reports is one the keys can focus
    return doc


def grid_shift(low, high):
    """The grid the SPEC states: the finest under 2^18 steps for the span and 2^29 for an end, at most Q16."""
    bits = lambda x: 0 if abs(x) < 1 else math.frexp(abs(x))[1]
    return max(0, min(16, 18 - bits(high - low), 29 - max(bits(low), bits(high))))


def scale_numbers(run, low, high, ticks, every=1):
    node = {"type": "scale", "width": "40mm", "height": "40mm", "scale-mode": "round-inner", "scale-ticks": ticks,
            "scale-major-every": every, "scale-labels": True, "min": decimal(low), "max": decimal(high)}
    run.png({"lumilang": 1, "id": "s", "root": {"type": "col", "padding": "3mm", "children": [node]}}, "--scale-text")
    return next((line.split(" ", 2)[2] for line in run.err.splitlines() if line.startswith("@@SCALE")), None)


def check_scale_numbers(run):
    """A scale writes the decimals its numbers need, and the whole numbers a whole range has always had (every tick's, as
    the harness lists them: the ones at a major tick are what is drawn)."""
    for (low, high, ticks, every), want in (
            ((0, 100, 6, 1), "0,20,40,60,80,100"), ((-60, 10, 15, 2), ",".join(str(number) for number in range(-60, 11, 5))),
            ((0, 1, 6, 1), "0.0,0.2,0.4,0.6,0.8,1.0"), ((-1, 1, 5, 1), "-1.0,-0.5,0.0,0.5,1.0"),
            ((Fraction(1, 2), Fraction(5, 2), 5, 2), "0.5,1.0,1.5,2.0,2.5"), ((0, Fraction(1, 4), 5, 1), "0.0000,0.0625,0.1250,0.1875,0.2500"),
            ((0, 10, 4, 1), "0.0,3.3,6.7,10.0"), ((0, Fraction(1, 1000), 6, 1), "0.0000,0.0002,0.0004,0.0006,0.0008,0.0010"),
            ((0, 100000, 6, 1), "0,20000,40000,60000,80000,100000")):
        got = scale_numbers(run, low, high, ticks, every)
        if got != want:
            fail(f"scale {float(low)}..{float(high)} in {ticks} ticks writes {got}, not {want}")


def check_unsupported(run):
    """An arc or slider over a range of fractions (or one unit) reports whole numbers: said in the log and counted; a range of whole numbers says nothing."""
    for kind, low, high, said in (("slider", 0, 1, True), ("arc", Fraction(1, 4), Fraction(3, 4), True), ("slider", 0, 100, False), ("arc", 10, 30, False),
                                  ("bar", 0, 1, False)):
        run.png(bound_doc(kind, low, high), "--state", run.state("bound", {"v": decimal(low)}), "--verdict")
        counted, logged = '"sizes_clamped":0' not in run.err, "reports whole numbers" in run.log
        if counted != said or logged != said:
            fail(f"a {kind} over {float(low)}..{float(high)}: counted {counted}, logged {logged}, wanted both {said}")


def check_toggle_and_flow(run):
    """A toggle is on for any whole reading but 0 (a fraction reads off, as it always did); a flow of 0..1 at 0.5 runs as one of 0..1000000 at 500000 (a grid of whole
    numbers) does, and at rest at 0."""
    toggle = lambda value: {"lumilang": 1, "id": "t", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "toggle", "id": "w", "value": {"$": "v"}}]}}
    for value, checked in ((0, False), (0.5, False), (1, True), (1.9, True), (-1, True), (0.00001, False)):
        run.png(toggle(value), "--state", run.state("bound", {"v": value}), "--dump", str(run.tmp / "toggle.dump.json"))
        state = next((node["state"] for node in json.loads((run.tmp / "toggle.dump.json").read_text())["nodes"] if node["type"] == "toggle"), None)
        if state is None or ("checked" in state) != checked:
            fail(f"toggle bound to {value}: state {state}, checked should be {checked}")
    flow = lambda low, high: {"lumilang": 1, "id": "f", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "line", "id": "l", "width": "60mm", "height": "20mm", "points": [[0, 50], [100, 50]], "style": {"stroke-width": 3},
         "motion": {"kind": "flow", "count": 5, "value": {"$": "v", "min": decimal(low), "max": decimal(high)}}}]}}
    at_rest, running = Picture(run, flow(0, 1), 0, "--tick", 1500), Picture(run, flow(0, 1), 0.5, "--tick", 1500)
    twin = Picture(run, flow(0, WHOLE), WHOLE // 2, "--tick", 1500)
    if not differs(at_rest, running):
        fail("a flow of 0..1 at 0.5 draws what it draws at 0: its reading was cut to a whole number")
    if differs(running, twin):
        fail(f"a flow of 0..1 at 0.5 draws {differs(running, twin)} pixels other than one of 0..{WHOLE} at {WHOLE // 2}")


def check_flow_and_trend_patch(run):
    """A flow and a trend take the reading a patch brings on their own grid: the flow's dots start for 0.5 on 0..1, and a
    trend of 0..1 draws the readings 0.25, 0.5, 0.75 as one of 0..1000000 (a grid of whole numbers) draws 250000, 500000,
    750000."""
    flow = lambda: {"lumilang": 1, "id": "f", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "line", "id": "l", "width": "60mm", "height": "20mm", "points": [[0, 50], [100, 50]], "style": {"stroke-width": 3},
         "motion": {"kind": "flow", "count": 5, "value": {"$": "v", "min": 0, "max": 1}}}]}}
    if not differs(Picture(run, flow(), 0, "--tick", 1500), Picture(run, flow(), [0, 0.5], "--tick", 1500)):
        fail("a flow of 0..1 patched from 0 to 0.5 draws what it draws at rest")
    trend = lambda high, key="trend": {"lumilang": 1, "id": "t", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "line", "id": "l", "width": "60mm", "height": "30mm", "style": {"stroke-width": 2},
         key: {"value": {"$": "v"}, "count": 4, "min": 0, "max": high}}]}}
    readings = [0.25, 0.5, 0.75, 0.25]
    mismatch = differs(Picture(run, trend(1), readings), Picture(run, trend(WHOLE), [reading * WHOLE for reading in readings]))
    if mismatch:
        fail(f"a trend of 0..1 draws {mismatch} pixels other than one of 0..{WHOLE} at the same fractions")
    if not differs(Picture(run, trend(1), readings), Picture(run, trend(1), [0.25] * 4)):
        fail("a trend of 0..1 draws a flat line for readings that rise and fall")
    if differs(Picture(run, trend(1), readings), Picture(run, trend(1, "poc-trend"), readings)):   # @req FMT-4: its name before
        fail("a trend written `poc-trend` does not draw what `trend` draws")
    for gone in ("unavailable", "", None):   # @req UI-38
        if differs(Picture(run, trend(1), [0.25, 0.75, gone]), Picture(run, trend(1), [0.25, 0.75, 0.75])):
            fail(f"a trend whose value turns {gone!r} does not hold its last reading")


def check_component_range(run):
    """A component's range end is a parameter: a fraction passes through, so its bar fills as one written with the literal."""
    component = {"lumilang": 1, "id": "colour", "components": {"gauge": {"params": {"hi": 1}, "root": {
        "type": "bar", "id": "w", "width": "50mm", "height": "8mm", "value": {"$": "v", "min": 0, "max": {"param": "hi"}}}}},
        "root": {"type": "col", "padding": "3mm", "children": [{"type": "gauge", "id": "g", "hi": 0.5}]}}   # its state key is g.v
    y = PAD + 4 * MILLIMETRE
    fill = lambda doc, key, value: read_png(run.png(doc, "--state", run.state("param", {key: value}), "--tick", 0))[2][int(y)]
    literal = bound_doc("bar", 0, 0.5)
    for value in (0.1, 0.25, 0.4):
        got, want = fill(component, "g.v", value), fill(literal, "v", value)
        if got != want:
            fail(f"a component bar over 0..{{param 0.5}} at {value} draws another row of pixels than the literal's 0..0.5")
    if fill(component, "g.v", 0.1) == fill(component, "g.v", 0.4):
        fail("a component bar of 0..0.5 draws 0.1 and 0.4 alike")


def check_edges(run):
    """A reading past the range draws the end; a range end that is no number is counted, the default range drawn."""
    for value, same_as in ((5, 1), (-3, 0), (1e300, 1), (-1e300, 0)):
        if differs(Picture(run, bound_doc("bar", 0, 1), value), Picture(run, bound_doc("bar", 0, 1), same_as)):
            fail(f"a bar of 0..1 at {value} does not draw what it draws at {same_as}")
    doc = bound_doc("bar", 0, 1)
    doc["root"]["children"][0]["value"]["max"] = calc("1")
    shot = Picture(run, doc, 50, "--verdict")
    counted = '"sizes_clamped":0' not in run.err
    if differs(shot, Picture(run, bound_doc("bar", 0, 100), 50)) or not counted:
        fail("a bound range end that is an expr is not read as the default and counted in sizes_clamped and logged")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--keep", metavar="DIR")
    parser.add_argument("--print", action="store_true")
    parser.add_argument("--san", action="store_true")
    args = parser.parse_args()
    if args.san:
        while_tests.BIN = while_tests.BIN.with_name("render_harness-san")
    if not while_tests.BIN.exists():
        print(f"test_bound_range: {while_tests.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    directory = Path(args.keep or tempfile.mkdtemp())
    directory.mkdir(parents=True, exist_ok=True)
    run = Run(directory)
    for name, calibrate in (("bar", bar_fill), ("slider", slider_knob), ("arc", arc_degrees), ("needle", needle_degrees)):
        sweep(run, name, calibrate, args.print)
    for check in (check_patch, check_ease, check_unsupported, check_toggle_and_flow, check_flow_and_trend_patch, check_component_range, check_edges):
        check(run)
    print(f"test_bound_range: {'FAIL' if while_tests.FAILS else 'ok'} ({len(while_tests.FAILS)} failure(s))")
    return 1 if while_tests.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
