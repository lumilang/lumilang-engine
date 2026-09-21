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


def doc_needle(value=50, length=90, from_deg=0, to_deg=270):
    """A needle: `needle` is a line's second alternative to `points` -
    always exactly 2 points, computed from a bound value. @req UI-32"""
    node = {"t": "line", "id": "nd", "w": 100, "h": 100,
            "needle": {"value": value, "length": length,
                       "from": from_deg, "to": to_deg}}
    return {"lumilang": 1, "id": "needle_probe",
            "root": {"t": "box", "w": 100, "h": 100, "children": [node]}}


def test_needle(tmp):
    """A different `needle.value` must sweep to a different point, and
    lumilangcheck must accept it. @req UI-32"""
    base = render(tmp, "needle_base", doc_needle())
    other = render(tmp, "needle_other", doc_needle(value=90))
    sendable(tmp, "needle_other", doc_needle(value=90))
    if base is None or other is None:
        return
    if base == other:
        fail("two different `needle.value` readings drew the same "
             "framebuffer; the renderer is not reading the document's "
             "value")


def doc_trend(count=8):
    """A trend: the fourth alternative, its own point count read from the
    document rather than the schema's worst case. @req UI-32"""
    node = {"t": "line", "id": "tr", "w": 100, "h": 60,
            "trend": {"value": {"$": "reading"}, "count": count,
                      "min": 0, "max": 100}}
    return {"lumilang": 1, "id": "trend_probe",
            "root": {"t": "box", "w": 100, "h": 60, "children": [node]}}


def test_trend(tmp):
    """Every `trend.count` the schema allows (2..32) must actually draw -
    not just the small end line_draw_t used to pay for regardless: 32 is
    now this node's own allocation, not a slice of a 32-wide array every
    line got whether it needed it or not. 33 (one past the schema's own
    ceiling) must be refused, by lumilangcheck AND by the renderer's own
    defensive clamp (now against its real allocation, ld->n_alloc, not the
    old LUMILANG_LINE_MAX_POINTS). @req UI-32"""
    for count in (2, 16, 32):
        name = f"trend_{count}"
        src = tmp / f"{name}.lumi.json"
        src.write_text(json.dumps(doc_trend(count)))
        r = subprocess.run([sys.executable, str(HARNESS), "render", CARRIER,
                            "--doc", str(src), "--size", SIZE,
                            "--png", str(tmp / name), "--no-tree"],
                           capture_output=True, text=True)
        if r.returncode != 0:
            fail(f"{name}: harness refused a schema-legal trend.count:\n"
                 f"{r.stdout}\n{r.stderr}")
        elif "not drawn" in r.stderr:
            fail(f"{name}: a schema-legal trend.count {count} was not "
                 f"drawn: {r.stderr.strip()}")
        sendable(tmp, name, doc_trend(count))

    too_many = tmp / "trend_toomany.lumi.json"
    too_many.write_text(json.dumps(doc_trend(33)))
    r = subprocess.run([sys.executable, str(HARNESS), "render", CARRIER,
                        "--doc", str(too_many), "--size", SIZE,
                        "--png", str(tmp / "trend_toomany"), "--no-tree"],
                       capture_output=True, text=True)
    if "not drawn" not in r.stderr:
        fail("trend.count 33 is above the schema maximum (32) and the "
             "renderer's own defensive clamp must refuse it too")
    r = subprocess.run([sys.executable, str(LUMILANGCHECK), str(too_many),
                        "--manifest", str(MANIFEST)],
                       capture_output=True, text=True)
    if r.returncode not in (1, 2):
        fail("`trend.count` 33 is above the maximum (schema 2..32) and "
             "lumilangcheck must refuse it")


def doc_route(bw=20):
    """A route: the fifth alternative - two named boxes and a connecting
    line, its points supplied by the router rather than the document, and
    (unlike the other four kinds) re-supplied on every route refresh, not
    just once at build. @req UI-32"""
    a = {"t": "box", "id": "a", "w": 20, "h": 20}
    b = {"t": "box", "id": "b", "w": bw, "h": 20}
    line = {"t": "line", "id": "rt", "route": {"from": "a.e", "to": "b.w"}}
    return {"lumilang": 1, "id": "route_probe",
            "root": {"t": "row", "w": 200, "h": 100, "justify": "between",
                     "align": "center", "children": [line, a, b]}}


def test_route(tmp):
    """A route's points come from the router, not the document, so a
    different anchor layout must draw a different picture. @req UI-32"""
    base = render(tmp, "route_base", doc_route())
    other = render(tmp, "route_other", doc_route(bw=60))
    sendable(tmp, "route_other", doc_route(bw=60))
    if base is None or other is None:
        return
    if base == other:
        fail("two different anchor layouts drew the same framebuffer for "
             "a `route` line; the renderer is not reading the router's "
             "output")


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
        test_needle(tmp)
        test_trend(tmp)
        test_route(tmp)
        if a.keep:
            print(f"renders in {tmp}")
    print(f"\nline: {len(CASES)} paint case(s), "
          f"{len(set(seen.values()))} distinct framebuffer(s), "
          f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
