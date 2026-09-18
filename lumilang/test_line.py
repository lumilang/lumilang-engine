#!/usr/bin/env python3
# @req UI-29
# @req UI-32
"""Does a `line` node actually draw, and does its style reach the widget?

The same shape as test_arc.py, for the same reason: test_lumilang.py holds the
schema, the manifest and lumilang.c's own tables equal, which is a statement
about three lists and not about a pixel. This is the suite that observes the
pixel.

    SAME       a class stating the property's DOCUMENTED DEFAULT must draw
               the same framebuffer as no class at all.
    DIFFERENT  a class stating something else, or a document stating
               different `points`, must NOT draw the same framebuffer.

Tier 2: LVGL and a compiler, so a tinylab or CI's host suite.

    python3 lumilang/test_line.py
    python3 lumilang/test_line.py --keep DIR    # leave the PNGs to look at
"""
import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
HARNESS = ROOT / "plugin" / "host" / "harness.py"
MANIFEST = HERE / "manifest.example.json"
LUMILANGCHECK = HERE / "lumilangcheck.py"

CARRIER = "clock-face"
SIZE = "320x240"

FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def doc(style=None, points=None):
    """One 60x60 diagonal line, optionally carrying a style class or a
    different `points` array."""
    node = {"t": "line", "id": "ln", "w": 60, "h": 60,
            "points": points or [[0, 0], [100, 100]]}
    if style is not None:
        node["s"] = "probe"
    d = {"lumilang": 1, "id": "line_probe",
         "root": {"t": "col", "align": "center", "justify": "center",
                  "children": [node]}}
    if style is not None:
        d["styles"] = {"probe": style}
    return d


def render(tmp, name, document):
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document, indent=1))
    args = [sys.executable, str(HARNESS), "render", CARRIER,
            "--doc", str(src), "--size", SIZE,
            "--png", str(tmp / name), "--no-tree"]
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        fail(f"{name}: harness refused to render it:\n{r.stdout}\n{r.stderr}")
        return None
    png = tmp / f"{name}-{SIZE}.png"
    if not png.exists():
        fail(f"{name}: no framebuffer at {png}")
        return None
    return hashlib.sha256(png.read_bytes()).hexdigest()[:16]


def sendable(tmp, name, document):
    """lumilangcheck must accept it too: a property the renderer reads and the
    validator refuses is a feature nobody can use."""
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document, indent=1))
    r = subprocess.run([sys.executable, str(LUMILANGCHECK), str(src),
                        "--manifest", str(MANIFEST)],
                       capture_output=True, text=True)
    if r.returncode == 2:
        return          # no jsonschema here; test_lumilang.py owns that case
    if r.returncode != 0:
        fail(f"{name}: lumilangcheck refused a document the renderer draws:\n"
             f"{r.stdout}")


# (name, style class, SAME as the bare line?)
CASES = [
    ("color_default", {"line_color": "outline"}, True),
    ("color_changed", {"line_color": "danger"}, False),
    ("width_default", {"line_w": 2}, True),
    ("width_thick", {"line_w": 10}, False),
]


def test_paint(tmp):
    base = render(tmp, "baseline", doc())
    if base is None:
        return {}
    seen = {"baseline": base}
    for name, style, same in CASES:
        digest = render(tmp, name, doc(style))
        sendable(tmp, name, doc(style))
        if digest is None:
            continue
        seen[name] = digest
        if same and digest != base:
            fail(f"{name}: {style} is the documented default and must draw "
                 f"the bare line's framebuffer exactly - it drew {digest} "
                 f"against {base}. Either the default moved or the key is "
                 f"written differently from the way build() seeds it")
        if not same and digest == base:
            fail(f"{name}: {style} drew the bare line's framebuffer, so the "
                 f"renderer did not read it")
    return seen


def doc_cap(cap=None, points=None):
    """A `points` line, optionally carrying `cap` - UI-35's arrowhead."""
    node = {"t": "line", "id": "ln", "w": 100, "h": 100,
            "points": points or [[10, 10], [90, 90]]}
    if cap is not None:
        node["cap"] = cap
    return {"lumilang": 1, "id": "cap_probe",
            "root": {"t": "box", "w": 100, "h": 100, "children": [node]}}


def doc_cap_needle(cap=None):
    """A `needle` line carrying `cap` on its tip - the gauge-needle/
    directional-pointer use case UI-35's own need cites, not just a plain
    `points` segment."""
    needle = {"value": 70, "length": 70, "from": 135, "to": 45}
    node = {"t": "line", "id": "ln", "w": 100, "h": 100, "needle": needle}
    if cap is not None:
        node["cap"] = cap
    return {"lumilang": 1, "id": "cap_needle_probe",
            "root": {"t": "box", "w": 100, "h": 100, "children": [node]}}


def test_cap(tmp):
    """`cap` (UI-35) draws an arrowhead at a line's overall start/end -
    must change the framebuffer on a `points` line and on a `needle`'s own
    tip, a bigger `end` must draw MORE than a smaller one, and `start`
    must draw at the opposite point from `end`. lumilangcheck must accept a
    `cap`-bearing line and WARN (not refuse) one that also states
    `ticks`, where a single start/end means nothing."""
    plain = render(tmp, "cap_none", doc_cap())
    with_end = render(tmp, "cap_end", doc_cap(cap={"end": 25}))
    sendable(tmp, "cap_end", doc_cap(cap={"end": 25}))
    if plain is None or with_end is None:
        return
    if plain == with_end:
        fail("`cap.end` drew the identical framebuffer to no `cap` at "
             "all; the renderer is not reading it")

    bigger = render(tmp, "cap_end_big", doc_cap(cap={"end": 45}))
    if bigger is not None and bigger == with_end:
        fail("`cap.end` 25 and 45 drew the identical framebuffer; the "
             "renderer is not reading the arrowhead's own size")

    with_start = render(tmp, "cap_start", doc_cap(cap={"start": 25}))
    if with_start is not None and with_start == with_end:
        fail("`cap.start` and `cap.end` (same size) drew the identical "
             "framebuffer; an arrowhead at the opposite end of the same "
             "line must look different")

    needle_plain = render(tmp, "cap_needle_none", doc_cap_needle())
    needle_cap = render(tmp, "cap_needle_end",
                        doc_cap_needle(cap={"end": 20}))
    sendable(tmp, "cap_needle_end", doc_cap_needle(cap={"end": 20}))
    if needle_plain is not None and needle_cap is not None \
            and needle_plain == needle_cap:
        fail("`cap.end` on a `needle` line drew the identical framebuffer "
             "to no `cap`; a needle's own tip must carry an arrowhead too")

    cap_on_ticks = doc_ticks()
    cap_on_ticks["root"]["children"][0]["cap"] = {"end": 20}
    (tmp / "cap_on_ticks.lumi.json").write_text(json.dumps(cap_on_ticks))
    r = subprocess.run([sys.executable, str(LUMILANGCHECK),
                        str(tmp / "cap_on_ticks.lumi.json"),
                        "--manifest", str(MANIFEST)],
                       capture_output=True, text=True)
    if r.returncode == 0 and "cap" not in r.stdout:
        fail("`cap` on a `ticks` line drew no warning from lumilangcheck; "
             "a ring of disjoint segments has no single start or end")
    elif r.returncode not in (0, 2):
        fail(f"`cap` on a `ticks` line should WARN, not refuse:\n{r.stdout}")


def doc_ticks(count=4, from_deg=0, to_deg=0, inner=50, outer=90):
    """A dial ring, on its own (no needle) - `ticks`' own third alternative
    to `points`/`needle`. @req UI-32"""
    node = {"t": "line", "id": "tk", "w": 100, "h": 100,
            "ticks": {"count": count, "from": from_deg, "to": to_deg,
                      "inner": inner, "outer": outer}}
    return {"lumilang": 1, "id": "ticks_probe",
            "root": {"t": "box", "w": 100, "h": 100, "children": [node]}}


def test_ticks(tmp):
    """`ticks` is a node property like `points`: a different `count` must
    draw a different picture, and lumilangcheck must refuse a count outside
    the schema's 2..16. @req UI-32"""
    base = render(tmp, "ticks_base", doc_ticks())
    other = render(tmp, "ticks_other", doc_ticks(count=6))
    sendable(tmp, "ticks_other", doc_ticks(count=6))
    if base is None or other is None:
        return
    if base == other:
        fail("two different `ticks.count` values drew the same "
             "framebuffer; the renderer is not reading the document's "
             "ring")

    for bad, why in ((1, "below the minimum"), (17, "above the maximum")):
        too = doc_ticks(count=bad)
        (tmp / f"ticks_bad{bad}.lumi.json").write_text(json.dumps(too))
        r = subprocess.run([sys.executable, str(LUMILANGCHECK),
                            str(tmp / f"ticks_bad{bad}.lumi.json"),
                            "--manifest", str(MANIFEST)],
                           capture_output=True, text=True)
        if r.returncode not in (1, 2):
            fail(f"`ticks.count` {bad} is {why} (schema 2..16) and "
                 f"lumilangcheck must refuse it")


def doc_dial_and_hand(nudge=True, value=48):
    """A dial and a hand, both children of one `box` (SPEC.md's overlay,
    the shared-anchor convention UI-32's own register need cites) - the
    same shape lumilang/examples/clock-face/ ships, small enough for a pixel
    test. @req UI-32"""
    dial = {"t": "line", "id": "dial", "w": 120, "h": 120,
            "ticks": {"count": 12, "from": 270, "to": 270,
                      "inner": 70, "outer": 92}}
    needle = {"value": value, "length": 55, "from": 270, "to": 270}
    if nudge:
        needle["nudge"] = {"ticks": "dial", "within": 15, "shift": 35}
    hand = {"t": "line", "id": "hand", "w": 120, "h": 120, "needle": needle}
    return {"lumilang": 1, "id": "nudge_probe",
            "root": {"t": "box", "w": 120, "h": 120,
                     "children": [dial, hand]}}


def test_nudge(tmp):
    """The proximity effect (UI-32, a remark of the owner that is not kept)
    must change the framebuffer - the same hand, only `needle.nudge`
    differing - and lumilangcheck must accept the document that states it.
    The regression this guards: an early version of line_nudge_ticks()
    (lumilang_style.inc) shifted only a nudged tick's `outer`, which can
    invert the mark rather than move it; a render_harness diff against a
    control document caught it once the test hand no longer overlapped
    the dial (lumilang/examples/clock-face/NOTES.md has the full account)."""
    without = render(tmp, "nudge_off", doc_dial_and_hand(nudge=False))
    with_it = render(tmp, "nudge_on", doc_dial_and_hand(nudge=True))
    sendable(tmp, "nudge_on", doc_dial_and_hand(nudge=True))
    if without is None or with_it is None:
        return
    if without == with_it:
        fail("a needle stating `nudge` drew the identical framebuffer to "
             "one that does not; the nearby tick did not move")


def test_points(tmp):
    """`points` is a node property, not a style: a document stating a
    different shape must draw a different picture, and lumilangcheck must
    still accept it."""
    base = render(tmp, "pts_base", doc())
    other = render(tmp, "pts_other", doc(points=[[0, 100], [100, 0]]))
    sendable(tmp, "pts_other", doc(points=[[0, 100], [100, 0]]))
    if base is None or other is None:
        return
    if base == other:
        fail("two different `points` arrays drew the same framebuffer; "
             "the renderer is not reading the document's shape")

    too_few = doc(points=[[0, 0]])
    r = subprocess.run([sys.executable, str(LUMILANGCHECK),
                        str(tmp / "pts_toofew.lumi.json")],
                       capture_output=True, text=True)
    (tmp / "pts_toofew.lumi.json").write_text(json.dumps(too_few))
    r = subprocess.run([sys.executable, str(LUMILANGCHECK),
                        str(tmp / "pts_toofew.lumi.json"),
                        "--manifest", str(MANIFEST)],
                       capture_output=True, text=True)
    if r.returncode not in (1, 2):
        fail("a `points` array of one point is not a line and lumilangcheck "
             "must refuse it (schema minItems: 2)")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--keep", help="write the renders here instead of a "
                                   "temporary directory")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(a.keep) if a.keep else Path(td)
        tmp.mkdir(parents=True, exist_ok=True)
        seen = test_paint(tmp)
        test_points(tmp)
        test_ticks(tmp)
        test_nudge(tmp)
        test_cap(tmp)
        if a.keep:
            print(f"renders in {tmp}")
    print(f"\nline: {len(CASES)} paint case(s), "
          f"{len(set(seen.values()))} distinct framebuffer(s), "
          f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
