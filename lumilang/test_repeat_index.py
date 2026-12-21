#!/usr/bin/env python3
# @req UI-59
"""A repeat's index read in points, hiding and class draws what the same lines with the index written in draw.

    python3 lumilang/test_repeat_index.py

SAME: a repeat of 14 lines whose points, `hidden` and class read the index through every operation the value language
has (trig, floor, ceil, round, abs, sign, sqrt, log10, rand, pow, atan2, hypot, wrap, min, max, clamp, %, ?:, ==, !=, <,
>, &&, ||, !) draws the frame of 14 single lines with the index written in as a number. DIFFERENT: moving one
instance's angle changes the frame. Needs `python3 lumilang/render_harness/build.py`.
"""
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
import test_shapes as shapes_test  # noqa: E402  (its render(), check() and BIN are this file's too)

COUNT = 14
POINTS = [["50 + 40 * cos(10 + k * 23.5)", "50 + 40 * sin(10 + k * 23.5)"],
          ["20 + hypot(k, 3) * 2 + wrap(k * 7, 5) + sign(k - 7) * 2", "30 + rand(k) * 9 + ceil(log10(k + 1) * 3) + tan(k * 5)"],
          ["50 + clamp(abs(k - 6) * 5, 8, 30) * cos(k * 23.5 + (k % 2 == 0 ? 4 : -4))",
           "50 + max(min(pow(k, 1.5), 30), sqrt(k + 2)) * sin(k * 23.5) + (k > 5 && k != 9 || !(k - 2) ? 3 : round(k / 4))"
           " + floor(atan2(k, 3) / 30) - (k < 3)"]]
HIDDEN = "k % 5 == 4"
CLASS = "k % 3 == 0 ? 'a' : 'b'"


def line(index=None):
    """The repeat's child (index None) or instance `index` with its index written in."""
    def put(expression):
        return "{" + (expression if index is None else expression.replace("k", f"({index})")) + "}"
    return {"type": "line", "class": [put(CLASS)], "style": {"stroke-width": 3}, "hidden": put(HIDDEN),
            "points": [[put(x), put(y)] for x, y in POINTS]}


def group(children):
    return {"lumilang": 1, "id": "trace", "classes": {"a": {"stroke-color": "accent"}, "b": {"stroke-color": "fg"}},
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [
                {"type": "shapes", "width": "90%", "height": "90%", "children": children}]}}


def main():
    if not shapes_test.BIN.exists():
        print(f"test_repeat_index: {shapes_test.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    scratch = Path(tempfile.mkdtemp())
    run = shapes_test.render(scratch, "run", group([{"type": "repeat", "count": COUNT, "as": "k", "children": [line()]}]), {}, "colour")
    singles = [line(index) for index in range(COUNT)]
    each = shapes_test.render(scratch, "each", group(singles), {}, "colour")
    shapes_test.check(run is not None and run == each, "a repeat draws other than its instances written out one by one")
    singles[5]["points"][0][0] = singles[5]["points"][0][0].replace("23.5", "24.5")
    shapes_test.check(each != shapes_test.render(scratch, "moved", group(singles), {}, "colour"), "moving one instance changed nothing")
    print(f"test_repeat_index: {len(shapes_test.FAILS)} failure(s)" if shapes_test.FAILS else "test_repeat_index: ok")
    return 1 if shapes_test.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
