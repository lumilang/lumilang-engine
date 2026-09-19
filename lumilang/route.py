#!/usr/bin/env python3
"""The connector router: a `line` whose points come from the layout.

    route.py check                      the router's own invariants
    route.py header [out.h]             regenerate lumilang_route_data.h

A route names two elements (and optionally a side of each: n e s w); the
router turns the elements' rectangles into a polyline. Everything here is
integer pixel arithmetic, on purpose: panel/main/theme/lumilang_route.c is the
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

HERE = Path(__file__).resolve().parent
DATA = json.loads((HERE / "route.json").read_text())

SIDES = ("n", "e", "s", "w")
SHAPES = ("curve", "ortho", "straight")
CURVE_SEGMENTS = DATA["curve_segments"]
MAX_ROUTES = DATA["max_routes"]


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


def curve(p0, s0, p1, s1):
    """A cubic leaving each port perpendicular to its side, flattened to
    CURVE_SEGMENTS chords; integer Bezier so both twins agree exactly."""
    n0, n1 = normal(s0), normal(s1)
    d = max(math.isqrt(dist2(p0, p1)) // 3, DATA["curve_reach_px"])
    c0 = (p0[0] + n0[0] * d, p0[1] + n0[1] * d)
    c1 = (p1[0] + n1[0] * d, p1[1] + n1[1] * d)
    n = CURVE_SEGMENTS
    out = []
    for k in range(n + 1):
        t, u = k, n - k
        wx = u * u * u * p0[0] + 3 * u * u * t * c0[0] + 3 * u * t * t * c1[0] + t * t * t * p1[0]
        wy = u * u * u * p0[1] + 3 * u * u * t * c0[1] + 3 * u * t * t * c1[1] + t * t * t * p1[1]
        den = n * n * n
        out.append(((wx + den // 2) // den, (wy + den // 2) // den))
    return out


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
            pts = curve(p0, r["from_side"], p1, r["to_side"])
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
 * The numbers behind the router, from lumilang/route.json; lumilang_route.c is
 * the same derivation in C and lumilang/test_route.py holds the two to the
 * same output. Regenerate with:  python3 lumilang/route.py header  */
#pragma once
#define LUMILANG_ROUTE_CURVE_SEGMENTS {CURVE_SEGMENTS}
#define LUMILANG_ROUTE_MAX_ROUTES {MAX_ROUTES}
#define LUMILANG_ROUTE_MAX_ANCHORS {DATA["max_anchors"]}
#define LUMILANG_ROUTE_REACH_PX {DATA["curve_reach_px"]}
#define LUMILANG_ROUTE_GAP_MM_X100 {int(round(DATA["gap_mm"] * 100))}
"""
    if out:
        Path(out).write_text(text)
    else:
        sys.stdout.write(text)
    return text


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("check")
    s = sub.add_parser("header")
    s.add_argument("out", nargs="?", default=str(HERE.parent / "panel" / "main" / "theme" / "lumilang_route_data.h"))
    a = ap.parse_args(argv)
    if a.cmd == "check":
        bad = check()
        for b in bad:
            print("FAIL", b)
        print("route: ok" if not bad else f"route: {len(bad)} failure(s)")
        return 1 if bad else 0
    header(a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
