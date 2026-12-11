#!/usr/bin/env python3
"""The connector router: a `line` whose points come from the layout.

    route.py check                      the router's own invariants
    route.py header [out.h]             regenerate lumilang_route_data.h

A route names two elements (and optionally a side of each: n e s w); the
router turns the elements' rectangles into a polyline. Everything here is
integer pixel arithmetic, on purpose: lumilang/engine/theme/lumilang_route.c is the
same derivation in C and lumilang/test_route.py holds the two to identical
output for every case. Prior art, adopted rather than reinvented: Graphviz's
compass ports (the vocabulary), ELK's orthogonal router and edge spacing,
dagre's port ordering, draw.io's orthogonal edge style, d3-shape's link
curve. lumilang/SPEC.md section 7 (line: route).
"""
import argparse
import json
import math
import sys
from pathlib import Path

from _gen import emit, report

HERE = Path(__file__).absolute().parent
DATA = json.loads((HERE.parent / "lumilang-tools/packages/lumilangcheck" / "route.json").read_text())

SIDES = ("n", "e", "s", "w")
SHAPES = ("curve", "ortho", "straight")
CURVE_SEGMENTS = DATA["curve_segments"]
MAX_ROUTES = DATA["max_routes"]

# How far a curve's own flattening may miss the true Bezier, as a percentage
# of the resolved stroke/flow width - never a pixel constant. The same
# number and the same rationale as lumilang/engine/lumilang_style.inc's
# LUMILANG_ROUTE_SIMPLIFY_PCT (research/lvgl-polyline.md): 10%, not 25%, holds
# the worst corner-cut sub-pixel for nine tenths of the point-count saving.
LUMILANG_ROUTE_SIMPLIFY_PCT = 10


# ---------------------------------------------------------------- geometry --

def side_center(rect, side):
    x, y, w, h = rect
    return {"n": (x + w // 2, y), "s": (x + w // 2, y + h),
            "w": (x, y + h // 2), "e": (x + w, y + h // 2)}[side]


def side_span(rect, side):
    """(start, length) of a side along its own axis, and that axis (0 = x)."""
    x, y, w, h = rect
    return ((x, w, 0) if side in ("n", "s") else (y, h, 1))


def normal(side):
    return {"n": (0, -1), "s": (0, 1), "w": (-1, 0), "e": (1, 0)}[side]


def dist2(a, b):
    return (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2


def shortest_sides(ra, rb):
    """The side pair with the shortest straight distance between side
    centres; ties break in SIDES order, so the answer is a pure function."""
    best = None
    for sa in SIDES:
        for sb in SIDES:
            d = dist2(side_center(ra, sa), side_center(rb, sb))
            if best is None or d < best[0]:
                best = (d, sa, sb)
    return best[1], best[2]


# ------------------------------------------------------------------ ports --

def spread_ports(rects, routes, gap):
    """Where each route attaches on each side it uses. Routes on one side are
    ordered by their far endpoint along the side's axis (the barycenter
    trick), spaced so painted edges keep `gap` between them; a side too short
    for them distributes evenly, touching, and says so. Returns
    ({(route_index, end): (x, y)}, findings)."""
    groups = {}
    for i, r in enumerate(routes):
        for end in ("from", "to"):
            el, side = r[end], r[end + "_side"]
            far = r["to" if end == "from" else "from"]
            axis = side_span(rects[el], side)[2]
            far_pos = side_center(rects[far], r[("to" if end == "from" else "from") + "_side"])[axis]
            groups.setdefault((el, side), []).append((far_pos, r["id"], i, end))
    ports, findings = {}, []
    for (el, side) in sorted(groups, key=lambda k: (k[0], SIDES.index(k[1]))):
        members = groups[(el, side)]
        members.sort()
        start, length, axis = side_span(rects[el], side)
        ts = [routes[i]["thickness"] for _, _, i, _ in members]
        needed = sum(ts) + gap * (len(members) - 1)
        k = len(members)
        if needed <= length:
            pos = start + (length - needed) // 2
            for (_, _, i, end), t in zip(members, ts, strict=True):
                center = pos + t // 2
                ports[(i, end)] = _on_side(rects[el], side, center)
                pos += t + gap
        else:
            findings.append({"element": el, "side": side, "routes": k,
                             "shortfall": needed - length})
            for j, (_, _, i, end) in enumerate(members):
                center = start + (length * (j + 1)) // (k + 1)
                ports[(i, end)] = _on_side(rects[el], side, center)
    return ports, findings


def _on_side(rect, side, along):
    x, y, w, h = rect
    return {"n": (along, y), "s": (along, y + h), "w": (x, along), "e": (x + w, along)}[side]


# ------------------------------------------------------------------ shapes --

def straight(p0, p1):
    return [p0, p1]


def ortho(p0, s0, p1, s1):
    """Manhattan, at most two bends: leave the port along its side's normal,
    cross at the middle, arrive along the other side's normal."""
    if s0 in ("n", "s"):
        mid = (p0[1] + p1[1]) // 2
        return [p0, (p0[0], mid), (p1[0], mid), p1]
    mid = (p0[0] + p1[0]) // 2
    return [p0, (mid, p0[1]), (mid, p1[1]), p1]


def ortho_channel(pts, s0):
    """(orientation, coordinate) of the middle segment - what a lane offsets."""
    return ("h", pts[1][1]) if s0 in ("n", "s") else ("v", pts[1][0])


def _flatness_d_sq(chord0, chord1, p):
    """(perpendicular distance from p to the chord0-chord1 line, times 16)
    squared - route_simplify()'s own Douglas-Peucker distance test
    (lumilang/engine/lumilang_style.inc), reused as-is so both the C twin's
    Douglas-Peucker pass and this adaptive builder read one convention."""
    dx, dy = chord1[0] - chord0[0], chord1[1] - chord0[1]
    len_sq = dx * dx + dy * dy
    ex, ey = p[0] - chord0[0], p[1] - chord0[1]
    if len_sq == 0:
        return (ex * ex + ey * ey) * 256
    cross = dx * ey - dy * ex
    return (cross * cross * 256) // len_sq


# The fixed-point unit _adaptive_flatten() carries its points in while it
# subdivides: 1 unit = 1/SUBDIV_SCALE true pixel. A floor-average applied
# directly to whole-pixel coordinates discards up to half a pixel per
# chop; four chained chops can misplace a point enough to flip which way
# two neighbouring segments turn, even on a curve that never reverses
# (@req UI-37, PR description has the measured case). Scaling up first
# means each chop rounds off only a sub-pixel fraction; _descale() is
# the one place true-pixel precision is spent. lumilang_route.c's constant
# matches.
SUBDIV_SCALE = 64


def _scale(p):
    return (p[0] * SUBDIV_SCALE, p[1] * SUBDIV_SCALE)


def _descale(p):
    """p, in SUBDIV_SCALE units, rounded to the nearest whole pixel, ties
    away from zero - math.floor(x + 0.5) rounds ties up regardless of
    sign, so the negative half is mirrored explicitly instead."""
    def r1(v):
        return (v + SUBDIV_SCALE // 2) // SUBDIV_SCALE if v >= 0 \
            else -((-v + SUBDIV_SCALE // 2) // SUBDIV_SCALE)
    return (r1(p[0]), r1(p[1]))


def _adaptive_flatten(p0, c0, c1, p3, tol_sq, max_depth):
    """Plain recursive de Casteljau subdivision, depth-capped: test this
    segment's own flatness once - within tolerance, or the depth budget is
    spent - emit its endpoint; otherwise split at the midpoint and recurse
    left then right, in order. No segment list, no per-iteration "which one
    is worst" scan - the depth limit alone is the point budget (max_depth=4
    -> at most 2**4 + 1 = 17 points, CURVE_SEGMENTS + 1 exactly, matching
    lumilang_route_out_t.pt[]'s real capacity - a route line's ld->n_alloc is
    sized to that, so overrunning it would silently truncate the tail of
    the path in route_take()). p0/c0/c1/p3 arrive already in SUBDIV_SCALE
    units (curve() scales them once on the way in) but _flatness_d_sq() is
    tested on a *descaled* copy of each, against the plain unscaled
    tol_sq - not on the fixed-point values directly, which would push the
    C twin's cross-product through SUBDIV_SCALE**4 and overflow its int64_t
    on a large panel (800x480, a real shipped size); Python has no such
    ceiling, but the two stay bit-identical only by doing the same
    arithmetic. Same integer de Casteljau midpoint chop and floor-division
    as every other midpoint in this file. A worst-deviation-first variant
    (an explicit segment/score array, rescanned each split to pick which
    segment to refine next) was tried and measured first - real gains on a
    sharply-bending curve, but real compiled-code growth (+2,274 B / +2.8%,
    one lvglcmp CAP-3 section) for a benefit invisible on most real routes.
    This version still regresses that same CAP-3 section, but by less
    (+1,896 B / +2.3%, measured identically) - the real esp32c3 firmware
    build is 256 B smaller than before this change, but the host-build
    CAP-3 gate and the embedded target disagree on direction here, and the
    gate is the one that is named."""
    p0d, c0d, c1d, p3d = _descale(p0), _descale(c0), _descale(c1), _descale(p3)
    if max_depth <= 0 or (_flatness_d_sq(p0d, p3d, c0d) <= tol_sq and
                           _flatness_d_sq(p0d, p3d, c1d) <= tol_sq):
        return [p3d]

    def mid(a, b):
        return ((a[0] + b[0]) // 2, (a[1] + b[1]) // 2)

    q0, q1, q2 = mid(p0, c0), mid(c0, c1), mid(c1, p3)
    r0, r1 = mid(q0, q1), mid(q1, q2)
    s = mid(r0, r1)
    left = _adaptive_flatten(p0, q0, r0, s, tol_sq, max_depth - 1)
    right = _adaptive_flatten(s, r1, q2, p3, tol_sq, max_depth - 1)
    return left + right


def curve(p0, s0, p1, s1, thickness=1):
    """A cubic leaving each port perpendicular to its side, adaptively
    flattened to the same tolerance route_simplify()'s Douglas-Peucker
    already thins to (10% of the resolved stroke/flow width) - so
    flattening itself now places points where the curve bends, rather
    than sampling CURVE_SEGMENTS uniform chords and thinning afterward.
    Point count varies with curvature and `thickness`; never exceeds
    CURVE_SEGMENTS + 1 (lumilang_route_out_t.pt[]'s real capacity, and
    exactly what 4 levels of recursive halving can produce). Integer
    Bezier so both twins agree exactly."""
    n0, n1 = normal(s0), normal(s1)
    d = max(math.isqrt(dist2(p0, p1)) // 3, DATA["curve_reach_px"])
    c0 = (p0[0] + n0[0] * d, p0[1] + n0[1] * d)
    c1 = (p1[0] + n1[0] * d, p1[1] + n1[1] * d)
    eps16 = max(1, thickness) * 16 * LUMILANG_ROUTE_SIMPLIFY_PCT // 100
    tol_sq = eps16 * eps16
    return [p0] + _adaptive_flatten(_scale(p0), _scale(c0), _scale(c1), _scale(p1),
                                    tol_sq, 4)


def clamp(pts, bounds):
    x, y, w, h = bounds
    return [(min(max(px, x), x + w), min(max(py, y), y + h)) for px, py in pts]


# ------------------------------------------------------------------- lanes --

def assign_lanes(routes, polylines, gap):
    """Ortho routes whose middle segment shares a channel get parallel lanes:
    edge-to-edge clearance of `gap`, ordered like their ports (by the far
    endpoint), so lanes never swap. Returns {route_index: lane}."""
    channels = {}
    for i, (r, pts) in enumerate(zip(routes, polylines, strict=True)):
        if r["shape"] != "ortho":
            continue
        orient, coord = ortho_channel(pts, r["from_side"])
        key = (orient, coord // max(1, gap))
        channels.setdefault(key, []).append(i)
    lanes = {}
    for key, members in channels.items():
        members.sort(key=lambda i: (routes[i]["far_pos"], routes[i]["id"]))
        ts = [routes[i]["thickness"] for i in members]
        total = sum(ts) + gap * (len(members) - 1)
        pos = -total // 2
        for lane, (i, t) in enumerate(zip(members, ts, strict=True)):
            lanes[i] = lane
            off = pos + t // 2
            orient = key[0]
            pts = polylines[i]
            if orient == "h":
                polylines[i] = [pts[0], (pts[1][0], pts[1][1] + off), (pts[2][0], pts[2][1] + off), pts[3]]
            else:
                polylines[i] = [pts[0], (pts[1][0] + off, pts[1][1]), (pts[2][0] + off, pts[2][1]), pts[3]]
            pos += t + gap
    return lanes


# ------------------------------------------------------------ the router --

def fingerprint(rects, bounds, gap):
    h = 2166136261
    for k in sorted(rects):
        for v in rects[k]:
            h = ((h ^ (v & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    for v in list(bounds) + [gap]:
        h = ((h ^ (v & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return h


def route(rects, routes, gap, bounds):
    """rects: {id: (x, y, w, h)} in screen px; routes: [{id, from, to,
    from_port, to_port, shape, thickness}]; gap: px; bounds: the ancestor
    rect. Returns {"routes": [{id, from_side, to_side, ports, lane, points}],
    "findings": [...], "fingerprint": u32}."""
    rs = []
    for r in sorted(routes, key=lambda r: r["id"]):
        ra, rb = rects[r["from"]], rects[r["to"]]
        sa, sb = shortest_sides(ra, rb)
        rs.append(dict(r, from_side=r.get("from_port") or sa, to_side=r.get("to_port") or sb,
                       shape=r.get("shape") or "curve", thickness=max(1, r.get("thickness", 1))))
    for r in rs:
        axis = side_span(rects[r["from"]], r["from_side"])[2]
        r["far_pos"] = side_center(rects[r["to"]], r["to_side"])[axis]
    ports, findings = spread_ports(rects, rs, gap)
    polylines = []
    for i, r in enumerate(rs):
        p0, p1 = ports[(i, "from")], ports[(i, "to")]
        if r["shape"] == "straight":
            pts = straight(p0, p1)
        elif r["shape"] == "ortho":
            pts = ortho(p0, r["from_side"], p1, r["to_side"])
        else:
            pts = curve(p0, r["from_side"], p1, r["to_side"], r["thickness"])
        polylines.append(pts)
    lanes = assign_lanes(rs, polylines, gap)
    out = []
    for i, r in enumerate(rs):
        out.append({"id": r["id"], "from_side": r["from_side"], "to_side": r["to_side"],
                    "ports": [ports[(i, "from")], ports[(i, "to")]],
                    "lane": lanes.get(i, 0), "points": clamp(polylines[i], bounds)})
    return {"routes": out, "findings": findings, "fingerprint": fingerprint(rects, bounds, gap)}


def crossings(result):
    """How many pairs of polylines cross - counted, never asserted zero."""
    def seg_cross(a, b, c, d):
        def orient(p, q, r):
            v = (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
            return (v > 0) - (v < 0)
        return orient(a, b, c) != orient(a, b, d) and orient(c, d, a) != orient(c, d, b)
    n = 0
    rs = result["routes"]
    for i in range(len(rs)):
        for j in range(i + 1, len(rs)):
            pi, pj = rs[i]["points"], rs[j]["points"]
            for a in range(len(pi) - 1):
                for b in range(len(pj) - 1):
                    if seg_cross(pi[a], pi[a + 1], pj[b], pj[b + 1]):
                        n += 1
    return n


def check():
    bad = []
    if not 2 <= CURVE_SEGMENTS <= 30:
        bad.append("curve_segments must leave room inside LUMILANG_LINE_MAX_POINTS")
    if DATA["gap_mm"] <= 0 or DATA["curve_reach_px"] <= 0:
        bad.append("gap and reach must be positive")
    return bad


def header(out=None):
    text = f"""/* GENERATED by lumilang/route.py header - do not edit.
 * The numbers behind the router, from lumilang-tools/packages/lumilangcheck/route.json; lumilang_route.c is
 * the same derivation in C and lumilang/test_route.py holds the two to the
 * same output. Regenerate with:  python3 lumilang/route.py header  */
#pragma once
#define LUMILANG_ROUTE_CURVE_SEGMENTS {CURVE_SEGMENTS}
#define LUMILANG_ROUTE_MAX_ROUTES {MAX_ROUTES}
#define LUMILANG_ROUTE_MAX_ANCHORS {DATA["max_anchors"]}
#define LUMILANG_ROUTE_REACH_PX {DATA["curve_reach_px"]}
#define LUMILANG_ROUTE_GAP_MM_X100 {int(round(DATA["gap_mm"] * 100))}
"""
    return emit(text, out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("check")
    s = sub.add_parser("header")
    s.add_argument("out", nargs="?", default=str(HERE.parent / "lumilang" / "engine" / "theme" / "lumilang_route_data.h"))
    a = ap.parse_args(argv)
    if a.cmd == "check":
        return report("route", check())
    header(a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
