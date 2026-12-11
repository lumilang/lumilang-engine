#!/usr/bin/env python3
# @req UI-42
"""A constant value string under `at` draws as its number; nothing else changes.

    python3 lumilang/test_fold.py

SAME: a `shapes` group whose boxes place themselves with constant expressions (arithmetic,
parentheses, min/max/clamp/pow/floor/round/abs, ?:, decimals; 125 of them across 62 shapes)
draws the frame of its twin reading the same values from state names, and of its twin with plain
numbers. DIFFERENT: an expression naming state, or `tick`, still follows it. FAILS: one that does
not compile draws what an unresolved name draws. Needs `python3 lumilang/render_harness/build.py`.
"""
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
import test_shapes as ts  # noqa: E402  (its render(), check() and BIN are this file's too)
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc, read  # noqa: E402

# (source, value): the value the twin reads from state, exact in binary so both draw the same pixel
CASES = [("100/4", 25), ("2*3+1", 7), ("(1+2)*(3-1)/4", 1.5), ("min(80, 3*30)", 80), ("max(2, 9) - 4", 5),
         ("clamp(150-100, 0, 40)", 40), ("pow(2, 3)*5", 40), ("floor(37.9) + round(0.5)", 38),
         ("abs(0-12.5)", 12.5), ("-(5 - 20)", 15), ("10 ? 60 : 20", 60), ("0 ? 60 : 20", 20),
         ("37.5", 37.5), ("12.25", 12.25)]


def group(children):
    return {"lumilang": 1, "id": "fold", "classes": {"cell": {"background-color": "ok"}, "ink": {"background-color": "accent"}},
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [
                {"type": "shapes", "width": "90%", "height": "90%", "children": children}]}}


def box(x, y, w, h, cls="cell"):
    return {"type": "box", "class": cls, "width": w, "height": h, "at": [x, y]}


def expr(s):
    return calc(s)


def static_polygons(draw, rows):
    # a static polygon (kept as a record, projected at each draw) draws what the same polygon does when something reads state
    still = {"type": "polygon", "class": "ink", "width": "60%", "height": "60%", "at": [50, 50], "rotate": 25, "points": rows}
    live = dict(still, hidden=read("gone", eq=1))
    two = [still, dict(still, at=[30, 40])]
    for name, shapes in (("one", [still]), ("two", two)):
        left = draw(f"static-{name}", group(shapes), {"gone": 0})
        right = draw(f"live-{name}", group([live] + shapes[1:]) if name == "two" else group([live]), {"gone": 0})
        ts.check(left is not None and left == right, f"a static polygon ({name}) draws other than the same polygon read from state")
    ts.check(draw("gone", group([live]), {"gone": 1}) != draw("here", group([live]), {"gone": 0}), "hiding a polygon by state changed nothing")


def main():
    if not ts.BIN.exists():
        print(f"test_fold: {ts.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(tempfile.mkdtemp())

    def draw(name, document, state, *extra):
        return ts.render(tmp, name, document, state, "colour", extra)

    folded, named, state = [], [], {}
    for n, (src, val) in enumerate(CASES):
        state[f"v{n}"] = val
        row = 8 + 6 * (n % 14)
        folded.append(box(expr(src), row, 10, expr(src)))
        named.append(box(expr(f"v{n}"), row, 10, expr(f"v{n}")))
    a, b = draw("folded", group(folded), state), draw("named", group(named), state)
    ts.check(a is not None and a == b, "constant expressions draw other than the same values read from state")

    wide, plain = [], []
    for n in range(62):
        x, y = 4 + (n % 10) * 9, 6 + (n // 10) * 14
        wide.append(box(expr(f"{x * 2} / 2"), expr(f"{y} + 0 * 7"), "6%", "8%"))
        plain.append(box(x, y, "6%", "8%"))
    wide[0]["width"], plain[0]["width"] = expr("6 * 4"), 24
    one, two = draw("wide", group(wide), {}), draw("plain", group(plain), {})
    ts.check(one is not None and one == two, "125 constant expressions draw other than plain numbers")

    live = [box(expr("v"), 30, 20, 20), box(50, expr("floor(tick / 100) % 50"), 20, 20, "ink")]
    s1 = draw("live-1", group(live), {"v": 20}, "--tick", "300")
    ts.check(s1 is not None and s1 != draw("live-2", group(live), {"v": 70}, "--tick", "300"),
             "an expression naming state stopped following state")
    ts.check(s1 is not None and s1 != draw("live-3", group(live), {"v": 20}, "--tick", "2700"),
             "an expression naming tick stopped following the clock")

    mixed = draw("mixed", group([box(expr("2*10"), expr("v"), 20, 20)]), {"v": 70})
    ts.check(mixed is not None and mixed == draw("mixed-twin", group([box(20, expr("v"), 20, 20)]), {"v": 70}),
             "a group mixing a constant and a name draws other than its twin")

    bad = draw("bad", group([box(expr("2 *"), 50, 20, 20)]), {})
    ts.check(bad is not None and bad == draw("gone", group([box(expr("nosuch"), 50, 20, 20)]), {}),
             "an expression that does not compile draws other than an unresolved name")

    # literal `points` are packed by the parser; one expression item keeps the generic path, and both draw alike
    rows = [[10, 90], [50, 10], [90.5, 90], [30.25, 60]]
    rows_x = [[10, 90], [calc("50"), 10], [90.5, 90], [30.25, 60]]
    for kind, wrap in (("shape", lambda p: group([p])),
                       ("widget", lambda points: {"lumilang": 1, "id": "pts", "classes": {"fl": {"fill-color": "accent"}},
                                             "root": {"type": "box", "width": "fill", "height": "fill", "children": [points]}})):
        poly = {"type": "polygon", "class": "ink" if kind == "shape" else "fl", "width": "60%", "height": "60%", "at": [50, 50]}
        one = draw(f"pts-{kind}", wrap(dict(poly, points=rows)), {})
        two = draw(f"pts-{kind}-x", wrap(dict(poly, points=rows_x)), {})
        ts.check(one is not None and one == two, f"literal points in a {kind} draw other than the same points with one expression")

    static_polygons(draw, rows)

    print(f"test_fold: {len(ts.FAILS)} failure(s)" if ts.FAILS else "test_fold: ok")
    return 1 if ts.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
