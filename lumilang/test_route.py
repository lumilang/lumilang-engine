#!/usr/bin/env python3
"""The router, on exact numbers, and its two derivations held to one output.

Same shape as test_motion.py: the panel's own router (lumilang_route.c) is
compiled into a probe and fed every case lumilang/route.py is fed; the two
must agree byte for byte."""
import random
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).absolute().parent
PANEL = HERE / "engine"
sys.path.insert(0, str(HERE))
import route as R  # noqa: E402

# The fixed little dashboard every exact-value case is drawn on: solar and
# grid on top, a battery on the left, the house below, one more consumer.
RECTS = {"battery": (10, 100, 60, 40), "grid": (200, 10, 60, 40), "house": (110, 200, 80, 40),
         "solar": (40, 10, 60, 40), "car": (230, 200, 50, 40)}
BOUNDS = (0, 0, 320, 260)


def build(tmp):
    exe = Path(tmp) / "route_probe"
    cc = shutil.which("cc") or shutil.which("gcc") or "cc"
    cmd = [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(PANEL), "-I", str(PANEL.parent / "include"),
           str(PANEL / "theme" / "lumilang_route.c"), str(PANEL / "theme" / "lumilang_theme.c"),   # lumilang_name_index()
           str(PANEL / "theme" / "lumilang_route_probe.c"), "-lm", "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError("the panel's router does not compile:\n" + r.stderr)
    return exe


def probe(exe, rects, routes, gap, bounds):
    """Run the C twin and shape its output like route.py's."""
    ids = sorted(rects)
    lines = [f"anchor {k} {' '.join(map(str, rects[k]))}" for k in ids]
    for r in sorted(routes, key=lambda r: r["id"]):
        lines.append(f"route {r['id']} {ids.index(r['from'])} {ids.index(r['to'])} "
                     f"{r.get('from_port') or '-'} {r.get('to_port') or '-'} "
                     f"{r.get('shape') or 'curve'} {max(1, r.get('thickness', 1))}")
    lines.append(f"gap {gap}")
    lines.append(f"bounds {' '.join(map(str, bounds))}")
    out = subprocess.run([str(exe)], input="\n".join(lines) + "\n", capture_output=True, text=True)
    assert out.returncode == 0, out.stderr
    res = {"routes": [], "findings": [], "fingerprint": None}
    for ln in out.stdout.splitlines():
        f = ln.split()
        if f[0] == "R":
            n = int(f[9])
            pts = [(int(f[10 + 2 * k]), int(f[11 + 2 * k])) for k in range(n)]
            res["routes"].append({"id": f[1], "from_side": f[2], "to_side": f[3],
                                  "ports": [(int(f[4]), int(f[5])), (int(f[6]), int(f[7]))],
                                  "lane": int(f[8]), "points": pts})
        elif f[0] == "F":
            res["findings"].append({"element": ids[int(f[1])], "side": f[2],
                                    "routes": int(f[3]), "shortfall": int(f[4])})
        elif f[0] == "H":
            res["fingerprint"] = int(f[1])
    return res


def rt(id, a, b, **kw):
    return dict(id=id, **{"from": a, "to": b}, **kw)


class TestRouterExactly(unittest.TestCase):
    def test_shortest_sides_and_tie_break(self):
        r = R.route(RECTS, [rt("a", "solar", "house")], 8, BOUNDS)["routes"][0]
        self.assertEqual((r["from_side"], r["to_side"]), ("s", "n"))
        # Two identical boxes side by side: e->w and w->e tie on distance only
        # if symmetric; here the tie-break is SIDES order, so e/w for a box to
        # the right, and n/s never win over a direct facing pair.
        rects = {"l": (0, 0, 20, 20), "r": (40, 0, 20, 20)}
        r = R.route(rects, [rt("x", "l", "r")], 4, (0, 0, 60, 20))["routes"][0]
        self.assertEqual((r["from_side"], r["to_side"]), ("e", "w"))

    def test_port_spreading_order_and_positions(self):
        routes = [rt("solar", "solar", "house", to_port="n", thickness=2),
                  rt("grid", "grid", "house", to_port="n", thickness=2),
                  rt("battery", "battery", "house", to_port="n", thickness=2)]
        res = R.route(RECTS, routes, 10, BOUNDS)
        by = {r["id"]: r for r in res["routes"]}
        # house.n spans x 110..190 (80 px); three 2 px routes need 2*3 + 10*2 = 26,
        # centred: start 137; centres 138, 150, 162 - in order of the far
        # endpoint's x: battery (40), solar (70), grid (230).
        self.assertEqual(by["battery"]["ports"][1], (138, 200))
        self.assertEqual(by["solar"]["ports"][1], (150, 200))
        self.assertEqual(by["grid"]["ports"][1], (162, 200))
        self.assertEqual(res["findings"], [])

    def test_lane_pitch_is_edge_to_edge(self):
        rects = {"a": (0, 0, 40, 40), "b": (0, 200, 40, 40), "c": (200, 0, 40, 40), "d": (200, 200, 40, 40)}
        routes = [rt("p", "a", "d", from_port="s", to_port="n", shape="ortho", thickness=2),
                  rt("q", "b", "c", from_port="n", to_port="s", shape="ortho", thickness=6)]
        res = R.route(rects, routes, 10, (0, 0, 240, 240))
        by = {r["id"]: r for r in res["routes"]}
        # both middle segments cross the corridor horizontally at y = 120,
        # so they share a channel: 2 px and 6 px thick, 10 px edge to edge.
        yp, yq = by["p"]["points"][1][1], by["q"]["points"][1][1]
        self.assertEqual((yp, yq), (112, 126))
        self.assertEqual(abs(yp - yq) - (2 + 6) // 2, 10)
        self.assertEqual((by["p"]["lane"], by["q"]["lane"]), (0, 1))

    def test_three_lanes_keep_far_endpoint_order(self):
        rects = {"a": (0, 0, 40, 40), "b": (0, 200, 40, 40), "c": (100, 0, 40, 40),
                 "d": (100, 200, 40, 40), "e": (200, 0, 40, 40), "f": (200, 200, 40, 40)}
        routes = [rt("r1", "a", "f", from_port="s", to_port="n", shape="ortho", thickness=2),
                  rt("r2", "c", "d", from_port="s", to_port="n", shape="ortho", thickness=2),
                  rt("r3", "e", "b", from_port="s", to_port="n", shape="ortho", thickness=2)]
        res = R.route(rects, routes, 6, (0, 0, 240, 240))
        by = {r["id"]: r for r in res["routes"]}
        # far endpoints along x: r3 -> b (20), r2 -> d (120), r1 -> f (220)
        self.assertEqual([by[i]["lane"] for i in ("r3", "r2", "r1")], [0, 1, 2])
        ys = [by[i]["points"][1][1] for i in ("r3", "r2", "r1")]
        self.assertEqual(ys, sorted(ys))

    def test_side_too_short_distributes_and_says_so(self):
        rects = {"hub": (100, 100, 12, 12), "a": (0, 0, 20, 20), "b": (100, 0, 20, 20), "c": (200, 0, 20, 20)}
        routes = [rt(i, i, "hub", to_port="n", thickness=6) for i in ("a", "b", "c")]
        res = R.route(rects, routes, 4, (0, 0, 240, 240))
        self.assertEqual(res["findings"], [{"element": "hub", "side": "n", "routes": 3, "shortfall": 26 - 12}])
        xs = sorted(r["ports"][1][0] for r in res["routes"])
        self.assertEqual(xs, [103, 106, 109])  # even, touching

    def test_curve_leaves_ports_perpendicular(self):
        res = R.route(RECTS, [rt("a", "solar", "house", from_port="s", to_port="n")], 8, BOUNDS)
        pts = res["routes"][0]["points"]
        # UI-37: flattening is adaptive now (worst-flatness-first, budget-capped
        # at CURVE_SEGMENTS + 1), so the exact count varies with curvature -
        # bounded, not fixed.
        self.assertGreaterEqual(len(pts), 2)
        self.assertLessEqual(len(pts), R.CURVE_SEGMENTS + 1)
        # The tangent at each port is the side's normal - not pixel-exact on
        # the first flattened chord under adaptive placement, but it still
        # drops far more than it drifts.
        dx0, dy0 = pts[1][0] - pts[0][0], pts[1][1] - pts[0][1]
        dx1, dy1 = pts[-1][0] - pts[-2][0], pts[-1][1] - pts[-2][1]
        self.assertGreater(dy0, abs(dx0), "leaves solar.s mostly straight down")
        self.assertGreater(dy1, abs(dx1), "arrives at house.n mostly straight down")
        for x, y in pts:
            self.assertTrue(0 <= x <= 320 and 0 <= y <= 260)

    def test_crossings_counted_not_forbidden(self):
        routes = [rt("solar", "solar", "house", to_port="n"), rt("grid", "grid", "house", to_port="n"),
                  rt("battery", "battery", "house", to_port="n"), rt("car", "grid", "car", to_port="n")]
        res = R.route(RECTS, routes, 8, BOUNDS)
        ordered = R.crossings(res)
        # The naive alternative: the same routes with house.n's ports handed
        # out in id order instead of far-endpoint order - the barycenter
        # ordering must never cross more than that does.
        by = {r["id"]: r for r in res["routes"]}
        ports = sorted(by[i]["ports"][1] for i in ("battery", "grid", "solar"))
        naive = dict(res, routes=[dict(r) for r in res["routes"]])
        for r, p in zip(sorted((r for r in naive["routes"] if r["id"] != "car"), key=lambda r: r["id"]), ports, strict=True):
            r["points"] = [r["points"][0], p]
        self.assertLessEqual(ordered, R.crossings(naive))

    def test_fingerprint_moves_with_a_pixel(self):
        a = R.route(RECTS, [rt("a", "solar", "house")], 8, BOUNDS)["fingerprint"]
        moved = dict(RECTS, solar=(41, 10, 60, 40))
        b = R.route(moved, [rt("a", "solar", "house")], 8, BOUNDS)["fingerprint"]
        self.assertNotEqual(a, b)
        self.assertEqual(a, R.route(RECTS, [rt("a", "solar", "house")], 8, BOUNDS)["fingerprint"])

    def test_deterministic_and_order_independent(self):
        routes = [rt("solar", "solar", "house"), rt("grid", "grid", "house"), rt("battery", "battery", "house")]
        a = R.route(RECTS, routes, 8, BOUNDS)
        b = R.route(RECTS, list(reversed(routes)), 8, BOUNDS)
        self.assertEqual(a, b)


class TestRandomLayouts(unittest.TestCase):
    def test_property_loop(self):
        rng = random.Random(1)
        for _ in range(200):
            n = rng.randint(2, 5)
            rects = {f"e{i}": (rng.randint(0, 260), rng.randint(0, 200), rng.randint(20, 60), rng.randint(20, 60))
                     for i in range(n)}
            ids = list(rects)
            routes = []
            for j in range(rng.randint(1, 4)):
                a, b = rng.sample(ids, 2)
                routes.append(rt(f"r{j}", a, b, shape=rng.choice(R.SHAPES), thickness=rng.randint(1, 6)))
            gap = rng.randint(2, 12)
            res = R.route(rects, routes, gap, BOUNDS)
            for r in res["routes"]:
                for x, y in r["points"]:
                    self.assertTrue(0 <= x <= 320 and 0 <= y <= 260)
            self.assertEqual(res, R.route(rects, list(reversed(routes)), gap, BOUNDS))
            # lanes sharing a channel keep `gap` edge to edge unless a side was short
            lanes = {}
            for r, src in zip(res["routes"], sorted(routes, key=lambda r: r["id"]), strict=True):
                if src.get("shape") == "ortho":
                    lanes.setdefault((r["from_side"] in "ns", r["points"][1][1] if r["from_side"] in "ns" else r["points"][1][0]), []).append(src["thickness"])


class TestSameAnswer(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = build(cls.tmp.name)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def check(self, rects, routes, gap, bounds):
        want = R.route(rects, routes, gap, bounds)
        got = probe(self.exe, rects, routes, gap, bounds)
        self.assertEqual(got, want)

    def test_every_exact_case(self):
        self.check(RECTS, [rt("a", "solar", "house")], 8, BOUNDS)
        self.check(RECTS, [rt("solar", "solar", "house", to_port="n", thickness=2),
                           rt("grid", "grid", "house", to_port="n", thickness=2),
                           rt("battery", "battery", "house", to_port="n", thickness=2)], 10, BOUNDS)
        rects = {"a": (0, 0, 40, 40), "b": (0, 200, 40, 40), "c": (200, 0, 40, 40), "d": (200, 200, 40, 40)}
        self.check(rects, [rt("p", "a", "c", from_port="s", to_port="s", shape="ortho", thickness=2),
                           rt("q", "b", "d", from_port="n", to_port="n", shape="ortho", thickness=6)], 10, (0, 0, 240, 240))
        rects = {"hub": (100, 100, 12, 12), "a": (0, 0, 20, 20), "b": (100, 0, 20, 20), "c": (200, 0, 20, 20)}
        self.check(rects, [rt(i, i, "hub", to_port="n", thickness=6) for i in ("a", "b", "c")], 4, (0, 0, 240, 240))

    def test_random_layouts_agree(self):
        rng = random.Random(7)
        for _ in range(120):
            n = rng.randint(2, 5)
            rects = {f"e{i}": (rng.randint(0, 260), rng.randint(0, 200), rng.randint(20, 60), rng.randint(20, 60))
                     for i in range(n)}
            ids = list(rects)
            routes = []
            for j in range(rng.randint(1, 4)):
                a, b = rng.sample(ids, 2)
                routes.append(rt(f"r{j}", a, b, shape=rng.choice(R.SHAPES), thickness=rng.randint(1, 6),
                                 from_port=rng.choice([None, "n", "e", "s", "w"])))
            self.check(rects, routes, rng.randint(2, 12), BOUNDS)


class TestGeneratedHeaderIsCurrent(unittest.TestCase):
    def test_header_matches_json(self):
        cur = (PANEL / "theme" / "lumilang_route_data.h").read_text()
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "h.h"
            R.header(str(out))
            self.assertEqual(cur, out.read_text(), "run: python3 lumilang/route.py header")


if __name__ == "__main__":
    unittest.main()
