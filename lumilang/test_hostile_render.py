#!/usr/bin/env python3
"""A `%` of a parent sized by its content resolves parent first (SPEC.md "Layout resolution order"), so LVGL is
never handed sizes that ask for each other: the B-F03 corpus documents, which made LVGL give up its layout and assert
(a restart on the panel), render through render_harness (real lumilang.c, real LVGL, sanitised) at 480x480 and 320x240,
two 50% boxes in a hugging col are 0/0 alone and 50/50 beside a 100 px sibling, two bound 60% ones beside a
20 px one are 12/12, where they grew without end, and a `min-height` or a grid leaves such a share a share, and a box that
centres or ends its children sizes a 100% across it from the start (30 px beside a 30 px sibling, where the centred one drew 41 and the
end-aligned one never settled), and a share that grows holds the size its row gave it while the row is measured, and a slider
of the widest range reports the end a tap in its padding is past (not the other) and, across the box less its padding, the
tap's share of it, and an arc or a scale over a range of millions draws what the same range scaled down draws, and an arc,
bar, slider or needle that eases across a jump of millions settles on the value it was given.

    python3 lumilang/test_hostile_render.py      (`python3 lumilang/render_harness/build.py` first)

@req SEC-22
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import libdoc  # noqa: E402

BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
CORPUS = ROOT / "lumilang" / "fixtures" / "hostile"   # two cases of the 2026-10 hardening corpus
SANITIZER = ("ERROR: AddressSanitizer", "runtime error:", "ERROR: LeakSanitizer")
fails = []


def renders(doc, size, dump=None, extra=(), keep=None):
    with tempfile.TemporaryDirectory() as tmp:
        out = keep or Path(tmp) / "o.png"
        more = ["--dump", str(dump)] if dump else []
        more += extra
        r = subprocess.run([str(BIN), "--doc", str(doc), "--size", size, "--dpi", "163", "--out", str(out), *more],
                           capture_output=True, text=True, timeout=120,
                           env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
        bad = next((m for m in SANITIZER if m in r.stderr), None)
        if r.returncode or bad or not out.exists():
            fails.append(f"{doc.name} at {size}: exit {r.returncode}: {r.stderr.strip()[-400:]}")
        return r.stdout + r.stderr


def laid_out(text, names):
    """The (y, width, height) of the nodes `names` (a regex class) once `text` is drawn at 480x480, in tree order."""
    with tempfile.TemporaryDirectory() as tmp:
        doc, dump = Path(tmp) / "doc.lumi.json", Path(tmp) / "tree.json"
        doc.write_text(text)
        renders(doc, "480x480", dump)
        tree = dump.read_text() if dump.exists() else ""
    return [tuple(map(int, match.groups())) for match in re.finditer(r'"name":"[' + names + r']","type":"[a-z_]+","x":-?\d+,"y":(-?\d+),"w":(\d+),"h":(\d+)', tree)]


def boxes(text, names):
    """The laid-out (y, height) of the nodes `names`, as laid_out()."""
    return [(y, height) for y, _, height in laid_out(text, names)]


def heights(text, names):
    return [height for _, height in boxes(text, names)]


WIDEST = 536870911   # LUMILANG_BOUND_MAX, the end of a bound range
SLIDER_PADDINGS, SLIDER_TAPS = (0, 140, 150, 160, 200), (90, 100, 380, 389)
SLIDER = ('{"lumilang":1,"root":{"type":"col","width":"fill","height":"fill","justify":"center","align":"center","children":'
          '[{"type":"slider","id":"s","width":300,"height":60,"padding":%d,'
          '"value":{"$":"v","min":-%d,"max":%d},"on":{"change":{"emit":"s.set"}}}]}}')


def slider_value(x, padding=140):
    """What the slider (x 90..390, value 0, `padding` on each side) reports for a tap at `x`, 240 px down: its value, or None."""
    with tempfile.TemporaryDirectory() as folder:
        doc, state = Path(folder) / "doc.lumi.json", Path(folder) / "state.json"
        doc.write_text(SLIDER % (padding, WIDEST, WIDEST))
        state.write_text('{"v":0}')
        said = renders(doc, "480x480", extra=("--state", str(state), "--tap", f"{x}:240@100"))
    reported = re.search(r'"verb":"s.set","from":"s","value":(-?[0-9.e+]+)', said)
    return float(reported[1]) if reported else None


def drawn(text, state=None, lowered=False):
    """The PNG bytes and the tree dump of `text` drawn at 480x480 on `state` (a JSON text), each empty after a failure."""
    with tempfile.TemporaryDirectory() as folder:
        doc, out, dump, state_file = (Path(folder) / name for name in ("doc.lumi.json", "o.png", "tree.json", "state.json"))
        doc.write_text(text)
        if lowered:
            doc.write_text(libdoc.resolved_text(doc))   # a `scale` reaches the panel as its std instance
        more = ()
        if state:
            state_file.write_text(state)
            more = ("--state", str(state_file))
        renders(doc, "480x480", dump, more, out)
        return (out.read_bytes() if out.exists() else b""), (dump.read_text() if dump.exists() else "")


def arc_text(top, mode):
    return ('{"lumilang":1,"classes":{"m":{"arc-mode":"%s"}},"root":{"type":"col","width":"fill","height":"fill","justify":"center",'
            '"align":"center","children":[{"type":"arc","id":"a","class":"m","width":200,"height":200,'
            '"value":{"$":"v","min":0,"max":%d}}]}}' % (mode, top))


def scale_width(ticks):
    """The width of a hugging vertical scale over 0..99,999,999 in `ticks`: its numbers' widest, the first and last (every
    number between is a decimal, which is wider and is not what this holds)."""
    text = ('{"lumilang":1,"root":{"type":"col","width":"fill","height":"fill","children":[{"type":"scale","id":"s","height":200,'
            '"scale-mode":"vertical-left","min":0,"max":99999999,"scale-ticks":%d,"scale-major-every":%d}]}}' % (ticks, ticks - 1))
    found = re.search(r'"name":"s","type":"\w+","x":-?\d+,"y":-?\d+,"w":(\d+)', drawn(text, lowered=True)[1])
    return int(found[1]) if found else None


# SPEC.md "Layout resolution order": the parent is measured without its % children, then they take their share.
SHARES = (
    ("two 50% boxes in a hugging col", "ab", [0, 0],
     '{"lumilang":1,"root":{"type":"col","children":[{"type":"box","id":"a","height":"50%"},{"type":"box","id":"b","height":"50%"}]}}'),
    ("two 50% boxes in a hugging col beside 100 px", "ab", [50, 50],
     '{"lumilang":1,"root":{"type":"col","children":[{"type":"box","id":"s","height":100},'
     '{"type":"box","id":"a","height":"50%"},{"type":"box","id":"b","height":"50%"}]}}'),
    # A minimum only bounds a hugging col: 100% along it is its share, of 100 px, or of the 200 px floor (#2077).
    ("100% in a col held at least 40 px, beside 100 px", "sa", [100, 100],
     '{"lumilang":1,"root":{"type":"col","min-height":40,"children":[{"type":"box","id":"s","height":100},{"type":"box","id":"a","height":"100%"}]}}'),
    ("100% in a col held at least 200 px, beside 100 px", "sa", [100, 200],
     '{"lumilang":1,"root":{"type":"col","min-height":200,"children":[{"type":"box","id":"s","height":100},{"type":"box","id":"a","height":"100%"}]}}'),
    # A grid stretches nothing: 100% spanning a hugging grid is a share of the 30 px row and its 10 px gap (#2094).
    ("100% spanning a hugging grid above a 30 px row", "as", [40, 30],
     '{"lumilang":1,"root":{"type":"row","columns":3,"children":[{"type":"box","id":"a","span":3,"height":"100%"},{"type":"box","id":"s","height":30}]}}'),
    # LVGL sizes a 100% across a centred or end-aligned track by the track it had a pass ago: the end-aligned pair grew without end (B-F03d).
    ("a stretched box in an end-aligned row beside 30 px", "sb", [30, 30],
     '{"lumilang":1,"root":{"type":"row","children":[{"type":"box","id":"s","width":10,"height":30},'
     '{"type":"row","align":"end","children":[{"type":"box","id":"b"}]}]}}'),
    ("a stretched box in an end-aligned col beside 30 px", "sb", [10, 0],
     '{"lumilang":1,"root":{"type":"col","children":[{"type":"box","id":"s","width":30,"height":10},'
     '{"type":"col","align":"end","children":[{"type":"box","id":"b"}]}]}}'),
    ("a 50% in the stretched end-aligned row is half of 30 px, not of a row grown past it", "rb", [30, 15],
     '{"lumilang":1,"root":{"type":"row","children":[{"type":"box","id":"s","width":10,"height":30},'
     '{"type":"row","id":"r","align":"end","children":[{"type":"box","id":"b","height":"50%"}]}]}}'),
    ("a 100% in the stretched centred row is 30 px, not the 41 it settled on", "rb", [30, 30],
     '{"lumilang":1,"root":{"type":"row","children":[{"type":"box","id":"s","width":10,"height":30},'
     '{"type":"row","id":"r","align":"center","children":[{"type":"box","id":"b","height":"100%"}]}]}}'),
    ("an end-aligned row that hugs its spacer is 1 px high", "r", [1],
     '{"lumilang":1,"root":{"type":"row","id":"r","align":"end","children":[{"type":"col","children":[{"type":"spacer","height":1}]}]}}'),
    ("a spacer in the stretched end-aligned row is 1 px across", "p", [1],
     '{"lumilang":1,"root":{"type":"row","children":[{"type":"box","id":"s","width":10,"height":30},'
     '{"type":"row","align":"end","children":[{"type":"spacer","id":"p","width":8}]}]}}'),
    ("a spacer in the stretched end-aligned col is 8 px along", "p", [8],
     '{"lumilang":1,"root":{"type":"col","children":[{"type":"box","id":"s","width":30,"height":10},'
     '{"type":"col","align":"end","children":[{"type":"spacer","id":"p","height":8}]}]}}'),
    # A share measured out of a box with no flow is sized by the box's style again, not left at the 0 px it had hidden (B-F03e).
    ("a 50% beside 100 px in a hugging box with no flow", "ab", [50, 100],
     '{"lumilang":1,"root":{"type":"col","children":[{"type":"box","width":"hug","height":"hug","children":['
     '{"type":"box","id":"a","width":30,"height":"50%"},{"type":"box","id":"b","width":40,"height":100}]}]}}'),
)


def wide_slider_fails():
    # A reach times a 2^30 range overflowed int32, swapping the ends. SPEC.md "Range and reading": the knob travels over the
    # box less its padding (`length` px from x = 90 + padding) and a press in the padding reads the end it is past.
    for padding in SLIDER_PADDINGS:
        for x in SLIDER_TAPS:
            reach, length = x - 90 - padding, 300 - 2 * padding - 1   # first to last pixel: n - 1 px apart
            want = -WIDEST if reach <= 0 else WIDEST if reach >= length else -WIDEST + round(reach * 2 * WIDEST / length)
            if (got := slider_value(x, padding)) is None or abs(got - want) > 1e3:
                fails.append(f"a tap at x={x} on a 300 px slider of range +-{WIDEST}, padding {padding}, reports {got}, not {want}")


def wide_range_fails():
    # lv_map's (value - min) * angles wrapped int32: 400 M of 500 M swept nothing, where 200 of 250 sweeps four fifths.
    for mode in ("normal", "reverse", "symmetrical"):
        wide, narrow = drawn(arc_text(500000000, mode), '{"v":400000000}')[0], drawn(arc_text(250, mode), '{"v":200}')[0]
        if not wide or wide != narrow:
            fails.append(f"the {mode} arc over 0..500,000,000 at 400,000,000 does not draw what one over 0..250 at 200 draws")
    # The same wrap printed a vertical scale's numbers: 121 ticks over 0..99,999,999 gave negatives, wider than any.
    if (many := scale_width(121)) is None or many != scale_width(2):
        fails.append(f"a vertical scale of 121 ticks over 0..99,999,999 is {many} px wide, not as wide as one of 2 ticks")


def jump_text(top):
    """An arc, a bar, a slider and a needle on one value over 0..`top`."""
    value = '{"$":"v","min":0,"max":%d}' % top
    return ('{"lumilang":1,"root":{"type":"col","width":"fill","height":"fill","justify":"center","align":"center","children":['
            '{"type":"arc","id":"a","width":160,"height":160,"value":%s},{"type":"bar","id":"b","width":300,"height":20,"value":%s},'
            '{"type":"slider","id":"s","width":300,"height":20,"value":%s},{"type":"line","id":"n","width":120,"height":120,'
            '"needle":{"value":%s,"length":45,"from":0,"to":270}}]}}' % ((value,) * 4))


def settled(text, values):
    """The PNG of `text` once it went through the bound values `values` in turn, 100 ms apart, and the last ease ran out."""
    with tempfile.TemporaryDirectory() as folder:
        doc, out, states = (Path(folder) / name for name in ("doc.lumi.json", "o.png", "states.json"))
        doc.write_text(text)
        states.write_text("[" + ",".join('{"v":%d}' % value for value in values) + "]")
        renders(doc, "480x480", None, ("--state", str(states), "--step-ms", "100", "--tick", "5000"), out)
        return out.read_bytes() if out.exists() else b""


def eased_jump_fails():
    # LVGL's animation paths multiply step * (end - start) in int32: a jump of 2^21 or more settled on a wrong value (#3657).
    for top in (4000, 4000000, 500000000):
        text, high = jump_text(top), top * 3 // 4
        # Three retargets 100 ms apart make a steady period: the follow role's curve, not the value role's.
        for name, path, loaded in (("up", (0, high), (high,)), ("down", (high, 0), (0,)),
                                   ("up in steps", (0, high // 3, high // 3 * 2, high), (high,))):
            if not (eased := settled(text, path)) or eased != settled(text, loaded):
                fails.append(f"the arc, bar, slider and needle over 0..{top:,} eased {name} across a jump of {high:,} do not settle where a load of it draws")


def grown_share_fails():
    # A share that grows along its parent's flow was sized by its content while the parent was measured without it, and its own % child asked that back without end (B-F03e).
    for name, field, grown in (("wide-wrap", 1, 480), ("wide-spacer", 1, 30), ("tall-wrap", 2, 480), ("tall-spacer", 2, 30)):
        doc = HERE / "fuzz" / "regress" / f"B-F03e-{name}.doc.json"
        if (got := [size[field] for size in laid_out(doc.read_text(), "c")]) != [grown]:
            fails.append(f"B-F03e-{name}: the grown share is {got} px, not [{grown}]")
        renders(doc, "320x240")


def main():
    if not BIN.exists():
        print(f"test_hostile_render: {BIN} is not built; run python3 lumilang/render_harness/build.py", file=sys.stderr)
        return 2
    for size in ("480x480", "320x240"):
        renders(CORPUS / "bf03b_wrap_loop.lumi.json", size)
    for what, names, want, text in SHARES:
        if (got := heights(text, names)) != want:
            fails.append(f"{what}: {got}, not {want}")
    # A 50% sized from the start stays where its row's `align` puts it afterwards: 15 px down in 30 end-aligned, 7 centred.
    for align, want in (("end", [(0, 30), (15, 15)]), ("center", [(0, 30), (7, 15)])):
        text = ('{"lumilang":1,"root":{"type":"row","children":[{"type":"box","id":"s","width":10,"height":30},{"type":"row","id":"r",'
                '"align":"' + align + '","children":[{"type":"box","id":"b","height":"50%"}]}]}}')
        if (got := boxes(text, "rb")) != want:
            fails.append(f"a 50% box in a stretched {align}-aligned row beside 30 px: (y, height) {got}, not {want}")
    grown_share_fails()
    # The same through the bound arm: two {"expr": "60%"} boxes beside a 20 px one grew without end (B-F03c).
    if (got := heights((CORPUS / "bf03c_bound_loop.lumi.json").read_text(), "abs")) != [12, 12, 20]:
        fails.append(f"two bound 60% boxes beside 20 px in a hugging col: {got}, not [12, 12, 20]")
    wide_slider_fails()
    wide_range_fails()
    eased_jump_fails()
    for f in fails:
        print(f"FAIL  {f}")
    print(f"test_hostile_render: {31 + len(SHARES) + 2 + len(SLIDER_PADDINGS) * len(SLIDER_TAPS)} renders, {len(fails)} failure(s)")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
