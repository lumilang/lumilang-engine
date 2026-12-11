#!/usr/bin/env python3
# @req UI-29
# @req UI-32
# @req UI-50
# @req UI-51
# @req UI-93
# @req UI-59
# @req UI-41
# @req UI-43
"""Does a `line` node actually draw, and does its style reach the widget?

The same shape as test_arc.py, for the same reason: test_lumilang.py holds the
schema, the manifest and lumilang.c's own tables equal, which is a statement
about three lists and not about a pixel. This is the suite that observes the
pixel.

    SAME       a class stating the property's DOCUMENTED DEFAULT must draw
               the same framebuffer as no class at all.
    DIFFERENT  a class stating something else, or a document stating
               different `points`, must NOT draw the same framebuffer.

Tier 2: LVGL and a compiler, so a tinylab or CI's host suite. One build and
one lumilangcheck per run, then one render binary start per picture (CI-12).

    python3 lumilang/test_line.py
    python3 lumilang/test_line.py --keep DIR    # leave the PNGs to look at
"""
import hashlib
import json
import re
import sys

import pixelrun
from pixelrun import FAILS, fail, sendable
from displaysim import read_png
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).absolute().parent))
from lumilangvalues import calc, read  # noqa: E402
import libdoc  # noqa: E402

CARRIER = "clock-face"
SIZE = "320x240"


def doc(style=None, points=None):
    """One 60x60 diagonal line, optionally carrying a style class or a
    different `points` array."""
    node = {"type": "line", "id": "ln", "width": 60, "height": 60,
            "points": points or [[0, 0], [100, 100]]}
    if style is not None:
        node["class"] = "probe"
    d = {"lumilang": 1, "id": "line_probe",
         "root": {"type": "col", "align": "center", "justify": "center",
                  "children": [node]}}
    if style is not None:
        d["classes"] = {"probe": style}
    return d


def render(tmp, name, document, state=None, again=None, extra=()):
    """The framebuffer's digest; `again` is a second state, patched in; `extra`, more harness flags."""
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document, indent=1))
    src.write_text(libdoc.resolved_text(src))   # a `ticks` or `needle` reaches the panel lowered to its std instance
    args = ["--doc", str(src), "--png", str(tmp / name), "--no-tree", *extra]
    if state is not None:
        args += ["--state", json.dumps(state)]
    if again is not None:
        args += ["--again-state", json.dumps(again)]
    r = pixelrun.draw(*args)
    if r.returncode != 0:
        fail(f"{name}: harness refused to render it:\n{r.stdout}\n{r.stderr}")
        return None
    if again is not None and '"rebuilt":false' not in r.stdout:
        fail(f"{name}: the second state rebuilt the screen instead of patching it")
    png = tmp / f"{name}-{SIZE}.png"
    if not png.exists():
        fail(f"{name}: no framebuffer at {png}")
        return None
    return hashlib.sha256(png.read_bytes()).hexdigest()[:16]



# (name, style class, SAME as the bare line?)
CASES = [
    ("color_default", {"stroke-color": "outline"}, True),
    ("color_changed", {"stroke-color": "danger"}, False),
    ("width_default", {"stroke-width": 2}, True),
    ("width_thick", {"stroke-width": 10}, False),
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


def box_doc(node, probe_id, w=100, h=100, styles=None):
    """The one-line-node-in-a-fixed-size-box shape every `doc_*()` helper
    below shares (`doc()`'s own `col` layout is a different shape, for
    `test_paint()`'s style cases; `doc_route()`'s three children are too,
    for its own two-anchor case)."""
    d = {"lumilang": 1, "id": probe_id,
         "root": {"type": "box", "width": w, "height": h, "children": [node]}}
    if styles is not None:
        d["classes"] = styles
    return d


def doc_ticks(count=4, from_deg=0, to_deg=0, inner=25, outer=45):
    """A dial ring, on its own (no needle) - `ticks`' own third alternative
    to `points`/`needle`. @req UI-32"""
    node = {"type": "line", "id": "tk", "width": 100, "height": 100,
            "ticks": {"count": count, "from": from_deg, "to": to_deg,
                      "inner": inner, "outer": outer}}
    return box_doc(node, "ticks_probe")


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
        r = pixelrun.lumilangcheck(tmp / f"ticks_bad{bad}.lumi.json")
        if r.returncode != 1:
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
    (tmp / "pts_toofew.lumi.json").write_text(json.dumps(too_few))
    r = pixelrun.lumilangcheck(tmp / "pts_toofew.lumi.json")
    if r.returncode != 1:
        fail("a `points` array of one point is not a line and lumilangcheck "
             "must refuse it (schema minItems: 2)")


def doc_needle(value=50, length=45, from_deg=0, to_deg=270):
    """A needle: `needle` is a line's second alternative to `points` -
    always exactly 2 points, computed from a bound value. @req UI-32"""
    node = {"type": "line", "id": "nd", "width": 100, "height": 100,
            "needle": {"value": value, "length": length,
                       "from": from_deg, "to": to_deg}}
    return box_doc(node, "needle_probe")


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


def ink(folder, name, document, state=None):
    """The box of the pixels `document` draws that the same box without its node does not: (left, top, right, bottom)."""
    render(folder, name, document, state)
    width, height, rows = read_png(folder / f"{name}-{SIZE}.png")
    _, _, bare = read_png(folder / f"needle_bare-{SIZE}.png")
    lit = [(x, y) for y in range(height) for x in range(width) if rows[y][3 * x:3 * x + 3] != bare[y][3 * x:3 * x + 3]]
    if not lit:
        return None
    return (min(x for x, _ in lit), min(y for _, y in lit), max(x for x, _ in lit), max(y for _, y in lit))


# (what, value, from, to, the pixels it inks: left, top, right, bottom of a 2 px stroke in the 100 px box)
NEEDLE_TIPS = (
    ("value 0 of a full turn from 0 points at three o'clock", 0, 0, 360, (49, 49, 99, 50)),
    ("a quarter turn points at six o'clock", 25, 0, 360, (49, 49, 50, 99)),
    ("half a turn points at nine o'clock", 50, 0, 360, (0, 49, 50, 50)),
    ("from equal to to is the full circle from there, its minimum at twelve o'clock", 0, 270, 270, (49, 0, 50, 50)),
    ("halfway round that circle is six o'clock", 50, 270, 270, (49, 49, 50, 99)),
    ("315 to 45 is the 90 degrees across the right, its midpoint three o'clock", 50, 315, 45, (49, 49, 99, 50)),
    ("135 to 45 is 270 degrees the long way, its midpoint twelve o'clock", 50, 135, 45, (49, 0, 50, 50)),
)


def test_needle_points(folder):
    """A needle is one stroke from its box's centre to the point its value turns to, `length` in radius units (50 reaches
    the edge); a value bound to state draws what the same number written draws. @req UI-30"""
    render(folder, "needle_bare", box_doc({"type": "box", "id": "nd", "width": 100, "height": 100}, "needle_probe"))
    for at, (what, value, from_degrees, to_degrees, want) in enumerate(NEEDLE_TIPS):
        got = ink(folder, f"needle_tip{at}", doc_needle(value, 50, from_degrees, to_degrees))
        if got is None or max(abs(edge - wanted) for edge, wanted in zip(got, want)) > 1:
            fail(f"a needle: {what}: it inks {got}, not {want}")
    written = render(folder, "needle_written", doc_needle(25, 50, 0, 360))
    bound = render(folder, "needle_bound", doc_needle({"$": "v", "min": 0, "max": 100}, 50, 0, 360), state={"v": 25})
    if written is None or written != bound:
        fail("a needle bound to a state value of 25 does not draw what the written 25 draws")


def doc_trend(count=8):
    """A trend: the fourth alternative, its own point count read from the
    document rather than the schema's worst case. @req UI-32"""
    node = {"type": "line", "id": "tr", "width": 100, "height": 60,
            "poc-trend": {"value": {"$": "reading"}, "count": count,
                      "min": 0, "max": 100}}
    return box_doc(node, "trend_probe", h=60)


def test_trend(tmp):
    """Every `poc-trend.count` the schema allows (2..32) must actually draw -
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
        r = pixelrun.draw("--doc", str(src), "--png", str(tmp / name), "--no-tree")
        if r.returncode != 0:
            fail(f"{name}: harness refused a schema-legal poc-trend.count:\n"
                 f"{r.stdout}\n{r.stderr}")
        elif "not drawn" in r.stderr:
            fail(f"{name}: a schema-legal poc-trend.count {count} was not "
                 f"drawn: {r.stderr.strip()}")
        sendable(tmp, name, doc_trend(count))

    too_many = tmp / "trend_toomany.lumi.json"
    too_many.write_text(json.dumps(doc_trend(33)))
    r = pixelrun.draw("--doc", str(too_many), "--png", str(tmp / "trend_toomany"), "--no-tree")
    if "not drawn" not in r.stderr:
        fail("poc-trend.count 33 is above the schema maximum (32) and the "
             "renderer's own defensive clamp must refuse it too")
    r = pixelrun.lumilangcheck(too_many)
    if r.returncode != 1:
        fail("`poc-trend.count` 33 is above the maximum (schema 2..32) and "
             "lumilangcheck must refuse it")


def doc_route(bw=20):
    """A route: the fifth alternative - two named boxes and a connecting
    line, its points supplied by the router rather than the document, and
    (unlike the other four kinds) re-supplied on every route refresh, not
    just once at build. @req UI-32"""
    a = {"type": "box", "id": "a", "width": 20, "height": 20}
    b = {"type": "box", "id": "b", "width": bw, "height": 20}
    line = {"type": "line", "id": "rt", "route": {"from": "a.e", "to": "b.w"}}
    return {"lumilang": 1, "id": "route_probe",
            "root": {"type": "row", "width": 200, "height": 100, "justify": "space-between",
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


# --- UI-43: mixed literal/repeat points, general fill, decoupled colour, -----
# --- box-aware unit suffixes ------------------------------------------------

def doc_each(count=6):
    """Two literal bottom corners plus one `each`-generated wave - the
    tank's own shape, without the tank. @req UI-43"""
    node = {"type": "line", "id": "ln", "width": 60, "height": 60,
            "points": [[0, 100],
                       {"repeat": {"count": count,
                                 "x": calc("i/(total-1)*100"),
                                 "y": calc("20 + i*5")}},
                       [100, 100]]}
    return box_doc(node, "each_probe", w=60, h=60)


def test_points_repeat(tmp):
    """A `points` array mixing literal entries with a `repeat` block draws a
    different picture for a different `repeat.count`, and lumilangcheck accepts
    it - the shared-formula, compiled-once case. @req UI-43"""
    base = render(tmp, "each_base", doc_each())
    other = render(tmp, "each_other", doc_each(count=3))
    sendable(tmp, "each_base", doc_each())
    sendable(tmp, "each_other", doc_each(count=3))
    if base is None or other is None:
        return
    if base == other:
        fail("two different `repeat.count` values drew the same "
             "framebuffer; the renderer is not expanding the repeat block")


def test_point_index(scratch):
    """A point's own expression, patched by a state change, reads its absolute index as `i` and the line's point
    count as `total`: the middle of a bent line from `i * 40 + level` or `total * 10 + level` once `level` is 10 is the line
    with 50 or 40 written. @req UI-43"""
    def bent(middle):
        return box_doc({"type": "line", "id": "ln", "width": 60, "height": 60,
                        "points": [[0, 0], [middle, 100], [100, 0]]}, "pi_probe", w=60, h=60)
    drawn = {number: render(scratch, f"pi_{number}", bent(number)) for number in (30, 40, 50)}
    if None in drawn.values():
        return
    if len(set(drawn.values())) != 3:
        fail("point index: the middle of the bent line at 30, 40 and 50 must draw three pictures")
    for name, expression, number in (("i", "i * 40 + level", 50), ("total", "total * 10 + level", 40)):
        got = render(scratch, f"pi_{name}", bent(calc(expression)), state={"level": 0}, again={"level": 10})
        if got != drawn[number]:
            fail(f"point index: `{expression}` patched to level 10 did not draw the middle at {number}")


def doc_fill(points, fill_color="danger", line_color="outline", w=80, h=80):
    node = {"type": "polygon", "id": "ln", "width": w, "height": h, "points": points, "class": "probe"}
    style = {"stroke-color": line_color}
    if fill_color is not None:
        style["fill-color"] = fill_color
    return box_doc(node, "fill_probe", w=w, h=h, styles={"probe": style})


# A triangle and a concave, non-flat-bottomed "notch" - neither a tank
# shape, proving the fill is a general closed-polygon fill (the array's own
# last point connects back to its first) and not still tank-specific.
TRIANGLE = [[50, 0], [100, 100], [0, 100]]
NOTCH = [[0, 0], [100, 0], [100, 100], [50, 50], [0, 100]]


def test_fill_general(tmp):
    """`fill-color` fills whatever polygon the array's own points describe
    - proven on a triangle and a concave notch, neither flat-bottomed or
    wavy-topped, so this is not secretly still the tank's own shape.
    @req UI-43"""
    stroke_only = render(tmp, "fill_stroke_only", doc_fill(TRIANGLE, fill_color=None))
    filled = render(tmp, "fill_triangle", doc_fill(TRIANGLE))
    notch = render(tmp, "fill_notch", doc_fill(NOTCH))
    sendable(tmp, "fill_triangle", doc_fill(TRIANGLE))
    sendable(tmp, "fill_notch", doc_fill(NOTCH))
    if None in (stroke_only, filled, notch):
        return
    if stroke_only == filled:
        fail("`fill-color` set on a closed triangle drew the same "
             "framebuffer as no `fill-color` at all; the fill is not "
             "reading the class")
    if filled == notch:
        fail("a triangle and a concave notch-shaped polygon filled to the "
             "same framebuffer; the fill is not shape-general (still "
             "tank-specific)")


def test_fill_decoupled_color(tmp):
    """`fill-color` and `stroke-color` must be independently readable -
    UI-43's first-draft `poc_fill` boolean always painted both with one
    colour. @req UI-43"""
    same = render(tmp, "fill_same_color",
                  doc_fill(TRIANGLE, fill_color="danger", line_color="danger"))
    diff = render(tmp, "fill_diff_color",
                  doc_fill(TRIANGLE, fill_color="danger", line_color="ok"))
    sendable(tmp, "fill_diff_color", doc_fill(TRIANGLE, fill_color="danger", line_color="ok"))
    if same is None or diff is None:
        return
    if same == diff:
        fail("fill-color='danger'/line_color='ok' drew the same "
             "framebuffer as fill-color='danger'/line_color='danger'; the "
             "stroke and fill colours are not independent")


# --- UI-50: polygon, polar points, rotate ---------------------------------

def shape_doc(*nodes, styles=None):
    """Shapes stacked in one 100x100 box, so a pixel is one coordinate unit."""
    d = {"lumilang": 1, "id": "shape_probe",
         "root": {"type": "box", "width": 100, "height": 100, "children": list(nodes)}}
    if styles is not None:
        d["classes"] = styles
    return d


def shape(t, points, s=None, **extra):
    node = dict({"type": t, "width": 100, "height": 100, "points": points}, **extra)
    if s:
        node["class"] = s
    return node


TRI = [[50, 10], [90, 50], [50, 90]]


def same(tmp, name, a, b, why):
    """Two documents that must draw one framebuffer; both must be sendable."""
    ra, rb = render(tmp, f"{name}_a", a), render(tmp, f"{name}_b", b)
    sendable(tmp, f"{name}_a", a)
    sendable(tmp, f"{name}_b", b)
    if ra is not None and rb is not None and ra != rb:
        fail(f"{name}: {why}")
    return ra, rb


def test_polygon(tmp):
    """A line never fills; a polygon always does, and strokes a closed
    outline only when its class states one. @req UI-50"""
    fills = {"f": {"fill-color": "danger"}}
    same(tmp, "line_never_fills", shape_doc(shape("line", TRI, "f"), styles=fills),
         shape_doc(shape("line", TRI)), "a line whose class carries `fill-color` drew a fill")
    bare = render(tmp, "polygon_bare", shape_doc(shape("polygon", TRI)))
    empty = render(tmp, "polygon_empty", shape_doc({"type": "box", "width": 100, "height": 100}))
    if bare is not None and bare == empty:
        fail("a polygon with no class drew nothing: it must fill by default")
    styles = {"f": {"fill-color": "danger"}, "fo": {"fill-color": "danger", "stroke-color": "ok"},
              "o": {"stroke-color": "ok"}}
    filled = render(tmp, "polygon_filled", shape_doc(shape("polygon", TRI, "f"), styles=styles))
    outlined, _ = same(tmp, "polygon_closes",
                       shape_doc(shape("polygon", TRI, "fo"), styles=styles),
                       shape_doc(shape("polygon", TRI, "f"),
                                 shape("line", TRI + TRI[:1], "o"), styles=styles),
                       "a polygon's outline is not the closed stroke last point to first")
    if filled is not None and filled == outlined:
        fail("a polygon whose class states `stroke-color` drew no outline")



POINT_CAP_STATED = (
    ("lumilang/engine/lumilang_line_geom.inc", r"#define LUMILANG_POINTS_MAX_EXPANDED (\d+)"),
    ("lumilang-tools/packages/lumilangcheck/lumilangcheck.js", r"const LUMILANG_POINTS_MAX_EXPANDED = (\d+);"),
    ("lumilang/SPEC.md", r"\*\*`points` is 2 to (\d+) positions"),
    ("lumilang/components.py", r"^POINTS_MAX = (\d+)"),
)


def point_cap_statements():
    """The point cap as each of its five homes states it, by path; a home that no longer states it fails the test."""
    root = Path(__file__).absolute().parents[1]
    stated = {}
    for path, pattern in POINT_CAP_STATED:
        found = re.search(pattern, (root / path).read_text(), re.MULTILINE)
        stated[path] = int(found.group(1)) if found else None
    schema = json.loads((root / "lumilang-tools/packages/lumilangcheck/lumilang.schema.json").read_text())
    stated["lumilang.schema.json points.maxItems"] = schema["$defs"]["points"]["maxItems"]
    return stated


def test_point_cap(scratch):
    """A shape of up to 256 points, literal or through a `repeat` block, draws whole, a polar point past the 16th too;
    one past 256 draws nothing on a panel sent it, never a cut outline. The five places that state the cap agree. @req UI-43"""
    stated = point_cap_statements()
    if set(stated.values()) != {256}:
        fail(f"the point cap is not 256 in every place that states it: {stated}")
    corners = [[95, 60], [5, 60]]
    zigzag = [[5 + 5 * corner, 30 if corner % 2 == 0 else 45] for corner in range(20)]
    empty = render(scratch, "cap_empty", shape_doc({"type": "box", "width": 100, "height": 100}))
    seventeen = render(scratch, "cap_17", shape_doc(shape("polygon", zigzag[:15] + corners)))
    cut_17 = render(scratch, "cap_17_cut", shape_doc(shape("polygon", zigzag[:15] + corners[:1])))
    teeth = [[5 + 90 * corner // 253, 30 + 15 * (corner % 2)] for corner in range(254)]
    literal = render(scratch, "cap_256_literal", shape_doc(shape("polygon", teeth + corners)))
    cut_256 = render(scratch, "cap_256_cut", shape_doc(shape("polygon", teeth + corners[:1])))
    wave = {"x": "{5 + 90 * i / (total - 1)}", "y": "{i % 2 ? 45 : 30}"}
    repeated = render(scratch, "cap_256_repeat", shape_doc(shape("polygon", [{"repeat": dict(wave, count=254)}] + corners)))
    cut_repeat = render(scratch, "cap_256_repeat_cut", shape_doc(shape("polygon", [{"repeat": dict(wave, count=254)}] + corners[:1])))
    for name, whole, cut in (("17 points", seventeen, cut_17), ("256 literal points", literal, cut_256),
                             ("254 repeated points and 2 more", repeated, cut_repeat)):
        if whole is not None and (whole == empty or whole == cut):
            fail(f"a polygon of {name} drew {'nothing' if whole == empty else 'the outline cut before its last point'}")
    for name, polar, plane in (("radius 30 at angle 0", {"radius": 30, "angle": 0}, {"x": 80, "y": 50}),
                               ("radius 0", {"radius": 0, "angle": 45}, {"x": 50, "y": 50})):
        same(scratch, "cap_polar_" + name.split()[1], shape_doc(shape("polygon", zigzag + [polar] + corners)),
             shape_doc(shape("polygon", zigzag + [plane] + corners)), f"a polar point of {name} past the 16th drew elsewhere")
    for name, points in (("257 literal points", teeth + [[50, 50]] + corners),
                         ("255 repeated points and 2 more", [{"repeat": dict(wave, count=255)}] + corners)):
        source = scratch / "cap_257.lumi.json"
        source.write_text(json.dumps(shape_doc(shape("polygon", points))))
        ran = pixelrun.draw("--doc", str(source), "--png", str(scratch / "cap_257"), "--no-tree")
        if "257 points, past 256" not in ran.stdout + ran.stderr:
            fail(f"a polygon of {name} was not refused with F239")
        drawn = scratch / f"cap_257-{SIZE}.png"
        if ran.returncode == 0 and drawn.exists() and hashlib.sha256(drawn.read_bytes()).hexdigest()[:16] != empty:
            fail(f"a polygon of {name} drew: a shape past 256 points must draw nothing, never a cut outline")


def colours(tmp, name):
    """The distinct RGB values of a render's pixels."""
    w, _, rows = read_png(tmp / f"{name}-{SIZE}.png")
    return {bytes(r[i:i + 3]) for r in rows for i in range(0, w * 3, 3)}


def test_triangle(tmp):
    """Every polygon fills in one pass with soft edges, inside a clipping box too, which still cuts its corners;
    a repeated fourth point draws the same. @req UI-48 @req UI-50 @req UI-93"""
    styles = {"f": {"fill-color": "danger"}, "round": {"border-radius": 20, "clip": True}}
    quad = TRI + TRI[-1:]
    square = [[0, 0], [100, 0], [100, 100], [0, 100]]
    boxed = {"type": "box", "width": 100, "height": 100, "class": "round"}
    same(tmp, "tri", shape_doc(shape("polygon", TRI, "f"), styles=styles),
         shape_doc(shape("polygon", quad, "f"), styles=styles), "a repeated fourth point changed the fill")
    _, clipped = same(tmp, "tri_clipped",
                      shape_doc(dict(boxed, children=[shape("polygon", TRI, "f")]), styles=styles),
                      shape_doc(dict(boxed, children=[shape("polygon", quad, "f")]), styles=styles),
                      "a clipped polygon's repeated fourth point changed the fill")
    for name in ("tri_a", "tri_clipped_b"):
        if clipped is not None and len(colours(tmp, name)) <= 2:
            fail(f"{name}: a polygon drew no antialiased edge")
    open_sq = render(tmp, "sq", shape_doc(shape("polygon", square, "f"), styles=styles))
    cut_sq = render(tmp, "sq_clipped", shape_doc(dict(boxed, children=[shape("polygon", square, "f")]), styles=styles))
    if open_sq is not None and open_sq == cut_sq:
        fail("a clipping box did not cut its polygon's corners")



def test_open_line_clipped(folder):
    """A rounded `clip` box cuts an open line's stroke to its corner, as it cuts a polygon. @req UI-48"""
    styles = {"s": {"stroke-color": "danger", "stroke-width": 10},
              "round": {"border-radius": 50, "clip": True}, "plain": {"border-radius": 50}}
    drawn = {}
    for name in ("plain", "round"):
        box = {"type": "box", "width": 100, "height": 100, "class": name,
               "children": [shape("line", [[0, 0], [100, 100]], "s")]}
        drawn[name] = render(folder, f"open_line_{name}", shape_doc(box, styles=styles))
    if drawn["plain"] is not None and drawn["plain"] == drawn["round"]:
        fail("a rounded clip box did not cut its open line's stroke at the corners")


SEAM_A = [[10, 10], [90, 22], [32, 90]]
SEAM_B = [[90, 22], [78, 86], [32, 90]]


def group(*kids):
    return {"type": "shapes", "width": 100, "height": 100, "children": list(kids)}


def mixes(px, c1, c2, tol=10):
    """Whether `px` lies on the blend from c1 to c2, to `tol` per channel: RGB565 rounds a blend by up to 8."""
    d = [b - a for a, b in zip(c1, c2)]
    n = sum(v * v for v in d)
    t = 0 if n == 0 else max(0.0, min(1.0, sum((p - a) * v for p, a, v in zip(px, c1, d)) / n))
    return all(abs(p - (a + t * v)) <= tol for p, a, v in zip(px, c1, d))


def three_way(tmp, name, fill_a, fill_b):
    """Pixels that blend the background with both fills: a seam, apart from the shared edge's two ends."""
    w, _, rows = read_png(tmp / f"{name}-{SIZE}.png")
    px = [tuple(r[i:i + 3]) for r in rows for i in range(0, w * 3, 3)]
    bg = max(set(px), key=px.count)
    return sum(1 for p in px if not (mixes(p, bg, fill_a) or mixes(p, bg, fill_b) or mixes(p, fill_a, fill_b)))


def solid(tmp, name):
    """The colour a render paints most after its background."""
    w, _, rows = read_png(tmp / f"{name}-{SIZE}.png")
    px = [tuple(r[i:i + 3]) for r in rows for i in range(0, w * 3, 3)]
    return sorted(set(px), key=px.count)[-2]


def test_seam(tmp):
    """Polygons of one group that share an edge show no seam: two same-coloured triangles, opaque or translucent,
    draw exactly the quad they make, and two coloured differently blend into each other, not the background, along
    it. @req UI-93"""
    styles = {"a": {"fill-color": "danger"}, "b": {"fill-color": "ok"}, "h": {"fill-color": "danger", "opacity": 50}}
    quad_pts = SEAM_A[:2] + SEAM_B[1:2] + SEAM_A[2:]
    docs = {"seam_two": shape_doc(group(shape("polygon", SEAM_A, "a"), shape("polygon", SEAM_B, "b")), styles=styles),
            "seam_a": shape_doc(group(shape("polygon", SEAM_A, "a")), styles=styles),
            "seam_b": shape_doc(group(shape("polygon", SEAM_B, "b")), styles=styles)}
    for c in ("a", "h"):
        docs[f"seam_pair_{c}"] = shape_doc(group(shape("polygon", SEAM_A, c), shape("polygon", SEAM_B, c)), styles=styles)
        docs[f"seam_quad_{c}"] = shape_doc(group(shape("polygon", quad_pts, c)), styles=styles)
    for name, d in docs.items():
        sendable(tmp, name, d)
        if render(tmp, name, d) is None:
            return
    for c in ("a", "h"):
        _, _, pr = read_png(tmp / f"seam_pair_{c}-{SIZE}.png")
        _, _, qr = read_png(tmp / f"seam_quad_{c}-{SIZE}.png")
        differ = sum(1 for a, b in zip(pr, qr) for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3])
        if differ:
            fail(f"two same-coloured triangles ({c}) sharing an edge differ from their quad in {differ} px: a seam")
    seam = three_way(tmp, "seam_two", solid(tmp, "seam_a"), solid(tmp, "seam_b"))
    if seam > 4:
        fail(f"two triangles sharing an edge let the background through {seam} px along it")



def moving(pts, ms=33):
    """`pts` 1 px right and back every `ms`, read from `tick`."""
    return [[calc(f"{x} + floor(tick / {ms}) % 2"), y] for x, y in pts]


def pixels(tmp, name):
    w, _, rows = read_png(tmp / f"{name}-{SIZE}.png")
    return [tuple(r[i:i + 3]) for r in rows for i in range(0, w * 3, 3)]


def test_seam_moving(tmp):
    """While `tick` moves them, polygons draw cheaper soft edges (one cover a row, from where the edge crosses mid-row)
    and still show no seam: two same-coloured triangles draw their quad but at the shared edge's ends, and two coloured
    differently blend into each other, not the background. A still quad draws otherwise, and one moved once a second
    draws as the still quad there. @req UI-93"""
    styles = {"a": {"fill-color": "danger"}, "b": {"fill-color": "ok"}}
    quad = SEAM_A[:2] + SEAM_B[1:2] + SEAM_A[2:]
    groups = {"moving_pair": group(shape("polygon", moving(SEAM_A), "a"), shape("polygon", moving(SEAM_B), "a")),
              "moving_quad": group(shape("polygon", moving(quad), "a")),
              "moving_two": group(shape("polygon", moving(SEAM_A), "a"), shape("polygon", moving(SEAM_B), "b")),
              "still_quad": group(shape("polygon", quad, "a")),
              "second_quad": group(shape("polygon", moving(quad, 1000), "a")),
              "still_quad_1": group(shape("polygon", [[x + 1, y] for x, y in quad], "a"))}
    for name, g in groups.items():
        d = shape_doc(g, styles=styles)
        sendable(tmp, name, d)
        if render(tmp, name, d, extra=("--tick", "1010" if name == "second_quad" else "660")) is None:   # 10 ms past a move
            return
    quad_px, still = pixels(tmp, "moving_quad"), pixels(tmp, "still_quad")
    if quad_px == still or len(set(quad_px)) <= 2:
        fail(f"a moving quad drew {len(set(quad_px))} colours, the still one's frame: {quad_px == still}; want soft and other")
    if pixels(tmp, "second_quad") != pixels(tmp, "still_quad_1"):
        fail("a quad moved once a second drew other than the still quad where it moved to")
    differ = sum(1 for a, b in zip(pixels(tmp, "moving_pair"), quad_px) if a != b)
    if differ > 6:
        fail(f"two moving same-coloured triangles differ from their quad in {differ} px: a seam")
    two = pixels(tmp, "moving_two")
    seam = three_way(tmp, "moving_two", *sorted(set(two), key=two.count)[-3:-1])
    if seam > 4:
        fail(f"two moving triangles let the background through {seam} px along their shared edge")


CONVEX = [[8, 30], [60, 6], [94, 40], [70, 92], [20, 80]]
SLIVER = [[4, 50], [96, 44], [96, 47], [4, 53]]   # rows where its two sides touch the same pixels


def spiked(pts):
    """The outline with a zero-area spike out of its first vertex: the same pixels, but no longer convex."""
    p, q = pts[0], pts[1]
    return [p, [p[0] + (p[1] - q[1]) // 4 - 4, p[1] - (p[0] - q[0]) // 4], p] + pts[1:]


def convex(pts):
    """rast_convex()'s rule: every non-zero turn the same way."""
    s = 0
    for i in range(len(pts)):
        a, b, c = pts[i], pts[(i + 1) % len(pts)], pts[(i + 2) % len(pts)]
        cr = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
        if cr and s and (cr > 0) != (s > 0):
            return False
        s = cr or s
    return True


def test_convex_runs(tmp):
    """A convex outline's rows are read as two runs of cells and any other's through the sorted cells it touched;
    both give a pixel the same coverage, so an outline draws as it does with a zero-area spike that makes it
    non-convex. @req UI-93"""
    styles = {"f": {"fill-color": "danger"}}
    for name, pts in (("pentagon", CONVEX), ("sliver", SLIVER)):
        if not convex(pts) or convex(spiked(pts)):
            fail(f"runs_{name}: the test outline or its spike is not what the test needs")
            continue
        same(tmp, f"runs_{name}", shape_doc(shape("polygon", pts, "f"), styles=styles),
             shape_doc(shape("polygon", spiked(pts), "f"), styles=styles),
             f"a convex {name} drew differently from the same outline drawn as a non-convex one")



def test_packed_tie(tmp):
    """A packed point is placed in integers, except at an exact half pixel, where it rounds as the double projection
    does: 64.6 % of 250 px (161.5) lands on 161, where 64.4 % does, not on 162. @req UI-50"""
    def bar(x):
        pts = [[0, 10], [x, 10], [x, 90], [0, 90]]
        return {"lumilang": 1, "id": "tie_probe", "classes": {"f": {"fill-color": "danger"}},
                "root": {"type": "box", "width": 250, "height": 100, "children": [
                    {"type": "shapes", "width": 250, "height": 100, "children": [
                        {"type": "polygon", "width": 250, "height": 100, "points": pts, "class": "f"}]}]}}
    same(tmp, "packed_tie", bar(64.6), bar(64.4), "a packed point at an exact half pixel rounded away from the double path")

def test_shape_opacity(tmp):
    """A group's polygon and line draw at their class's `opacity`: inside, the pixel is a blend of the fill and what
    lies beneath, not either. @req UI-59"""
    styles = {"f": {"fill-color": "danger"}, "h": {"fill-color": "danger", "opacity": 50},
              "s": {"stroke-color": "danger", "stroke-width": 12}, "sh": {"stroke-color": "danger", "stroke-width": 12, "opacity": 50}}
    quad = [[20, 20], [80, 20], [80, 80], [20, 80]]
    cases = {"opa_solid": shape("polygon", quad, "f"), "opa_half": shape("polygon", quad, "h"),
             "opa_line": shape("line", [[10, 50], [90, 50]], "s"), "opa_line_half": shape("line", [[10, 50], [90, 50]], "sh")}
    for name, node in cases.items():
        d = shape_doc(group(node), styles=styles)
        sendable(tmp, name, d)
        if render(tmp, name, d) is None:
            return
    for whole, half in (("opa_solid", "opa_half"), ("opa_line", "opa_line_half")):
        full = solid(tmp, whole)
        w, _, rows = read_png(tmp / f"{half}-{SIZE}.png")
        px = [tuple(r[i:i + 3]) for r in rows for i in range(0, w * 3, 3)]
        bg = max(set(px), key=px.count)
        part = sorted(set(px), key=px.count)[-2]
        if part == full or not mixes(part, bg, full) or abs(sum(part) - (sum(bg) + sum(full)) / 2) > 30:
            fail(f"{half}: drew {part}, not half way from {bg} to {full}: its `opacity` was not honoured")


OPACITY_KINDS = {
    "plain": {"points": [[10, 50], [90, 50]]},
    "polyline": {"points": [[10, 80], [50, 20], [90, 80]]},
    "ticks": {"ticks": {"count": 4, "from": 0, "to": 270, "inner": 20, "outer": 45}},
    "needle": {"needle": {"value": 50, "length": 45, "from": 0, "to": 270}},
    "flow": {"points": [[10, 50], [90, 50]],
             "motion": {"kind": "flow", "count": 3, "value": {"$": "power", "min": 0, "max": 100}}},
    "polygon": {"type": "polygon", "points": [[20, 20], [80, 20], [80, 80], [20, 80]]},
}


def opacity_doc(kind, opacity=None, box_opacity=None, drawn=True):
    """One line of `kind` in a 100x100 box; `opacity` on its class, `box_opacity` on the box."""
    paint = {"fill-color": "danger"} if kind == "polygon" else {"stroke-color": "danger", "stroke-width": 12}
    if opacity is not None:
        paint["opacity"] = opacity
    node = dict({"type": "line", "width": 100, "height": 100, "class": "paint"}, **OPACITY_KINDS[kind])
    box = {"type": "box", "width": 100, "height": 100, "children": [node] if drawn else []}
    if box_opacity is not None:
        box["style"] = {"opacity": box_opacity}
    return {"lumilang": 1, "id": "opacity_probe", "classes": {"paint": paint},
            "root": {"type": "box", "width": 100, "height": 100, "children": [box]}}


def test_line_opacity(scratch):
    """A line's `opacity`, and its box's, fades all it paints: at 0 nothing, at 100 the line without one, at 40 a
    blend 40 % of the way from beneath to its colour. @req UI-29"""
    state = {"power": 80}
    empty = render(scratch, "opa_empty", opacity_doc("plain", drawn=False))
    for kind in OPACITY_KINDS:
        cases = {"full": {}, "100": {"opacity": 100}, "0": {"opacity": 0}, "40": {"opacity": 40},
                 "box40": {"box_opacity": 40}}
        drawn = {}
        for case, args in cases.items():
            document = opacity_doc(kind, **args)
            sendable(scratch, f"opa_{kind}_{case}", document)
            drawn[case] = render(scratch, f"opa_{kind}_{case}", document, state if kind == "flow" else None)
        if None in drawn.values() or empty is None:
            continue
        if drawn["100"] != drawn["full"]:
            fail(f"{kind}: `opacity: 100` drew differently from no `opacity`")
        if drawn["0"] != empty:
            fail(f"{kind}: `opacity: 0` still drew the line")
        full = solid(scratch, f"opa_{kind}_full")
        for case in ("40", "box40"):
            width, _, rows = read_png(scratch / f"opa_{kind}_{case}-{SIZE}.png")
            pixels = [tuple(row[offset:offset + 3]) for row in rows for offset in range(0, width * 3, 3)]
            beneath = max(set(pixels), key=pixels.count)
            part = sorted(set(pixels), key=pixels.count)[-2]
            want = sum(beneath) * 0.6 + sum(full) * 0.4
            if part == full or not mixes(part, beneath, full) or abs(sum(part) - want) > 30:
                fail(f"{kind} {case}: drew {part}, not 40 % of the way from {beneath} to {full}")


def test_polar(tmp):
    """{radius, angle} is measured from the box centre, 0 degrees at three
    o'clock and clockwise, and mixes with [x, y] and {x, y}. @req UI-50"""
    polar = [{"radius": 40, "angle": a} for a in (0, 90, 180, 270)]
    clock = [[90, 50], [50, 90], [10, 50], [50, 10]]    # three, six, nine, twelve
    same(tmp, "polar_clock", shape_doc(shape("polygon", polar)), shape_doc(shape("polygon", clock)),
         "{radius 40, angle 0/90/180/270} did not land at three, six, nine and twelve o'clock")
    mixed = [[10, 10], {"x": 90, "y": 10}, {"radius": 40, "angle": 90}]
    same(tmp, "polar_mixed", shape_doc(shape("polygon", mixed)),
         shape_doc(shape("polygon", [[10, 10], [90, 10], [50, 90]])),
         "a list mixing [x, y], {x, y} and a polar point drew a different shape")


def test_rotate(tmp):
    """A constant `rotate` of 90 draws the points turned 90 degrees clockwise
    about the box centre. @req UI-50"""
    turned = [[90, 50], [50, 90], [10, 50]]
    same(tmp, "rotate_90", shape_doc(shape("polygon", TRI, rotate=90)),
         shape_doc(shape("polygon", turned)), "`rotate: 90` did not turn the points clockwise")
    same(tmp, "rotate_polar", shape_doc(shape("line", [{"radius": 40, "angle": 0}, [50, 50]], rotate=90)),
         shape_doc(shape("line", [[50, 90], [50, 50]])), "a turned polar point is off its circle")


DOT = {"type": "box", "class": "dot", "width": 10, "height": 10}


def dot_doc(node):
    """A dot over a polygon in a 100x100 box, so a misplaced dot shows. @req UI-51"""
    return shape_doc(shape("polygon", TRI), node, styles={"dot": {"background-color": "danger"}})


def test_at(tmp):
    """`at` from the parent box: polar and [x, y] name the same point, and
    [50, 50] is where a centring col puts the same dot."""
    same(tmp, "at_polar", dot_doc(dict(DOT, at={"radius": 40, "angle": 90})),
         dot_doc(dict(DOT, at=[50, 90])), "`at` {radius 40, angle 90} is not where [50, 90] is")
    col = {"type": "col", "justify": "center", "align": "center", "width": 100, "height": 100, "children": [DOT]}
    same(tmp, "at_centre", dot_doc(dict(DOT, at=[50, 50])), dot_doc(col),
         "`at: [50, 50]` is not the box's centre")


# --- UI-50/UI-51: resolved once the box is laid out -----------------------

def patched_same(tmp, name, patched, state, again, built, why):
    """`patched` rendered at `state` then patched to `again` must draw what
    `built` draws when rendered at `again` from the start."""
    a = render(tmp, f"{name}_patched", patched, state=state, again=again)
    b = render(tmp, f"{name}_built", built, state=again)
    if a is not None and b is not None and a != b:
        fail(f"{name}: {why}")


def test_late_layout(tmp):
    """A shape, a needle and a ring in `fill`/percentage boxes draw what they
    draw at the pixel size those resolve to. @req UI-50"""
    for kind, extra in (("polygon", {"points": TRI, "rotate": 30}),
                        ("line", {"needle": {"value": 30, "length": 45, "from": 0, "to": 270}}),
                        ("line", {"ticks": {"count": 6, "inner": 25, "outer": 45}})):
        tag = f"late_{kind}_{next(iter(k for k in extra if k != 'rotate'))}"
        same(tmp, tag, shape_doc(dict({"type": kind, "width": "fill", "height": "50%"}, **extra)),
             shape_doc(dict({"type": kind, "width": 100, "height": 50}, **extra)),
             f"a {kind} in a fill x 50% box is not the {kind} in the 100x50 box that resolves to")


def test_patched_height(tmp):
    """A shape's bound `height` patches without a rebuild, and its points - a
    box-unit expression among them - follow the new box exactly: no pixel
    lost to the box a re-evaluation reads. @req UI-41 @req UI-50"""
    node = {"type": "polygon", "width": 80, "height": read("hh"),
            "points": [[10, 10], [90, calc("20vh")], {"radius": 40, "angle": 90}]}
    patched_same(tmp, "patched_h", shape_doc(node), {"hh": 40}, {"hh": 90}, shape_doc(node),
                 "a polygon whose bound `height` was patched to 90 drew differently from one built at 90")
    moved = shape_doc(shape("line", [[0, 0], [calc("level"), 100]]))
    patched_same(tmp, "patched_pt", moved, {"level": 20}, {"level": 100}, moved,
                 "a point patched to 100 drew differently from one built at 100 - the "
                 "patch read a different box than the build")


def test_at_late(tmp):
    """`at` in a percentage box, in a patched box, and in a box that hugs
    only `at` children. @req UI-51"""
    def holder(w, h, *kids, **extra):
        return {"lumilang": 1, "id": "at_probe", "classes": {"dot": {"background-color": "danger"}},
                "root": {"type": "box", "width": 200, "height": 200,
                         "children": [dict({"type": "box", "width": w, "height": h, "children": list(kids)}, **extra)]}}
    dot = dict(DOT, at=[25, 75])
    same(tmp, "at_pct", holder("50%", "50%", dot), holder(100, 100, dot),
         "`at` in a 50% box is not where it is in the 100x100 box that resolves to")
    patched_same(tmp, "at_patched", holder(100, read("hh"), dot), {"hh": 40}, {"hh": 120},
                 holder(100, 120, dot),
                 "`at` in a box whose bound `height` was patched to 120 is not where a 120 px box puts it")
    column = {"lumilang": 1, "id": "at_hug", "classes": {"dot": {"background-color": "danger"}},
           "root": {"type": "col", "width": 100, "height": 100, "justify": "center", "align": "center"}}
    hug = dict(column, root=dict(column["root"], children=[
        {"type": "box", "width": "hug", "height": "hug", "padding": 10,
         "children": [dict(DOT, at=[0, 0]), dict(DOT, at=[100, 100])]}]))
    same(tmp, "at_hug", hug, dict(column, root=dict(column["root"], children=[DOT])),
         "a box that hugs only `at` children did not collapse to its padding, "
         "both children at its centre")


def doc_wh(points, w=100, h=50):
    node = {"type": "line", "id": "ln", "width": w, "height": h, "points": points}
    return box_doc(node, "unit_probe", w=w, h=h)


def test_no_default_unit(tmp):
    """A bare, unsuffixed number inside a points-expr is plain, dimensionless
    arithmetic - identical to that number as a literal point, never an
    implicit percent. @req UI-43"""
    literal = doc_wh([[0, 0], [50, 50]])
    expr = doc_wh([[0, 0], [calc("50"), calc("50")]])
    a = render(tmp, "unit_literal", literal)
    b = render(tmp, "unit_expr_bare", expr)
    sendable(tmp, "unit_expr_bare", expr)
    if a is None or b is None:
        return
    if a != b:
        fail("a bare '50' inside a points-expr drew a different point than "
             "the literal 50 - a bare number must be plain arithmetic on "
             "the same 0-100 scale, not an implicit unit")


def test_unit_pct(tmp):
    """`%` inside a points-expr is the literal 0-100 number directly -
    UI-42's own global `%` (n/100) does not apply at this call site.
    @req UI-43"""
    literal = doc_wh([[0, 0], [30, 30]])
    expr = doc_wh([[0, 0], [calc("30%"), calc("30%")]])
    a = render(tmp, "pct_literal", literal)
    b = render(tmp, "pct_expr", expr)
    sendable(tmp, "pct_expr", expr)
    if a is None or b is None:
        return
    if a != b:
        fail("'30%' inside a points-expr did not draw the same point as "
             "the literal 30 - this call site's `%` must be the literal "
             "0-100 number, not UI-42's global n/100 fraction")


def test_unit_mm(tmp):
    """`mm` resolves through mm_to_px() and is expressed as percent of THIS
    coordinate's own axis - the identical `10mm` literal must land at a
    different pixel on the x axis (100px wide) than the y axis (50px wide)
    of the same box. @req UI-43"""
    doc_x = doc_wh([[0, 0], [calc("10mm"), 0]])
    doc_y = doc_wh([[0, 0], [0, calc("10mm")]])
    ax = render(tmp, "mm_x", doc_x)
    ay = render(tmp, "mm_y", doc_y)
    sendable(tmp, "mm_x", doc_x)
    sendable(tmp, "mm_y", doc_y)
    if ax is None or ay is None:
        return
    if ax == ay:
        fail("'10mm' on the x axis (100px wide) and the y axis (50px "
             "wide) of the same box drew the same framebuffer - mm must "
             "be expressed as percent of ITS OWN axis, not a fixed pixel "
             "count or a fixed percent")


def test_unit_vw_vh_cross_axis(tmp):
    """`vw` used in a y-expression re-expresses that percent-of-width
    against percent-of-height (and vice versa) - on a 100x50 (non-square)
    box, `20vw` in a y-expression must land differently than a plain `20`
    (already percent-of-height, y's own natural scale), and `20vw` in an
    x-expression (its own natural axis) must equal a plain `20`. @req UI-43"""
    plain_y = doc_wh([[0, 0], [0, calc("20")]])
    cross_y = doc_wh([[0, 0], [0, calc("20vw")]])
    a = render(tmp, "vw_plain_y", plain_y)
    b = render(tmp, "vw_cross_y", cross_y)
    sendable(tmp, "vw_cross_y", cross_y)
    if a is not None and b is not None and a == b:
        fail("'20vw' in a y-expression on a 100x50 (non-square) box drew "
             "the same point as a plain '20' - vw used cross-axis must "
             "re-express against the OTHER axis, not equal the bare "
             "number")

    plain_x = doc_wh([[0, 0], [calc("20"), 0]])
    same_x = doc_wh([[0, 0], [calc("20vw"), 0]])
    c = render(tmp, "vw_plain_x", plain_x)
    d = render(tmp, "vw_same_axis", same_x)
    sendable(tmp, "vw_same_axis", same_x)
    if c is None or d is None:
        return
    if c != d:
        fail("'20vw' used in an x-expression (vw's own natural axis) drew "
             "a different point than a plain '20' - same-axis vw must be "
             "the identity")


def doc_state_geom(w=100, h=50):
    node = {"type": "line", "id": "ln", "width": w, "height": h,
            "points": [[0, 0], [calc("level"), calc("level + 10vw")]]}
    return box_doc(node, "state_geom_probe", w=w, h=h)


def test_state_and_geometry(tmp):
    """A `level`-style state reference and a `vw` reserved identifier must
    both resolve correctly in the SAME expression - a real state binding
    alongside a box-aware unit suffix, neither at the expense of the
    other. @req UI-43"""
    document = doc_state_geom()
    a = render(tmp, "state_geom_10", document, state={"level": 10})
    b = render(tmp, "state_geom_40", document, state={"level": 40})
    sendable(tmp, "state_geom_40", document)
    if a is None or b is None:
        return
    if a == b:
        fail("a points-expr reading both a 'level' state key and 'vw' in "
             "the same expression did not move when 'level' changed - the "
             "reserved geometry identifier must not block the real state "
             "binding it shares an expression with")


def test_decimal_coords(tmp):
    """`at` and `points` take decimals (#1404): they draw as `{"expr": "13.5"}`
    does, not as the rounded integer, and lumilangcheck accepts them."""
    def ex(v):
        return calc(str(v))

    def at_doc(c):
        return box_doc({"type": "label", "id": "t", "text": "o", "at": c}, "at_dec", w="fill", h="fill")

    def line_doc(c):
        return box_doc({"type": "line", "id": "ln", "width": "fill", "height": "fill", "points": c},
                       "pts_dec", w="fill", h="fill")

    cases = (("at", at_doc, [13.5, 40.5], [14, 41]),
             ("points", line_doc, [[10.5, 20.25], [89.5, 70.75]], [[11, 20], [90, 71]]))
    for kind, make, dec, rnd in cases:
        as_expr = [ex(v) for v in dec] if kind == "at" else [[ex(v) for v in p] for p in dec]
        sendable(tmp, f"dec_{kind}", make(dec))
        d, e, w = (render(tmp, f"dec_{kind}_{n}", make(c)) for n, c in (("plain", dec), ("expr", as_expr), ("int", rnd)))
        if None in (d, e, w):
            continue
        if d != e:
            fail(f"decimal {kind}: a plain number drew {d}, an expr {e}")
        if d == w:
            fail(f"decimal {kind}: the decimals drew as their rounded integers")


def main():
    with pixelrun.session(__doc__, CARRIER, SIZE) as tmp:
        seen = test_paint(tmp)
        test_points(tmp)
        test_ticks(tmp)
        test_needle(tmp)
        test_needle_points(tmp)
        test_trend(tmp)
        test_route(tmp)
        test_points_repeat(tmp)
        test_point_index(tmp)
        test_fill_general(tmp)
        test_fill_decoupled_color(tmp)
        test_no_default_unit(tmp)
        test_unit_pct(tmp)
        test_unit_mm(tmp)
        test_unit_vw_vh_cross_axis(tmp)
        test_state_and_geometry(tmp)
        test_polygon(tmp)
        test_triangle(tmp)
        test_open_line_clipped(tmp)
        test_point_cap(tmp)
        test_seam(tmp)
        test_seam_moving(tmp)
        test_convex_runs(tmp)
        test_packed_tie(tmp)
        test_shape_opacity(tmp)
        test_line_opacity(tmp)
        test_polar(tmp)
        test_at(tmp)
        test_rotate(tmp)
        test_late_layout(tmp)
        test_patched_height(tmp)
        test_at_late(tmp)
        test_decimal_coords(tmp)
    print(f"\nline: {len(CASES)} paint case(s), "
          f"{len(set(seen.values()))} distinct framebuffer(s), "
          f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
