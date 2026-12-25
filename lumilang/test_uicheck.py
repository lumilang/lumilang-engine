#!/usr/bin/env python3
# @req UI-2
"""
Checks that the touch checks fail on the things they claim to fail on.

A checker nobody has tested is a checker whose green run means nothing, and
these ones have a specific way of going wrong: the failure mode is not a crash
but *silence*. A dump it cannot read, a field it does not find, a hit model
that returns the screen for every point — each of those produces a clean run
with no findings, which is indistinguishable from a screen that is fine. So
most of what is below is a fixture with a known fault and an assertion that the
fault is reported, by rule and by widget name.

The fixtures are hand-written JSON in test_trees/ rather than captured from
anything. That is the point of the split: every check here is a pure function
of a tree dump, so the fixtures can be written by hand, they run in
milliseconds on a host, and they will keep working when the dump starts coming
from the host harness instead of the emulator. Two of them are marked
`derived` — geometry worked out by hand from documents this project ships —
and they are here because a checker that finds nothing on the code it was
written for is a checker nobody trusts.

Runs on a host in milliseconds. No toolchain, no emulator, no board.
"""

import json
import re
import sys
from pathlib import Path

import uicheck

HERE = Path(__file__).absolute().parent
TREES = HERE / "test_trees"


def sig(findings, level=None):
    """Findings as comparable (level, rule, where) triples."""
    return {(f.level, f.rule, f.where) for f in findings
            if level is None or f.level == level}


def load(name):
    return uicheck.load(TREES / name)


def check(fail, name, expect_errors, note=""):
    """Every expected error is reported, and no error is reported that is not.

    Both halves matter. The first is the check doing its job; the second is
    what keeps it usable, because a check that also fails on correct screens
    gets switched off and takes the useful half with it.
    """
    found = uicheck.run(load(name))
    got = {(f.rule, f.where) for f in uicheck.errors(found)}
    want = set(expect_errors)
    for missing in sorted(want - got):
        fail(f"{name}: expected an error {missing} and got none. {note}")
    for extra in sorted(got - want):
        fail(f"{name}: reported {extra}, which the fixture does not have. "
             f"An error on a correct screen is how a required check gets "
             f"disabled. {note}")


# --------------------------------------------------------------- hit model


def _shaped(widgets, w=320, h=240):
    """A screen of a root and the given targets, for the hit-shape checks."""
    root = {"name": "scr", "type": "obj", "depth": 0, "x": 0, "y": 0, "w": w, "h": h, "clickable": True,
            "fg": "#f7efef", "bg": "#181008"}
    return uicheck.load({"panel": {"w": w, "h": h, "dpi": 167, "shape": "rect", "classes": ["regular"], "theme": "hearth-dark",
                                   "mode": "dark", "display": "colour"}, "widgets": [root] + widgets})


def _target(name, x, y, w, h, hit=None, **more):
    d = {"name": name, "type": "obj", "depth": 1, "x": x, "y": y, "w": w, "h": h, "clickable": True, "emit": f"{name}.tap", "bg": "#181008", "fg": "#f7efef"}
    if hit:
        d["hit"] = hit
    d.update(more)
    return d


def _poly(*pts):
    return {"poly": [round(v * 100) for p in pts for v in p]}


# A U in percent: two arms 20 wide and a base from 50 down, as three pieces; the notch is 60 wide.
U_ARMS = [_poly((0, 0), (20, 0), (20, 100), (0, 100)), _poly((80, 0), (100, 0), (100, 100), (80, 100))]
U = U_ARMS + [_poly((0, 50), (100, 50), (100, 100), (0, 100))]


def _errs(s):
    """(rule, where) of every error but TOUCH-14: none of these screens has a way out."""
    return {(f.rule, f.where) for f in uicheck.errors(uicheck.run(s)) if f.rule != "TOUCH-14"}


def test_hit_shapes(fail):
    """A target's shape is what it is graded and resolved by, not its bounding rectangle. @req UI-88"""
    errs = _errs
    u = _shaped([_target("u", 20, 20, 150, 150, U)])
    if errs(u):
        fail(f"a U whose base is 75 px tall passes every required check: {errs(u)}")
    w = u.widgets[1]
    if u.resolve(20 + 75, 20 + 20) is not u.widgets[0] or u.resolve(20 + 75, 20 + 120) is not w or u.resolve(20 + 5, 20 + 20) is not w:
        fail("a press in the U's notch reaches the screen and one on its arm or base reaches it")
    if w.pole(u.panel)[1] < 20 + 75:
        fail(f"the heart of a U is in its base, not its notch: {w.pole(u.panel)}")

    arms = _shaped([_target("arms", 20, 20, 150, 150, U_ARMS)])
    got = errs(arms)
    if ("TOUCH-1", "arms") not in got:
        fail(f"two arms with no base are 30 px wide discs at best, and a 150 px bounding box does not hide it: {got}")
    if errs(_shaped([_target("box", 20, 20, 150, 150)])):
        fail("the same box without a shape is a fine target")

    test_hit_neighbours(fail)
    test_press_ownership(fail)
    test_hit_reference(fail)
    test_hit_outline(fail)


def _press_tap_over_drag(fail, blind, lamp):
    over = _shaped([blind, lamp])
    found = [f for f in uicheck.run(over) if f.rule == "TOUCH-2"]
    if uicheck.errors(found) or len(found) != 1 or "handed" not in found[0].message:
        fail(f"a tap node drawn over a drag node is advice that says the drag is handed over: {[str(f) for f in found]}")
    if _errs(over):
        fail(f"a blind whose centre is under a lamp is not a misfire for the drag it was aimed with: {_errs(over)}")
    if over.resolve(110, 50) is not over.widgets[2] or over.resolve(30, 150) is not over.widgets[1]:
        fail("a press on the lamp is the lamp's, one on the blind outside it is the blind's")


def _press_drag_centre_covered(fail, blind):
    centre = _shaped([blind, _target("lamp", 70, 70, 50, 50)])
    got = [f for f in uicheck.run(centre) if f.rule == "TOUCH-2" and f.where == "blind"]
    if not got or uicheck.errors(got):
        fail(f"a drag node whose centre is under a tap node drawn over it is reachable by its drag, so advice: {[str(f) for f in got]}")


def _press_drag_over_tap(fail, blind, lamp):
    under = _shaped([lamp, blind])
    if ("TOUCH-2", "lamp") not in _errs(under) and ("TOUCH-2", "blind") not in _errs(under):
        fail("a drag node drawn over a tap node keeps every press there: an error")


def _press_two_taps(fail):
    two = _shaped([_target("a", 20, 20, 100, 60), _target("b", 100, 20, 100, 60)])
    if uicheck.errors([f for f in uicheck.run(two) if f.rule == "TOUCH-2"]) or two.resolve(108, 50) is not two.widgets[1] or two.resolve(112, 50) is not two.widgets[2]:
        fail("two overlapping taps: the press goes to the nearer centre (a at 108, b at 112), later one on a tie, and it is advice")


def test_press_ownership(fail):
    """A tap node over a drag node hands a moving press down and is advice; a drag node over a tap node is an error; the nearer centre owns a press on two taps. @req UI-57"""
    blind = _target("blind", 20, 20, 150, 150, drag=True, emit="")
    lamp = _target("lamp", 90, 30, 56, 56)
    _press_tap_over_drag(fail, blind, lamp)
    _press_drag_centre_covered(fail, blind)
    _press_drag_over_tap(fail, blind, lamp)
    _press_two_taps(fail)


def test_hit_neighbours(fail):
    """A key in a U's notch overlaps its box and not the U; two keys too close are caught by the shape's distance. @req UI-88"""
    errs = _errs
    notch = _target("key", 20 + 52, 20 + 8, 46, 46)
    inside = _shaped([_target("u", 20, 20, 150, 150, U), notch])
    got = errs(inside)
    if got:
        fail(f"a key in the U's notch overlaps its bounding box and not the U, and is 22 px from each arm and the base (2 mm is 14): {got}")
    close = _shaped([_target("u", 20, 20, 150, 150, U), _target("key", 20 + 40, 20 + 8, 70, 46)])
    got = errs(close)
    if ("TOUCH-3", "") not in got or any(r == "TOUCH-2" for r, _ in got):
        fail(f"a key 10 px from each arm is too close and does not overlap: {got}")
    onto = _shaped([_target("u", 20, 20, 150, 150, U), _target("key", 20 + 15, 20 + 8, 50, 46)])
    if not any(f.rule == "TOUCH-2" for f in uicheck.run(onto)):
        fail("a key over the U's arm overlaps it")
    corner = [_poly((0, 0), (30, 0), (0, 30))]   # the excavator's handles: big drag boxes, a grip in each corner
    drags = _shaped([_target(n, x, x, 150, 150, corner, drag=True, emit="") for n, x in (("boom", 20), ("arm", 90))])
    got = [str(f) for f in uicheck.run(drags) if f.rule in ("TOUCH-2", "TOUCH-3")]
    if got:
        fail(f"two drag nodes whose boxes overlap and whose shapes are 67 px apart neither overlap nor crowd: {got}")
    test_drag_grips(fail)


def test_drag_grips(fail):
    """The excavator's shape: pivot-centred drag boxes past the screen's edge, each pressed by a grip child that bubbles to it. @req UI-57 @req UI-88"""
    corner = [_poly((0, 0), (15, 0), (0, 15))]
    ws = []
    for n, (x, y, gx, gy) in {"boom": (-117, -170, 286, 118), "arm": (-27, -220, 351, 170), "bkt": (5, -129, 200, 243)}.items():
        ws += [_target(f"drag_{n}", x, y, 749, 750, corner, drag=True, emit=""),
               _target(f"drag_{n}_h", gx, gy, 48, 48, depth=2, emit="")]
    s = _shaped(ws, 480, 320)
    got = sorted({(f.rule, f.where) for f in uicheck.run(s) if f.where.startswith("drag_") and f.level == "error"})
    if got:
        fail(f"a drag reached through its grips: none of its shape on the glass is no clipping, no reach and no size finding: {got}")
    adv = [str(f) for f in uicheck.run(s) if f.where.endswith("_h")]
    if adv:
        fail(f"a grip with no action of its own is its drag's, not an inert or nested target: {adv}")
    if not s.widgets[2].target or s.resolve(286 + 24, 118 + 24) is not s.widgets[2]:
        fail("a grip is a drag target, and a press on it is its own")
    test_shape_clipping(fail)


def test_shape_clipping(fail):
    """TOUCH-16 on a shaped node counts the shape's area off the glass, not its box's. @req UI-88"""
    edge = _shaped([_target("e", -100, 20, 200, 100, [_poly((50, 0), (100, 0), (100, 100), (50, 100))], drag=True, emit="")])
    if any(f.rule == "TOUCH-16" for f in uicheck.run(edge)):
        fail("a shape wholly on the glass is not clipped, however far its box runs off it")
    whole = _shaped([_target("p", -50, 20, 200, 100, [_poly((0, 0), (100, 0), (100, 100), (0, 100))], drag=True, emit="")])
    part = [str(f) for f in uicheck.run(whole) if f.rule == "TOUCH-16"]
    if len(part) != 1 or "5000 px²" not in part[0]:
        fail(f"a shape clipped by the screen loses the shape's area off it: {part}")


def test_hit_reference(fail):
    """uihit.contains against a concave reference, and a circle in a wide box. @req UI-88"""
    ring = [(0, 0), (20, 0), (20, 50), (80, 50), (80, 0), (100, 0), (100, 100), (0, 100)]
    ring = [(round(x * 100), round(y * 100)) for x, y in ring]

    def inside_ring(q):
        r, ins = ring, False
        for i in range(len(r)):
            (ax, ay), (bx, by) = r[i], r[i - 1]
            if (bx - ax) * (q[1] - ay) - (by - ay) * (q[0] - ax) == 0 and min(ax, bx) <= q[0] <= max(ax, bx) and min(ay, by) <= q[1] <= max(ay, by):
                return True
            if (ay > q[1]) != (by > q[1]) and q[0] < ax + (q[1] - ay) * (bx - ax) / (by - ay):
                ins = not ins
        return ins

    seed, wrong = 5, 0
    for _ in range(1000):
        seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF
        bw, bh = 20 + (seed >> 8) % 300, 20 + (seed >> 12) % 200
        seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF
        px, py = (seed >> 8) % bw, (seed >> 14) % bh
        wrong += uihit_contains(U, bw, bh, px, py) != inside_ring(((2 * px + 1) * 5000 // bw, (2 * py + 1) * 5000 // bh))
    if wrong:
        fail(f"uihit.contains disagrees with a concave reference on {wrong} of 1000 random pixels")
    circle = [{"circle": [5000, 5000, 5000]}]
    if uihit_contains(circle, 160, 60, 20, 30) or not uihit_contains(circle, 160, 60, 80, 30):
        fail("a circle is round in a wide box: its radius is of the shorter side")
    disc = _shaped([_target("disc", 20, 20, 160, 60, circle)])
    if abs(disc.widgets[1].pole(disc.panel)[2] - 60) > 2:
        fail(f"a circle in a 160x60 box holds a 60 px disc: {disc.widgets[1].pole(disc.panel)}")


def test_hit_outline(fail):
    """A polygon target: exact outline plus the pad it states, warned (not failed) under 6 mm, graded on its real area. @req UI-88"""
    errs = _errs
    star = [50, 2, 60, 38, 98, 38, 67, 60, 79, 96, 50, 74, 21, 96, 33, 60, 2, 38, 40, 38]
    u = [0, 0, 25, 0, 25, 50, 75, 50, 75, 0, 100, 0, 100, 100, 0, 100]
    arm = [0, 0, 100, 0, 100, 100, 0, 100]

    def tgt(name, x, y, w, h, pts, pad=0):
        return _target(name, x, y, w, h, outline=[round(v * (w if i % 2 == 0 else h) / 100) for i, v in enumerate(pts)], pad=pad)

    if errs(_shaped([tgt("star", 20, 20, 150, 150, star)])):
        fail("a star polygon with a 7 mm body is a fine target")
    test_outline_warning(fail, tgt, arm)
    test_outline_neighbours(fail, tgt, u)
    test_outline_reference(fail, star)


def test_outline_warning(fail, tgt, arm):
    """A thin polygon is warned, a stated pad answers the warning. @req UI-88"""
    warn = [f for f in uicheck.run(_shaped([tgt("arm", 20, 20, 14, 100, arm)])) if f.rule == "TOUCH-1" and f.where == "arm" and "widest disc" in f.message]
    if not warn or any(f.level == "error" for f in warn) or "zone.pad" not in warn[0].message:
        fail(f"a 14 px polygon is warned and told about zone.pad, not failed: {[str(f) for f in warn]}")
    padded = _shaped([tgt("arm", 20, 20, 14, 100, arm, pad=16)])
    if any(f.rule == "TOUCH-1" and "widest disc" in f.message for f in uicheck.run(padded)):
        fail("a pad of 16 px makes the 14 px arm a 46 px disc, over the floor, and the warning goes")
    area = padded.widgets[1].area(padded.panel)
    if not (area.has(20 - 10, 60) and not area.has(20 - 20, 60)):
        fail("the area is the outline and 16 px round it")


def test_outline_neighbours(fail, tgt, u):
    """A key beside a polygon U: in the notch, over an arm, too close. @req UI-88"""
    def key(x, w):
        """The U at (20, 20), 150 px, and a 46 px tall key x px into it, w wide."""
        return _shaped([tgt("u", 20, 20, 150, 150, u), _target("key", 20 + x, 20 + 8, w, 46)])

    if _errs(key(52, 46)):
        fail("a key in a polygon U's notch overlaps its box and not the U")
    if not any(f.rule == "TOUCH-2" for f in uicheck.run(key(15, 50))):   # two taps that overlap are advice (UI-57)
        fail("a key over the polygon U's arm overlaps it")
    if ("TOUCH-3", "") not in _errs(key(40, 70)):
        fail("a key 10 px from each arm of a polygon U is too close")


def test_outline_reference(fail, star):
    """uihit.outline_contains against a float reference, the pad ring included. @req UI-88"""
    pts = [round(v * 150 / 100) for v in star]
    P = [(pts[i], pts[i + 1]) for i in range(0, len(pts), 2)]
    seed, wrong = 3, 0
    for _ in range(1000):
        seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF
        px, py = (seed >> 8) % 150, (seed >> 14) % 150
        x, y, inside, near = px + 0.5, py + 0.5, False, 1e9
        for i in range(len(P)):
            (ax, ay), (bx, by) = P[i], P[i - 1]
            if (ay > y) != (by > y) and x < ax + (y - ay) * (bx - ax) / (by - ay):
                inside = not inside
            dx, dy = bx - ax, by - ay
            t = max(0, min(1, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
            near = min(near, ((x - ax - t * dx) ** 2 + (y - ay - t * dy) ** 2) ** 0.5)
        if abs(near - 8) < 0.3:
            continue
        wrong += uicheck.uihit.outline_contains(pts, px, py, 8) != (inside or near <= 8)
    if wrong:
        fail(f"uihit.outline_contains disagrees with a float reference on {wrong} of 1000 random pixels")


def uihit_contains(hit, w, h, px, py):
    return uicheck.uihit.contains(hit, w, h, px, py)


def _overlapping_siblings(fail):
    """Two overlapping siblings: later in the dump means drawn later means on
    top. Without this case a hit model that searched children in document
    order instead of reverse passed every other test in this file, which is
    exactly the kind of hole that makes a green suite worthless."""
    overlapping = load("overlapping.json")
    if (overlapping.resolve(110, 120) or overlapping).name != "btn_b":
        fail("where two targets overlap, the later sibling is on top and takes "
             "the press; document order decides, which is rule 2's complaint "
             "about overlap in the first place")
    if (overlapping.resolve(40, 120) or overlapping).name != "btn_a":
        fail("outside the overlap the earlier sibling still takes its own "
             "presses")


def test_hit_model(fail):
    """resolve() must agree with LVGL's search: topmost clickable, and a
    subtree with nothing clickable in it does not consume the press."""
    s = load("swallowed_row.json")
    row = next(w for w in s.widgets if w.name == "row_icon_and_text")
    btn = next(w for w in s.widgets if w.name == "btn_play")
    scr = next(w for w in s.widgets if w.name == "scr")

    if s.resolve(80, 120) is not row:
        fail("a clickable child covering its clickable parent must win the "
             "press; that is the bug this whole file exists for")
    if s.resolve(276, 36) is None:
        fail("a press on a plain button must resolve to it")
    if s.resolve(200, 200) is not scr:
        fail("a press on nothing must fall through to the screen, which LVGL "
             "leaves clickable — pretending otherwise would hide the case "
             "check_hit_spread has to treat as a miss rather than a misfire")
    _overlapping_siblings(fail)

    if btn.target is not True or row.target is not False:
        fail("a widget with an emit is a target and a clickable container "
             "without one is a blocker; collapsing the two is what made the "
             "screen object itself fail every rule")


def test_geometry(fail):
    """The millimetre conversion is lumilang.c's, not an approximation of it."""
    p = uicheck.Panel({"w": 320, "h": 240, "dpi": 167})
    if p.px(6.0) != 40:
        fail(f"the 6 mm floor at 167 dpi is 40 px in lumilang.c and {p.px(6.0)} here")
    if p.px(7.0) != 46:
        fail(f"7 mm at 167 dpi is 46 px in lumilang.c and {p.px(7.0)} here; a "
             f"checker that rounds differently grades against a floor the "
             f"panel is not using")
    if uicheck.Panel({"w": 240, "h": 240, "dpi": 461}).px(7.0) != 127:
        fail("7 mm at 461 dpi is 127 px: a flat pixel floor is wrong, per "
             "TOUCH.md rule 1")
    if uicheck.Panel({"w": 320, "h": 240}).dpi != 150:
        fail("a dump that states no density must assume 150, the same default "
             "lumilang.c states, or the two disagree silently")


def test_clipping(fail):
    """A rect is what survives its ancestors, not what lv_obj_get_coords says."""
    s = load("clipped.json")
    w = next(x for x in s.widgets if x.name == "btn_in_list")
    if w.visible_rect(s.panel) != (10, 125, 120, 35):
        fail(f"a child of a container that ran out of room is clipped to it; "
             f"got {w.visible_rect(s.panel)}, and trusting the dumped rect is "
             f"how a button two thirds off the panel passes a size check")


# ------------------------------------------------------------- the fixtures


def test_fixtures(fail):
    check(fail, "pass_transport.json", [],
          "This is the fixture that guards against false failures: a correct "
          "screen must come back with nothing at all.")

    check(fail, "swallowed_row.json", [("TOUCH-2", "btn_play")],
          "A row used only to put an icon beside a label, left clickable, in "
          "front of the button — the bug that already cost this tree a "
          "debugging session in the wrong file.")

    # Two taps that overlap are well defined (the nearer centre owns the press, UI-57) and so only advice.
    check(fail, "overlapping.json", [])
    adv = [f for f in uicheck.run(load("overlapping.json")) if f.rule == "TOUCH-2"]
    if len(adv) != 1 or adv[0].level != "advice" or "nearer" not in adv[0].message:
        fail(f"overlapping.json: two overlapping taps are one advice that names the nearer-centre rule: {[str(f) for f in adv]}")

    check(fail, "tiny_and_crowded.json",
          [("TOUCH-1", n) for n in ("s1", "s2", "s3", "s4")] +
          [("TOUCH-3", n) for n in ("s1", "s2", "s3", "s4")] +
          [("TOUCH-3", "")],
          "Four 30 px sources 2 px apart: under the floor, and an 8 mm "
          "contact aimed at any of them reaches its neighbour.")

    check(fail, "tiny_but_stated.json", [],
          "The same geometry with a stated reason on every node. TOUCH.md "
          "rule 17: an exemption that is machine-visible passes where silence "
          "fails, and it is the only escape there is.")

    check(fail, "clipped.json",
          [("TOUCH-16", "btn_in_list"), ("TOUCH-16", "btn_off_bottom"),
           ("TOUCH-1", "btn_in_list"), ("TOUCH-1", "btn_off_bottom")])

    # The system gesture strips. @req UI-4
    #
    # Three cases in one fixture, and the one that is *not* reported is the
    # important one: btn_edge sits hard against the left rim and produces
    # nothing, because a strip does not consume taps. If that ever starts
    # failing, the check has been rewritten as "no target near an edge", which
    # would land on nearly every screen in this tree and be switched off within
    # a week.
    check(fail, "gesture_strips.json",
          [("TOUCH-21", "sld_wide")],
          "a slider whose ends are in the back strips loses the drag it exists "
          "for; one claiming the bottom strip keeps it (UI-57). A button on "
          "the rim is neither.")
    check(fail, "gesture_safe.json", [],
          "the same panel laid out correctly: a slider inset to the safe area, "
          "one that claimed a strip it is allowed to claim, and a button on "
          "the rim. None of these is a finding.")

    check(fail, "round_corner.json",
          [("TOUCH-13", "btn_corner"), ("TOUCH-3", "")],
          "A corner of a round display is not there, and every rectangular "
          "screenshot of it looks fine.")

    check(fail, "no_way_out.json", [],
          "Three transport buttons and nothing else. This used to be the "
          "rule 18 failure - no way back - and is now the rule 18 pass: the "
          "way out is the system's (strips, bar, edge pill), and an app that "
          "draws none is an app that drew the right number.")

    check(fail, "no_clickable_field.json",
          [("UI-2/dump", ""), ("TOUCH-14", "")],
          "Today's @@W line, unchanged. It must fail loudly for want of the "
          "fields, because the alternative is a green run that means "
          "'unreadable' and reads as 'fine'.")

    check(fail, "under_pill.json", [("TOUCH-22", "under")],
          "Edge mode: nothing is inset, and a button the document put at the "
          "bottom centre has the system's pill over its middle. This is the "
          "finding that makes running uicheck in every nav mode mean "
          "something; the button beside it is untouched and stays clean.")

    check(fail, "under_bar.json", [("TOUCH-22", "low")],
          "Buttons mode: the renderer insets every document by the bar, so "
          "the only way under it is to bleed or overflow. This one did, and "
          "a press at its centre goes to the system's home key. The bar's own "
          "keys, on the top layer, are not the app's and are not graded "
          "against it - no overlap, no spread finding between the layers.")

    check(fail, "overlay_up.json", [],
          "A document layer is up: its scrim covers two app buttons, and that "
          "is what a modal is for - blocked, said as advice, not broken. The "
          "sheet is clickable so a press on its padding does not fall through "
          "to the scrim and dismiss it, and that is not rule 2's inert "
          "container either.")


def test_exemptions(fail):
    """A note excuses; its absence does not, and neither does a flag."""
    s = load("tiny_and_crowded.json")
    if not uicheck.errors(uicheck.check_size_floor(s)):
        fail("a 30 px target on a 167 dpi panel is 4.6 mm and must fail")
    ok = load("tiny_but_stated.json")
    if uicheck.errors(uicheck.check_size_floor(ok)):
        fail("a stated reason must downgrade the floor to advice, or the "
             "guide's own exemption mechanism is not implemented")
    if not uicheck.check_size_floor(ok):
        fail("an excused node must still be reported as advice; an exemption "
             "that disappears from the output is an exemption nobody reviews")


def test_clear_square(fail):
    """TOUCH.md rule 1: a target from 6 to 7 mm keeps a 7 mm square, centred on it, clear of other targets' hit areas. @req UI-2"""
    def room(*widgets):
        return [f for f in uicheck.check_clear_square(_shaped(list(widgets))) if f.level == "error"]
    # 167 dpi: 6.5 mm is 43 px, the 7 mm square 46 px, 0.2 mm 1 px, 0.5 mm 3 px
    if room(_target("a", 20, 20, 43, 43)):
        fail("a 6.5 mm target alone keeps its square")
    near = room(_target("a", 20, 20, 43, 60), _target("b", 64, 20, 60, 60))
    if [f.where for f in near] != ["a"] or "b reaches 0.08 mm (1 px) into the 7 mm square (46 px)" not in near[0].message:
        fail(f"a 6.5 mm target 0.2 mm from its neighbour: {[(f.where, f.message) for f in near]}")
    if room(_target("l", 20, 20, 60, 60), _target("a", 83, 20, 43, 60), _target("r", 129, 20, 60, 60)):
        fail("a 6.5 mm target with 0.5 mm clear on each side keeps its square")
    if room(_target("a", 20, 20, 46, 46), _target("b", 66, 20, 46, 46)):
        fail("two 7 mm targets touching need no square")
    if uicheck.check_clear_square(_shaped([_target("a", 20, 20, 39, 60), _target("b", 60, 20, 60, 60)])):
        fail("a target under the floor is rule 1's size finding, not the square's")
    listed = {"name": "list", "type": "obj", "depth": 1, "x": 20, "y": 20, "w": 200, "h": 80, "scroll": "y"}
    if room(listed, _target("above", 20, 20, 200, 60, depth=2), _target("row", 20, 82, 200, 43, depth=2)):
        fail("a row the fold cuts keeps the square round its whole box")
    if room(listed, _target("row", 20, 75, 200, 43, depth=2), _target("save", 20, 115, 200, 60)):
        fail("a row the fold cuts is judged inside its viewport, not against a button below the list")
    if room(listed, _target("row", 20, 57, 200, 43, depth=2), _target("save", 20, 101, 200, 60)):
        fail("a row at its viewport's edge reaches no further than the viewport")
    if not room(listed, _target("above", 20, 20, 200, 36, depth=2), _target("row", 20, 57, 200, 43, depth=2)):
        fail("two rows of one list are still held to the square")
    track = _target("track", 20, 20, 250, 60, drag=True)
    if room(track, _target("key", 100, 28, 43, 43)):
        fail("a key over a drag track shares its pixels on purpose")
    ring = _target("ring", 20, 20, 43, 43, outline=[0, 0, 43, 0, 43, 43, 0, 43], pad=0)
    if [f.level for f in uicheck.check_clear_square(_shaped([ring, _target("b", 64, 20, 60, 60)]))] != ["advice"]:
        fail("a polygon's square is advice, as its size is")
    excused = uicheck.check_clear_square(_shaped([_target("a", 20, 20, 43, 60, note="a keypad on a 1.28 inch face"), _target("b", 64, 20, 60, 60)]))
    if [f.level for f in excused] != ["advice"]:
        fail(f"a note turns the square's error into advice: {[(f.level, f.message) for f in excused]}")
    if ("TOUCH-1/room", "a") not in _errs(_shaped([_target("a", 20, 20, 43, 60), _target("b", 64, 20, 60, 60)])):
        fail("uicheck.run() reports the square")


def test_engine_floor(fail):
    """The engine grows a grab area to touch.json's floor: lumilang_zone_math.h's ZONE_FLOOR_MILLI_MM is min_target_mm. @req UI-64"""
    header = (Path(__file__).absolute().parent / "engine" / "lumilang_zone_math.h").read_text()
    found = re.search(r"#define ZONE_FLOOR_MILLI_MM (\d+)", header)
    if not found or int(found.group(1)) != round(float(uicheck.TOUCH["min_target_mm"]) * 1000):
        fail(f"ZONE_FLOOR_MILLI_MM ({found and found.group(1)}) is not touch.json's min_target_mm ({uicheck.TOUCH['min_target_mm']} mm)")


def test_touch_numbers(fail):
    """The 6 mm floor, the 7 mm square, the 2 mm and the rounding slack are lumilang-tools' touch.json, the file lumilangcheck reads: changing it changes this checker. @req UI-2"""
    nine = _shaped([_target("nine", 20, 20, 59, 59)])         # 9 mm at 167 dpi
    apart = _shaped([_target("left", 20, 20, 59, 59), _target("right", 99, 20, 59, 59)])   # 3 mm between them
    def seen(screen, rule):
        return any(finding.rule == rule for finding in uicheck.run(screen))
    if seen(nine, "TOUCH-1") or seen(apart, "TOUCH-3"):
        fail("a 9 mm target 3 mm from its neighbour is inside the floors in touch.json")
    saved = dict(uicheck.TOUCH)
    try:
        uicheck.TOUCH["min_target_mm"] = 10
        uicheck.TOUCH["min_gap_mm"] = 4
        if not (seen(nine, "TOUCH-1") and seen(apart, "TOUCH-3")):
            fail("raising min_target_mm and min_gap_mm in touch.json must raise TOUCH-1 and TOUCH-3: the checker kept its own numbers")
        uicheck.TOUCH.update(saved)
        uicheck.TOUCH["round_slack_px"] = 0
        if uicheck.Panel({"w": 320, "h": 240, "dpi": 167}).px(7) != 47:
            fail("round_slack_px in touch.json must decide how 7 mm at 167 dpi (46.02 px) rounds")
    finally:
        uicheck.TOUCH.clear()
        uicheck.TOUCH.update(saved)


def test_exit_rule(fail):
    """Rule 18, inverted: the exit is the system's and an app must not draw
    one. `back` and `close` stay the app's."""
    s = load("no_way_out.json")
    if uicheck.check_exit(s, {"kind": "app"}):
        fail("an app with no exit verb is correct now: the system owns the "
             "way out, and this must not be reported")
    own = load("scrolled_exit.json")             # has a `home` button
    if not uicheck.errors(uicheck.check_exit(own, {"kind": "app"})):
        fail("an app emitting `home` draws its own home button, which is "
             "the system's to draw - rule 18 must fail it")
    if uicheck.check_exit(own, {"kind": "library"}):
        fail("a library plugin draws no screen and is not graded")
    ok = load("scrolling_list.json")             # `back`, the app's own
    if uicheck.check_exit(ok, {"kind": "app"}):
        fail("`back` moves within the app and stays allowed")
    # The system's own bar emits `sys.home` from the top layer, and grading
    # that as the app's would fail every screen in buttons mode.
    dump = json.loads((TREES / "scrolled_exit.json").read_text())
    for w in dump["widgets"]:
        if w["name"] == "home":
            w["layer"] = "top"
    dump["widgets"].append({"name": "sys_nav", "type": "obj", "depth": 0, "x": 0,
                            "y": 200, "w": 320, "h": 40, "layer": "top",
                            "clickable": False, "emit": ""})
    dump["widgets"].append({"name": "nav_home", "type": "button", "depth": 1,
                            "x": 100, "y": 200, "w": 60, "h": 40, "layer": "top",
                            "clickable": True, "emit": "sys.home"})
    for w in dump["widgets"]:
        if w["name"] == "home":
            w["emit"] = "back"
    if uicheck.check_exit(uicheck.load(dump), {"kind": "app"}):
        fail("the system bar's own `sys.home` on the top layer is not the "
             "app's button and must not be reported")


def test_swipe_claims(fail):
    """UI-53: a claimed swipe is advice naming the way out; `down` and a
    system verb are errors; a dump claiming nothing says nothing."""
    dump = json.loads((TREES / "no_way_out.json").read_text())
    if uicheck.check_swipes(uicheck.load(dump)):
        fail("a dump claiming no swipe must produce no swipe finding")
    dump.setdefault("panel", {})["swipe"] = {"left": "page.next", "up": "drawer"}
    f = uicheck.check_swipes(uicheck.load(dump))
    if uicheck.errors(f) or len(f) != 2:
        fail(f"two claimed swipes are two advice lines, got {[str(x) for x in f]}")
    dump["panel"]["swipe"] = {"down": "x", "right": "app.home"}
    rules = sorted(x.rule for x in uicheck.errors(uicheck.check_swipes(uicheck.load(dump))))
    if rules != ["TOUCH-18", "TOUCH-21"]:
        fail(f"`down` and a `home` swipe verb must both be errors, got {rules}")


def test_scroll_state(fail):
    """The scroll state a firmware dump adds to a scrolling node, and its absence in a dump that predates it."""
    lst = next(w for w in load("scrolling_list.json").widgets if w.name == "list")
    got = (lst.scroll_y, lst.scroll_y_max, lst.settled, lst.scroll_x)
    if got != (0, 192, True, None):
        fail(f"scroll_y, scroll_y_max and settled must reach the Widget, an axis it does not scroll stays None: {got}")
    old = next(w for w in load("scroll_no_hint.json").widgets if w.scroll)
    if (old.scroll_y, old.scroll_y_max, old.settled) != (None, None, None):
        fail("a dump without scroll state must read as None, not 0: 0 is scrolled to the start")


def test_scrolling(fail):
    """A view that scrolls, and the three things that makes different."""
    check(fail, "scrolling_list.json", [],
          "A correct scrolling view: a bar, a row straddling the fold, two "
          "rows past it. If this reports an error, every scrolling document "
          "in the fleet reports one and the check comes straight back out.")
    check(fail, "scroll_no_hint.json", [("TOUCH-20", "list")],
          "The same list with no scrollbar and no row peeking: nothing on the "
          "glass says the content continues.")
    check(fail, "scrolled_exit.json", [("TOUCH-18", "home")],
          "An app's own home button, one drag below the fold. It used to fail "
          "for being below the fold; it fails now for existing at all, since "
          "the way out is the system's and is never below anything.")

    s = load("scrolling_list.json")
    folded = [w.name for w in s.targets if s.folded(w)]
    if folded != ["row4", "row5"]:
        fail(f"below the fold should be row4 and row5, got {folded}")
    if uicheck.errors(uicheck.check_onscreen(s)):
        fail("a row below a fold is not clipped: clipped means the panel will "
             "never show it, and this one is a drag away. Reporting both is "
             "how the distinction stops meaning anything")
    if uicheck.errors(uicheck.check_size_floor(s)):
        fail("a row straddling the fold must be graded at the size a drag "
             "brings into view, not at the sliver currently showing — "
             "otherwise a correct list fails the floor for being scrolled")
    if not uicheck.check_below_fold(s):
        fail("nine rows in a five-row viewport and nothing said about it: "
             "the third state has to be reported, or it is not a state")

    # The same geometry with the scrolling taken away. Every one of those rows
    # is then genuinely unreachable, and the verdict must flip back — which is
    # what proves the dump's `scroll` field is what separates the two and not
    # something the checker inferred.
    dump = json.loads((TREES / "scrolling_list.json").read_text())
    for w in dump["widgets"]:
        w["scroll"] = ""
    pinned = uicheck.load(dump)
    if not uicheck.errors(uicheck.check_onscreen(pinned)):
        fail("with nothing scrolling, rows past the bottom of their container "
             "are clipped and must be reported as such")

    # lumilang.c leaves a scroller clickable so a drag on its content scrolls it (UI-5); rule 2 passes that one alone.
    sc = load("scrolling_list.json")
    lst = next(w for w in sc.widgets if w.name == "list")
    lst.clickable = True
    if uicheck.check_inert_clickable(sc):
        fail("a clickable scroller takes the press a drag on its content "
             "scrolls with; rule 2 must not report it")
    lst.scroll = ""
    if not uicheck.check_inert_clickable(sc):
        fail("the same container clickable and not scrolling is rule 2's "
             "inert container and must still be reported")


def test_millimetres_agree(fail):
    """The checker converts millimetres the way lumilang.c does — on purpose.

    TOUCH.md rule 1 carries the table, lumilang.c's mm_to_px produces it, and
    this asserts the checker's Panel.px against the same figures. They used to
    agree by both rounding to nearest, which made them agree on 45 px for a
    7 mm floor at 165 dpi — 6.93 mm, under the floor, reported as meeting it.
    Two implementations of one rule agreeing on a wrong answer is the failure
    mode this file exists for.
    """
    table = [(167, 46), (165, 46), (133, 37), (188, 52), (326, 90), (461, 127), (150, 42)]
    for dpi, want in table:
        got = uicheck.Panel({"w": 320, "h": 240, "dpi": dpi}).px(7.0)
        if got != want:
            fail(f"7 mm at {dpi} dpi should be {want} px, got {got}: the "
                 f"checker and lumilang.c must convert identically or the guide "
                 f"means two different things")
        if uicheck.Panel({"w": 320, "h": 240, "dpi": dpi}).mm(got) < 6.99:
            fail(f"{got} px at {dpi} dpi is under 7 mm: a floor that rounds "
                 f"down is not a floor")


def test_derived_documents(fail):
    """The two documents this project ships, at bench size.

    Marked derived because the pixels are arithmetic from the document's own
    flow rather than a capture — no host renderer exists yet to dump the real
    thing. The ids and the emits are exact, read straight off the documents, so
    the findings that do not depend on geometry stand on their own: the
    calculator has a way out and the Sonos remote does not.
    """
    calc = load("derived_calculator_320x240.json")
    if uicheck.check_exit(calc, {"kind": "app"}):
        fail("the calculator draws no exit of its own - calc_home went with "
             "rule 18's inversion - and must pass")
    if not uicheck.errors(uicheck.check_onscreen(calc)):
        fail("five rows at a 7 mm minimum plus padding come to 246 px on a "
             "240 px panel: the bottom key row cannot fit and the check must "
             "say so")

    sonos = load("derived_sonos_320x240.json")
    if uicheck.check_exit(sonos, {"kind": "app"}):
        fail("sonos.lumi.json contains no exit verb, which is what rule 18 "
             "asks of it now; this needs no layout and must not depend on "
             "the derived geometry")
    vol = next(w for w in sonos.widgets if w.name == "sonos_vol")
    if not vol.target:
        fail("a slider emits on change rather than on tap and is still a "
             "touch target; missing that hides every thin slider there is")


def _contrast_screen(fg, bg, h=20, note="", font="body", bg2=None):
    """One label and one button on a stated ground, for the contrast checks.

    Built here rather than kept as a fixture file because the fault being
    tested is one field: a fixture would hide that behind a diff of two whole
    trees. `bg2` gives the ground a far stop. @req UI-11 @req UI-40
    """
    return uicheck.load({
        "panel": {"w": 240, "h": 320, "dpi": 167, "shape": "rect",
                  "classes": ["compact"], "theme": "hearth-dark",
                  "mode": "dark", "display": "colour", "seed": "#c9743a"},
        "widgets": [
            {"name": "root", "type": "obj", "depth": 0, "x": 0, "y": 0,
             "w": 240, "h": 320, "clickable": False, "emit": "",
             "fg": "#f7efef", "bg": bg},
            {"name": "hit", "type": "button", "depth": 1, "x": 20, "y": 20,
             "w": 200, "h": 60, "clickable": True, "emit": "home",
             "text": "Living room", "fg": fg, "bg": bg, "note": note,
             "font": font},
            {"name": "line", "type": "label", "depth": 1, "x": 20, "y": 120,
             "w": 200, "h": h, "clickable": False, "emit": "",
             "text": "Living room", "fg": fg, "bg": bg, "note": note,
             "font": font, "bg2": bg2 or bg},
        ]})


def _night_screen(text_colour, ground_colour, font="label"):
    """One label on a stated ground in hearth-night, for the contrast checks."""
    return uicheck.load({
        "panel": {"w": 240, "h": 320, "dpi": 167, "shape": "rect",
                  "classes": [], "theme": "hearth-night", "mode": "night",
                  "display": "colour", "seed": "#c9743a"},
        "widgets": [
            {"name": "root", "type": "obj", "depth": 0, "x": 0, "y": 0,
             "w": 240, "h": 320, "clickable": True, "emit": "home"},
            {"name": "line", "type": "label", "depth": 1, "x": 0, "y": 0,
             "w": 100, "h": 18, "clickable": False, "emit": "",
             "text": "no time source", "fg": text_colour, "bg": ground_colour, "font": font},
        ]})


def _contrast_pairs(fail):
    """A readable pair passes, a pair the theme does not offer fails, a stated
    reason demotes the failure, and the display role has its own floor."""
    good = uicheck.check_contrast(_contrast_screen("#f7efef", "#181008"))
    if good:
        fail(f"fg on bg is Lc 98 in hearth-dark and must pass; got {good}")

    bad = uicheck.check_contrast(_contrast_screen("#5a4942", "#181008"))
    if not any(finding.where == "line" and finding.level == "error" for finding in bad):
        fail("outline on bg is Lc 12 - a hairline colour used as body text - "
             "and check_contrast must call it an error")

    # Rule 17's exemption: a stated reason demotes it, exactly as everywhere
    # else in this file. A colour check with no escape hatch is a colour check
    # somebody deletes.
    excused = uicheck.check_contrast(_contrast_screen("#5a4942", "#181008", note="decorative watermark"))
    if any(finding.level == "error" for finding in excused):
        fail("a node carrying a note must be advice, not an error")

    # The same pair, at display size. APCA's floor moves with the text, and a
    # checker that graded a 62 px numeral by the body floor would be wrong in
    # the direction that makes people stop reading it.
    big = uicheck.check_contrast(_contrast_screen("#ceb2a5", "#181008", h=80, font="display"))
    if any(finding.level == "error" for finding in big):
        fail("muted in the display role is Lc 63, over that role's floor of 45")
    small = uicheck.check_contrast(_contrast_screen("#8c7d6b", "#181008", h=18, font="body"))
    if not any(finding.where == "line" for finding in small):
        fail("night's muted on dark's bg is Lc 43 as body text and must fail")


def _contrast_night(fail):
    """A token whose job is text is graded by the model's own floor for the
    pair, which moves with the mode. hearth-night's muted on its bg is Lc
    34 and the night table asks 30 of it, so it passes at night and would
    not in daylight - which is the point of the table being per mode."""
    if uicheck.check_contrast(_night_screen("#8c7d6b", "#080400")):
        fail("muted on bg at night is Lc 34 and hearth-night asks 30 of it")
    marks = uicheck.check_contrast(_night_screen("#ce966b", "#100c00", font="title"))
    if not any(finding.level == "error" for finding in marks):
        fail("accent is a mark, not text: used as a title it is Lc 52 against "
             "the title role's floor of 60 and must be reported")


def _contrast_accent_roles(fail):
    """The same pair in the title role passes, and that is the whole reason the
    role is in the dump: the box height cannot tell 17 px from 22 px."""
    accent_title = uicheck.check_contrast(_contrast_screen("#ffa66b", "#211c18", h=26, font="title"))
    if any(finding.level == "error" for finding in accent_title):
        fail("accent on surface-1 is Lc 64, which passes the title floor of 60")
    accent_body = uicheck.check_contrast(_contrast_screen("#ffa66b", "#211c18", h=26, font="body"))
    if not any(finding.where == "line" for finding in accent_body):
        fail("the same Lc 64 pair as *body* text is under 75 and must fail")

    old = uicheck.load(TREES / "derived_calculator_320x240.json")
    if uicheck.check_contrast(old):
        fail("a dump with no fg/bg must produce no contrast findings")
    if uicheck.check_theme(old):
        fail("a dump with no theme must produce no theme findings")


def test_contrast(fail):
    """The colour half of "can this screen be used".

    Built here rather than kept as a fixture file because the fault being
    tested is one field: the same screen, once with a readable pair of tokens
    and once with a pair the theme does not offer. A fixture would have hidden
    that behind a diff of two whole trees. @req UI-11
    """
    _contrast_pairs(fail)
    _contrast_night(fail)
    _contrast_accent_roles(fail)


def test_theme_grading(fail):
    """The theme itself, graded from the dump that names it. @req UI-11"""
    def panel(**kw):
        d = {"w": 240, "h": 320, "dpi": 167, "shape": "rect", "classes": [],
             "theme": "hearth-dark", "mode": "dark", "display": "colour",
             "seed": "#c9743a"}
        d.update(kw)
        return uicheck.load({"panel": d, "widgets": [
            {"name": "root", "type": "obj", "depth": 0, "x": 0, "y": 0,
             "w": 240, "h": 320, "clickable": True, "emit": "home"}]})

    for mode in ("dark", "light", "night"):
        found = uicheck.check_theme(panel(theme=f"hearth-{mode}", mode=mode))
        if found:
            fail(f"hearth-{mode} passes every floor in theme.py check and "
                 f"must pass here too; got {[str(f) for f in found]}")

    for disp in ("grey", "mono", "palette"):
        m = "light" if disp == "palette" else "dark"
        found = uicheck.check_theme(panel(theme=f"hearth-{m}-{disp}",
                                          mode=m, display=disp))
        if found:
            fail(f"hearth-{m}-{disp} must pass; got {[str(f) for f in found]}")

    unknown = uicheck.check_theme(panel(theme="something-dark"))
    if not unknown or any(f.level == "error" for f in unknown):
        fail("a theme this checker has no derivation for is advice, not an "
             "error and not silence")



# ------------------------------------------------------------ lazy lists


def test_virtualised(fail):
    """A container that builds what its viewport shows. @req UI-15

    The regression this capability would introduce if nobody answered for it:
    a dump that carries only the realised nodes describes a *window*, so the
    per-item rules would be checked for the three rows on the glass and not
    for the forty in the state. The answer is template plus extremes, and
    these are the assertions that it is actually what happens.
    """
    # The correct pair, at both ends of the travel. If either of these reports
    # an error then every virtualised document in the fleet reports one and the
    # checks come straight back out - which is how the useful half goes too.
    check(fail, "virt_rooms_top.json", [],
          "A correctly inset list at offset 0: three rows realised, one "
          "prefetched below the fold, forty in the state.")
    check(fail, "virt_rooms_end.json", [],
          "The same list scrolled to the end. The last row is flush with the "
          "bottom of the container and 2 mm clear of the bar's first button.")

    top, end = load("virt_rooms_top.json"), load("virt_rooms_end.json")
    _virtualised_counts(fail, top)
    _virtualised_window(fail, top, end)
    _last_row_only_at_the_end(fail, top, end)


def _virtualised_counts(fail, top):
    """The dump says how many items the list has and realises no more than a window."""
    box = next(widget for widget in top.widgets if widget.name == "rooms")
    if box.items != 40:
        fail("the dump must say how many items the list has, or a reader "
             "cannot tell a short list from a long one scrolled to the top")
    if box.real_n > box.view_n + 2 * box.margin:
        fail("more items realised than the viewport plus its margin")


def _virtualised_window(fail, top, end):
    """The number the whole issue is about: widgets proportional to the
    viewport, not to N. Forty items, four realised, at both ends."""
    for screen, name in ((top, "top"), (end, "end")):
        rooms = next(widget for widget in screen.widgets if widget.name == "rooms")
        built = len([widget for widget in screen.widgets
                     if widget.item_root is widget and widget.parent is rooms])
        if built != rooms.real_n:
            fail(f"{name}: {built} realised item roots for a window of "
                 f"{rooms.real_n}")
        if rooms.real_n >= rooms.items:
            fail(f"{name}: {rooms.real_n} of {rooms.items} items realised — that is "
                 f"not virtualisation, it is a list with a scrollbar")


def _last_row_only_at_the_end(fail, top, end):
    """`room_39` is the row a person scrolling to the end stops on, and it does
    not exist in the offset-0 dump. That is the entire argument for grading
    the end, stated as an assertion rather than as a paragraph."""
    if any(widget.name == "room_39" for widget in top.widgets):
        fail("room_39 is realised at offset 0: the fixture is not virtualised")
    if not any(widget.name == "room_39" for widget in end.widgets):
        fail("room_39 must be realised at the end of the travel")


def test_template_is_graded_once(fail):
    """A per-item rule is answered against the template, not once per copy."""
    s = load("virt_small_template.json")
    found = uicheck.run(s)
    floors = [f for f in uicheck.errors(found) if f.rule == "TOUCH-1"]
    if [f.where for f in floors] != ["rooms/room"]:
        fail(f"a 30 px row is one finding against the item template, not one "
             f"per realised copy of it; got {[f.where for f in floors]}")
    if uicheck.errors(uicheck.check_size_floor(s)):
        fail("the realised copies must not be graded against the floor as "
             "well: grading forty copies of one template establishes the same "
             "thing forty times, and there are not forty copies to grade")

    # ...and the template pass is not a way of grading nothing. Take the
    # template block away and the finding must disappear, which is what proves
    # it came from the template rather than from a realised row.
    dump = json.loads((TREES / "virt_small_template.json").read_text())
    dump.pop("templates")
    if [f for f in uicheck.errors(uicheck.run(uicheck.load(dump)))
            if f.rule == "TOUCH-1"]:
        fail("the floor finding survived the template being removed, so it "
             "was not the template that produced it")

    # A pinned screen must be graded exactly as it was before any of this
    # existed: no template, no virt, every per-item rule on every widget.
    if not uicheck.errors(uicheck.check_size_floor(load("tiny_and_crowded.json"))):
        fail("the per-item skip must apply only inside a virtualised "
             "container; a pinned screen still grades every target")


def test_virtualised_dump_is_about_the_list(fail):
    """The dump has to say enough that the window is not mistaken for it."""
    check(fail, "virt_no_template.json", [("UI-15/dump", "rooms")],
          "Virtualised and carrying no item template: the per-item rules have "
          "nothing to grade and nobody is told.")

    dump = json.loads((TREES / "virt_rooms_top.json").read_text())

    for field, rule in (("items", "UI-15/dump"), ("offset", "UI-15/det")):
        d = json.loads(json.dumps(dump))
        b = next(w for w in d["widgets"] if w["name"] == "rooms")
        b.pop(field)
        got = {f.rule for f in uicheck.check_virtualised(uicheck.load(d))}
        if rule not in got:
            fail(f"a virtualised container with no `{field}` must be "
                 f"reported: got {sorted(got)}")

    # Realisation proportional to N is the thing this capability exists to
    # stop, so a producer that does it has to fail rather than be slow.
    d = json.loads(json.dumps(dump))
    b = next(w for w in d["widgets"] if w["name"] == "rooms")
    b["real_n"] = 40
    if not [f for f in uicheck.check_virtualised(uicheck.load(d))
            if f.rule == "UI-15/window"]:
        fail("forty items realised for a three-item viewport must be reported")


def test_empty_list_is_not_a_silent_producer(fail):
    """An empty virtualised list is a screen, not a defective dump.

    The panel's own network picker boots into it: `wifi_list` is an `each`
    over the scan results and the first scan has not answered yet, so the
    array is empty. `items: 0`, no `@@TEMPLATE` block, and both are the only
    honest things the producer can emit - `item` in a template block is always
    0, and a list with no items has no item 0 to bind one from.

    Reading "no `items` field" and "`items: 0`" as one value is what failed
    that screen at all five geometries with the complaint that it did not say
    how many items it had, which it did. So the rule tests for the field.
    The half that has to keep biting is right below it: a producer that omits
    the field entirely is still a fault, and so is a list that has items and
    no template.  @req UI-15
    """
    check(fail, "virt_empty.json", [],
          "An empty list: `items: 0`, no template, nothing realised. Every "
          "part of that is correct and none of it may be an error.")

    dump = json.loads((TREES / "virt_empty.json").read_text())

    # Absent is still absent. Same fixture, one field removed.
    d = json.loads(json.dumps(dump))
    next(w for w in d["widgets"] if w["name"] == "rooms").pop("items")
    if not [f for f in uicheck.check_virtualised(uicheck.load(d))
            if f.rule == "UI-15/dump"]:
        fail("a virtualised container with no `items` field must still be "
             "reported: zero is an answer, silence is not")

    # And a list that has items still owes a template.
    d = json.loads(json.dumps(dump))
    next(w for w in d["widgets"] if w["name"] == "rooms")["items"] = 40
    if not [f for f in uicheck.check_virtualised(uicheck.load(d))
            if f.rule == "UI-15/dump"]:
        fail("forty items and no template must still be reported: the "
             "exemption is for an empty list, not for a missing template")


def test_identity_does_not_travel(fail):
    """A recycled object is reset to the template before it is rebound."""
    s = load("virt_identity_leak.json")
    found = [f for f in uicheck.errors(uicheck.run(s))
             if f.rule == "UI-15/identity"]
    where = sorted(f.where for f in found)
    if where != ["room_3", "rooms"]:
        fail(f"a row prefetched ahead of the viewport that still reads "
             f"pressed, and two rows focused at once, are both findings; "
             f"got {where}")
    if not uicheck.errors(uicheck.run(load("virt_rooms_top.json"))) == []:
        fail("the same list with no state left on it must be clean")


def test_extremes(fail):
    """Three cheap checks, and the refusal to accept fewer."""
    top = load("virt_rooms_top.json")
    end = load("virt_rooms_end.json")
    if uicheck.errors(uicheck.run_extremes([top, end])):
        fail("a correct list graded at both ends must be clean")

    one = uicheck.run_extremes([top, load("virt_rooms_top.json")])
    if not [f for f in uicheck.errors(one) if f.rule == "UI-15/extremes"]:
        fail("grading one end twice is grading a window, and has to say so — "
             "otherwise a green run means the top of the list is fine")

    # The end is where the fault is, and it names a row the other dump does
    # not contain. Both ends, one command, and the two rows it can name.
    bad = uicheck.run_extremes([load("virt_under_bar_top.json"),
                                load("virt_under_bar_end.json")])
    named = {f.where for f in uicheck.errors(bad) if f.rule == "TOUCH-22"}
    if named != {"room_3", "room_39"}:
        fail(f"a list running under the system bar is a finding at each end, "
             f"naming the row that is under it there; got {named}")

    # The template is laid out at its own origin, so it is byte-identical at
    # every offset. A producer that dumped whatever was at hand instead is
    # caught here and nowhere else.
    d = json.loads((TREES / "virt_rooms_end.json").read_text())
    d["templates"][0]["widgets"][0]["h"] = 30
    drift = uicheck.run_extremes([top, uicheck.load(d)])
    if not [f for f in uicheck.errors(drift) if f.rule == "UI-15/det"]:
        fail("a template that changes with the scroll offset is not a "
             "template, and the two dumps are the only thing that can see it")


def test_paged_is_the_same_mechanism(fail):
    """A viewport that jumps rather than slides, and the same rule. @req UI-15

    The realisation rule is about what the viewport shows, not about how the
    viewport moves — so a paged container realises the current page and
    nothing else, for the same reason and with the same benefit. If this
    needed a second code path then the first one was built as a scroll
    feature and pagination was bolted onto it, which is the wrong artifact.
    """
    check(fail, "virt_page_remote.json", [],
          "Twenty-seven keys, nine on a page, one page realised.")
    s = load("virt_page_remote.json")
    box = next(w for w in s.widgets if w.name == "keys")
    if box.virt != "page":
        fail("a paged collection says so in the same field a scrolling one "
             "uses, or the two are separate mechanisms")
    if box.items != 27 or box.real_n != 9:
        fail(f"nine of twenty-seven keys realised; got {box.real_n} of "
             f"{box.items}")
    if box.margin != 0:
        fail("a page turn is a full refresh the panel is already paying for; "
             "there is no frame to protect and no reason to prefetch")
    built = len([w for w in s.widgets if w.item_root is w and w.parent is box])
    if built != 9:
        fail(f"{built} keys built for a nine-key page")


def test_margin_is_one_number(fail):
    """The prefetch margin is a named constant in one place. @req UI-15"""
    schema = json.loads((HERE.parent / "lumilang-tools/packages/lumilangcheck" / "lumilang.schema.json").read_text())
    # `each` is declared identically on every node_* branch that carries it
    # (box/row/col/button); node_box is as good a source as any of them.
    each = schema["$defs"]["node_box"]["properties"]["each"]["properties"]
    if each["overscan"]["default"] != uicheck.LAZY_MARGIN_ROWS:
        fail(f"the schema's default margin "
             f"({each['margin']['default']}) and uicheck's "
             f"LAZY_MARGIN_ROWS ({uicheck.LAZY_MARGIN_ROWS}) are two copies "
             f"of one measurement and they disagree")


def test_contrast_gradient(fail):
    """Text on a ground that varies, graded against the worst of it.

    Split from test_contrast because the fault is a different one: there the
    question is which floor applies to a pair, here it is which pair is even
    being looked at. @req UI-40
    """
    # A ground that varies, graded at the end that grades worst. The document
    # this models is a label on a `background-color`/`gradient-to` ramp: reading only `background-color` sees Lc
    # 98 and passes it, while the far end of the same node's own extent is Lc
    # 34 and unreadable. @req UI-40
    ramp = uicheck.check_contrast(_contrast_screen("#f7efef", "#181008", bg2="#ceb2a5"))
    if not any(f.where == "line" and f.level == "error" for f in ramp):
        fail("text over a ramp must be graded at its worst end: #f7efef is "
             "Lc 98 on #181008 and Lc 34 on #ceb2a5, and only the second is "
             "the one a reader meets")
    if not any("#ceb2a5" in f.message for f in ramp):
        fail("the finding must name the end of the ramp it graded, not just "
             "the one the dump happens to list first")
    # ... and the same ramp is silent when nothing is wrong with either end.
    if uicheck.check_contrast(_contrast_screen("#f7efef", "#181008", bg2="#211c18")):
        fail("a ramp whose every point is readable must produce no finding")

    # The case grading the two ends cannot catch by looking at either of them.
    # #a0a0a0 is Lc 51 against black and Lc 51 against white, so BOTH ends
    # clear the display role's floor of 45 - and a ramp between them passes
    # through the text's own luminance, where the contrast is nothing at all.
    # This is the failure the whole extension exists for: a checker that took
    # the worse endpoint and stopped would call this screen readable. @req UI-40
    cross = uicheck.check_contrast(
        _contrast_screen("#a0a0a0", "#000000", bg2="#ffffff", h=80, font="display"))
    if not any(f.where == "line" and f.level == "error" for f in cross):
        fail("a ramp that crosses the text's own luminance must be an error "
             "even though both of its ends grade Lc 51, over the floor of 45")
    if not any("invisible" in f.message for f in cross):
        fail("the crossing finding must say the text goes invisible somewhere "
             "along the ramp, not quote a number from one end of it")


def main():
    bad = []

    def fail(msg):
        bad.append(msg)

    for t in (test_hit_model, test_hit_shapes, test_geometry, test_clipping, test_fixtures,
              test_exemptions, test_exit_rule, test_touch_numbers, test_clear_square, test_engine_floor, test_swipe_claims,
              test_scrolling,
              test_scroll_state,
              test_millimetres_agree, test_derived_documents,
              test_contrast, test_contrast_gradient, test_theme_grading,
              test_virtualised, test_template_is_graded_once,
              test_virtualised_dump_is_about_the_list,
              test_empty_list_is_not_a_silent_producer,
              test_identity_does_not_travel, test_extremes,
              test_paged_is_the_same_mechanism, test_margin_is_one_number):
        t(fail)

    n = len(list(TREES.glob("*.json")))
    print(f"uicheck: {n} tree fixtures, "
          f"{len(uicheck.REQUIRED)} required check(s) + "
          f"{len(uicheck.REQUIRED_APP)} app check(s) + "
          f"{len(uicheck.OPTIONAL)} optional")
    for msg in bad:
        print("\nFAIL " + msg)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
