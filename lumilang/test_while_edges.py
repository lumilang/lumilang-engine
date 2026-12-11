#!/usr/bin/env python3
# @req UI-66
"""A node's `while` looks at their edges: lists, native controls, drops, keys, clock wrap and cost.

    python3 lumilang/test_while_edges.py [--keep DIR] [--print] [--san]

The #1167 review's cases, each drawn by render_harness and read back off
pixels, beside lumilang/test_while.py's frame-by-frame semantics: an `each`
item's looks, and across a rebuild; a native button's pressed look over its
own pressed style, and its rest look after; no `pressed` look from a scrolling
list an inert item sits in; a counted or looping entry
dropped with no replay; a property's own pass duration; two properties of one
node settled in order, and every one carried across a rebuild; keys by the whole
repeat path; the millisecond tick's 32-bit wrap; 40 pressable tiles' heap and
per-frame visits (@@LOOKS), idle against moving; held transforms at the pool's edge in partial bands.
Needs `python3 lumilang/render_harness/build.py` (and `--sanitize` for --san).
"""
import argparse
import json
import re
import sys
import tempfile
from pathlib import Path

import test_while as tw
from test_while import PULSE, Run, between, box_doc, fail, frac, near
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc, pick, read  # noqa: E402

EPOCH = 4294966296   # 1000 ms short of the 32-bit millisecond wrap
ROW_Y = (30, 95)     # inside the first and second `each` items (8 mm tall, 2 mm apart, 3 mm in)
# shown between two steps, it builds the screen again: an eased value's slot is made by a build alone, in records and
# objects alike (a records build patches a verb, a `hidden` flip and a list's new rows in place)
LATE = {"type": "box", "id": "late", "hidden": read("late"), "children": [
    {"type": "bar", "width": "10mm", "height": "2mm", "value": {"$": "lv", "ease": {"duration": 200}}}]}


def list_doc(look):
    look = [dict(e, state="{." + e["state"][1:]) for e in look]   # an item's own field
    item = {"type": "box", "id": "it", "width": "20mm", "height": "8mm",
            "style": {"background-color": "surface-2"}, "while": look}
    lst = {"type": "col", "id": "l", "width": "fill", "height": "fill", "gap": "2mm", "each": {"$": "rooms"},
           "children": [item]}
    return {"lumilang": 1, "id": "list", "root": {"type": "col", "padding": "3mm", "width": "fill", "height": "fill",
                                               "children": [lst]}}


def check_items(r, c):
    """An `each` item's looks: its own item's state, moving, and carried across the rebuild a state change makes."""
    base, red = c["surface-2"], c["danger"]
    held = [{"state": read("on"), "background-color": "danger", "duration": 400, "timing-function": "linear"}]
    two = r.state("i2", {"rooms": [{"on": 1}, {"on": 0}]})
    got = [r.px(list_doc(held), "--state", two, "--tick", 0, at=(40, y)) for y in ROW_Y]
    if not near(got[0], red) or not near(got[1], base):
        fail(f"items: each item draws its own item's look at once: {got}")
    mid = r.px(list_doc(PULSE), "--state", r.state("i1", {"rooms": [{"on": 1}]}), "--tick", 200, at=(40, 30))
    if not between(mid, base, red):
        fail(f"items: an item's loop moves: {mid}")
    flip = r.state("iflip", [{"rooms": [{"on": 0}]}, {"rooms": [{"on": 1}]}])
    at = r.px(list_doc(held), "--state", flip, "--step-ms", 100, "--tick", 300, at=(40, 30))
    if abs(frac(at, base, red) - 0.5) > 0.12:
        fail(f"items: an item's look moves in across the rebuild the change made, half way at 200 of 400 ms: {at}")


def check_native_pressed(r, c):
    """A button's pressed look beats its own pressed style; released, it is back at its rest look, not the pressed one."""
    look = [{"state": "pressed", "background-color": "danger", "background-opacity": 100, "duration": 0}]
    btn = {"type": "button", "id": "bt", "text": "", "width": "20mm", "height": "10mm", "on": {"tap": "bt.go"}}
    doc = box_doc(children=[dict(btn, **{"while": look})])
    plain = box_doc(children=[btn])
    at = (60, 170)   # inside the button, below the box
    rest = r.px(plain, "--tick", 400, at=at)
    pressed = r.px(plain, "--press", "bt", "--tick", 10, at=at)
    got = r.px(doc, "--press", "bt", "--tick", 10, at=at)
    if not near(got, c["danger"]):
        fail(f"native pressed: the look, not the button's pressed surface {pressed}: {got}")
    back = r.px(doc, "--press", "bt", "--release", 100, "--tick", 800, at=at)
    if not near(back, rest, 3):
        fail(f"native pressed: pressed from the first frame and released, the button's rest look {rest}: {back}")


def check_scroll_not_control(r, c):
    """A finger on a scrolling list's item that does not act: the list takes the press to scroll, and the item draws
    no `pressed` look - a scroll container is no item's control. Control: the same item with a tap does."""
    look = [{"state": "pressed", "background-color": "danger", "duration": 0}]
    item = dict(box_doc()["root"]["children"][0], id="it", **{"while": look})
    doc = lambda it: box_doc(children=[{"type": "col", "id": "l", "width": "30mm", "height": "30mm", "scroll": "y",
                                        "children": [it]}])
    at = (40, 190)   # inside the list's item, below the box
    got = r.px(doc(item), "--down", "it@0", "--tick", 100, at=at)
    if not near(got, c["surface-2"]):
        fail(f"scroll not control: a press on a list's inert item lit the item's pressed look: {got}")
    acts = r.px(doc(dict(item, on={"tap": "it.go"})), "--down", "it@0", "--tick", 100, at=at)
    if not near(acts, c["danger"]):
        fail(f"scroll not control: the control - an item with a tap - draws no pressed look: {acts}")


def check_drops(r, c):
    """A finished count or a loop dropped: back from where it is, never a replayed pass."""
    base, red = c["surface-2"], c["danger"]
    check_counted_drops(r, base, red)
    for at_ms, want in ((800, base), (400, None)):
        steps = [{"on": 1}] * (at_ms // 100) + [{"on": 0}]
        s = r.state(f"d-loop{at_ms}", steps)
        got = [r.px(box_doc(PULSE), "--state", s, "--step-ms", 100, "--tick", at_ms + d) for d in (5, 200, 450)]
        if want and not all(near(g, base) for g in got):
            fail(f"drops: a loop dropped at a cycle's end ({at_ms} ms) stays at rest, no replay: {got}")
        if not want and not (near(got[0], red) and between(got[1], base, red) and near(got[2], base)):
            fail(f"drops: a loop dropped at `to` ({at_ms} ms) runs back once over its pass: {got}")


def check_counted_drops(r, base, red):
    """A finished round trip stays where it ended; a held count runs straight back over one pass."""
    trip = [{"state": read("on"), "background-color": "danger", "duration": 200, "timing-function": "linear", "repeat": 1, "alternate": True}]
    drop = r.state("d-trip", [{"on": 1}] * 6 + [{"on": 0}])   # the round trip ended at 400; dropped at 600
    got = [r.px(box_doc(trip), "--state", drop, "--step-ms", 100, "--tick", t) for t in (620, 700, 800)]
    if not all(near(g, base) for g in got):
        fail(f"drops: a finished round trip dropped stays where it ended, no dip: {got}")
    three = [{"state": read("on"), "background-color": "danger", "duration": 200, "timing-function": "linear", "repeat": 3}]
    drop = r.state("d-three", [{"on": 1}] * 8 + [{"on": 0}])   # held from 600; dropped at 800
    got = [r.px(box_doc(three), "--state", drop, "--step-ms", 100, "--tick", t) for t in (850, 900, 950, 1050)]
    fr = [frac(g, base, red) for g in got]
    if not (fr[0] > fr[1] > fr[2] and near(got[3], base)) or fr[0] < 0.6:
        fail(f"drops: a held count dropped runs straight back over one pass, no replay: {fr}")


def check_pass_duration(r, c):
    """A property's own `duration` times its passes: a 200 ms colour in a 400 ms entry turns at 200."""
    base, red = c["surface-2"], c["danger"]
    look = [{"state": read("on"), "background-color": {"to": "danger", "duration": 200}, "duration": 400, "timing-function": "linear", "repeat": -1}]
    on = r.state("pd", {"on": 1})
    got = {t: r.px(box_doc(look), "--state", on, "--tick", t) for t in (100, 200, 400)}
    if abs(frac(got[100], base, red) - 0.5) > 0.12 or not near(got[200], red) or not near(got[400], base):
        fail(f"pass duration: 200 ms passes, not the entry's 400: {got}")


def keypad_doc():
    key = {"type": "box", "id": "k", "width": "6mm", "height": "6mm", "style": {"background-color": "surface-2"},
           "on": {"tap": {"emit": "k.go", "background-color": "danger", "duration": 400, "timing-function": "linear"}}}
    return {"lumilang": 1, "id": "keys", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "3mm",
                                               "gap": "1mm", "children": [
        {"type": "row", "width": "fill", "height": "6mm", "gap": "1mm", "children": [{"type": "repeat", "count": 3, "children": [key]}]},
        {"type": "button", "text": "b", "on": {"tap": {"emit": {"$": "verb"}}}}, LATE]}}


def check_keys(r):
    """Keys by instance: a key's motion carried across a rebuild lands on that key, not its siblings."""
    rb = r.state("k-rb", [{"verb": "b.x", "late": 1, "lv": 5}, {"verb": "b.y", "late": 0, "lv": 5}])   # the late part shows: built again
    same = r.state("k-same", [{"verb": "b.x", "late": 1, "lv": 5}, {"verb": "b.x", "late": 1, "lv": 5}])
    a = r.png(keypad_doc(), "--state", rb, "--step-ms", 150, "--tap", "k_1@100", "--tick", 300)
    b = r.png(keypad_doc(), "--state", same, "--step-ms", 150, "--tap", "k_1@100", "--tick", 300)
    if not (a and b):
        fail(f"keys: a render was refused, so nothing was checked (rebuilt {'drawn' if a else 'refused'}, kept {'drawn' if b else 'refused'})")
        return
    if (r.builds(keypad_doc(), "--state", rb, "--step-ms", 150, "--tick", 300) or 0) < 2:
        fail("keys: the verb change as a late part shows did not build the screen again (the check would prove nothing)")
    pa, pb = tw.read_png(a)[2], tw.read_png(b)[2]
    keys = [(30 + 41 * i, 30) for i in range(3)]
    got = [tuple(pa[y][x * 3:x * 3 + 3]) for x, y in keys]
    want = [tuple(pb[y][x * 3:x * 3 + 3]) for x, y in keys]
    if got != want or near(want[1], want[0], 20):
        fail(f"keys: three keys across a rebuild, the tapped one mid-motion and the others at rest: {got} {want}")


def check_wrap(r):
    """Across the millisecond tick's 32-bit wrap a loop and a move draw what they draw anywhere else."""
    late = r.state("w-late", [{"on": 0}] * 9 + [{"on": 1}])   # on at 900: moving across the wrap at 1000
    for t in (0, 600, 1100, 1300, 1700):
        a = r.png(box_doc(PULSE), "--state", r.state("w-on", {"on": 1}), "--epoch", EPOCH, "--tick", t)
        b = r.png(box_doc(PULSE), "--state", r.state("w-on", {"on": 1}), "--tick", t)
        if a and b and a.read_bytes() != b.read_bytes():
            fail(f"wrap: a loop across the wrap draws its frame at {t} ms as it does elsewhere")
    held = [{"state": read("on"), "background-color": "danger", "duration": 400, "timing-function": "linear"}]
    for t in (1100, 1500):
        a = r.png(box_doc(held), "--state", late, "--step-ms", 100, "--epoch", EPOCH, "--tick", t)
        b = r.png(box_doc(held), "--state", late, "--step-ms", 100, "--tick", t)
        if a and b and a.read_bytes() != b.read_bytes():
            fail(f"wrap: a move across the wrap draws its frame at {t} ms as it does elsewhere")


def tiles_doc(looks):
    tile = lambda i: {"type": "box", "id": f"t{i}", "width": "6mm", "height": "6mm", "on": {"tap": f"t{i}.go"},
                      "style": {"background-color": "surface-2"}, "while": looks}
    return {"lumilang": 1, "id": "tiles", "root": {"type": "row", "wrap": True, "padding": "1mm", "gap": "1mm",
                                                "children": [tile(i) for i in range(40)]}}


def looks_of(r, doc, *argv):
    r.png(doc, *argv, "--looks")
    m = re.search(r"@@LOOKS nodes=(\d+) bytes=(\d+) moving=(\d+) frames=(\d+) visits=(\d+)", r.err)
    return dict(zip(("nodes", "bytes", "moving", "frames", "visits"), map(int, m.groups()))) if m else None


def check_cost(r, show):
    """40 pressable tiles: the heap their looks hold, and the frames' visits idle, one pressed, and all moving."""
    press = [{"state": "pressed", "scale": {"to": 96, "duration": 0}, "background-color": "surface-3"}]
    idle = looks_of(r, tiles_doc(press), "--tick", 2000)
    one = looks_of(r, tiles_doc(press), "--press", "t0", "--release", 100, "--tick", 400)
    loops = looks_of(r, tiles_doc(PULSE), "--state", r.state("c-on", {"on": 1}), "--tick", 400)
    if not (idle and one and loops):
        fail(f"cost: no @@LOOKS from render_harness --looks: {r.err.strip()[-200:]}")
        return
    print(f"cost: 40 pressable tiles hold {idle['bytes']} B of looks ({idle['bytes'] // 40} B a tile); "
          f"idle {idle['frames']} frames, one press {one['visits']} visits in {one['frames']} frames, "
          f"40 loops {loops['visits']} visits in {loops['frames']} frames")
    cost_bounds(idle, one, loops)


def cost_bounds(idle, one, loops):
    """The claims UI-66 makes: a bounded block a tile, no frame at rest, a frame visits only what moves."""
    if idle["nodes"] != 40 or idle["bytes"] > 40 * 400:
        fail(f"cost: 40 tiles, at most 400 B of looks a tile: {idle}")
    if idle["frames"] > 1 or idle["moving"]:
        fail(f"cost: at rest the looks draw no frame: {idle}")
    if one["visits"] > one["frames"] + 1:
        fail(f"cost: a press visits its one tile a frame, never the other 39: {one}")
    if loops["visits"] < 40 * (loops["frames"] - 1):
        fail(f"cost: 40 loops, 40 visits a frame: {loops}")


def check_grey_drop():
    """Grey snaps a counted entry off as it snapped it on, and `min` keeps nothing on a panel that does not animate."""
    sys.path.insert(0, str(tw.ROOT / "plugin" / "host" / "render"))
    from render_test_util import clock_faces_render_binary, render_raw  # noqa: E402
    import json
    import os
    exe = clock_faces_render_binary(tw.ROOT, f"{tw.W}x{tw.H}")
    tmp = Path(tempfile.mkdtemp())
    counted = [{"state": read("on"), "background-color": "danger", "duration": 400, "repeat": 2}]
    kept = [{"$": "on", "background-color": "danger", "duration": [80, 300], "min": 500}]
    paths = {}
    for name, d in (("counted", box_doc(counted)), ("kept", box_doc(kept)), ("plain", box_doc())):
        paths[name] = tmp / f"{name}.lumi.json"
        paths[name].write_text(json.dumps(d))
    drop = ["--state", '{"on":1}', "--again-state", '{"on":0}', "--tick", "10"]
    os.environ["LUMILANG_THEME_DISPLAY"] = "grey"
    try:
        plain = render_raw(exe, tmp, "g-plain", paths["plain"], tw.W, tw.H, ["--tick", "100"])
        if render_raw(exe, tmp, "g-drop", paths["counted"], tw.W, tw.H, drop) != plain:
            fail("grey: a counted entry dropped snaps off at once")
        if render_raw(exe, tmp, "g-min", paths["kept"], tw.W, tw.H, drop) != plain:
            fail("grey: an entry with `min` dropped snaps off at once - `min` keeps nothing on grey")
    finally:
        os.environ.pop("LUMILANG_THEME_DISPLAY", None)


def check_own_phase(r, c):
    """#1167 verification 1: a property keeps its own phase in its own cycle - no jump when its entry's cycle wraps."""
    base, red = c["surface-2"], c["danger"]
    look = [{"state": read("on"), "background-color": {"to": "danger", "duration": 200}, "border-radius": "1mm", "duration": 300, "timing-function": "linear", "repeat": -1}]
    on = r.state("ph", {"on": 1})
    got = [r.px(box_doc(look), "--state", on, "--tick", t) for t in (50, 450, 850, 1250, 1650)]
    if not all(near(g, got[0], 4) for g in got) or not between(got[0], base, red):
        fail(f"own phase: a 200 ms colour in a 300 ms loop is the same every 400 ms, across the entry's wrap: {got}")
    drop = r.state("ph-drop", [{"on": 1}] * 7 + [{"on": 0}])   # dropped at 700: the colour 300 ms into its 400 ms cycle
    back = [r.px(box_doc(look), "--state", drop, "--step-ms", 100, "--tick", t) for t in (700, 750, 1100)]
    if not near(back[0], r.px(box_doc(look), "--state", on, "--tick", 700), 4) or not near(back[2], base):
        fail(f"own phase: dropped at 700 ms it leaves from its own phase, not the entry's: {back}")


def check_snap(r, c):
    """#1167 verification 2: `duration: 0` inside a loop snaps - it holds `to` while its entry holds."""
    look = [{"state": read("on"), "background-color": {"to": "danger", "duration": 0}, "border-radius": "2mm", "duration": 400, "repeat": -1}]
    on = r.state("sn", {"on": 1})
    got = [r.px(box_doc(look), "--state", on, "--tick", t) for t in (0, 101, 237, 399, 810)]
    if not all(near(g, c["danger"]) for g in got):
        fail(f"snap: a duration of 0 in a loop holds `to`, never a 1 ms pass: {got}")


def button_doc(look, checked):
    btn = {"type": "button", "id": "bt", "text": "", "width": "20mm", "height": "10mm", "on": {"tap": "bt.go"},
           "checked": checked}
    if look:
        btn["while"] = look
    return {"lumilang": 1, "id": "btn", "root": {"type": "col", "padding": "3mm", "children": [btn]}}


def check_checked_base(r, c):
    """#1167 verification 3: a checked button's look moves back to its checked surface, not the unchecked one."""
    at = (60, 40)
    look = [{"state": read("hot"), "background-color": "danger", "duration": 400, "timing-function": "linear"}]
    checked = r.px(button_doc(None, read("c")), "--state", r.state("cb1", {"c": 1}), "--tick", 800, at=at)
    unchecked = r.px(button_doc(None, read("c")), "--state", r.state("cb0", {"c": 0}), "--tick", 800, at=at)
    if near(checked, unchecked, 8):
        fail(f"checked base: a checked button draws as an unchecked one - the check would prove nothing: {checked}")
        return
    drop = r.state("cb-drop", [{"hot": 1, "c": 1}, {"hot": 0, "c": 1}])
    mid = r.px(button_doc(look, read("c")), "--state", drop, "--step-ms", 100, "--tick", 300, at=at)
    end = r.px(button_doc(look, read("c")), "--state", drop, "--step-ms", 100, "--tick", 800, at=at)
    if not near(end, checked, 4) or abs(frac(mid, c["danger"], checked) - 0.5) > 0.15:
        fail(f"checked base: the look leaves toward the checked surface {checked} and settles on it: {mid} {end}")


def check_live_press(r, c):
    """#1167 verification 4: a finger on a native button after it is built - the look on the first pressed frame, over the
    theme's own ~80 ms fade (LVGL ends a transition on a property when a local style sets it: a guard, not a fix)."""
    at = (60, 40)
    look = [{"state": "pressed", "background-color": "danger", "duration": 0}]
    doc = button_doc(look, 0)
    got = [r.px(doc, "--down", "bt@100", "--tick", t, at=at) for t in (116, 132, 164, 400)]
    if not all(near(g, c["danger"], 6) for g in got):
        fail(f"live press: a finger down at 100 ms, the pressed look from its first frame, over the theme's fade: {got}")


def check_from_boundary(r, c):
    """#1167 verification 6: a loop with its own `from`, dropped at a cycle's end, moves back from `from` - no snap."""
    base, green = c["surface-2"], c["ok"]
    look = [{"state": read("on"), "background-color": {"from": "ok", "to": "danger"}, "duration": 400, "timing-function": "linear", "repeat": -1}]
    drop = r.state("fb", [{"on": 1}] * 8 + [{"on": 0}])   # dropped at 800: the end of a cycle, at `from`
    got = {t: r.px(box_doc(look), "--state", drop, "--step-ms", 100, "--tick", t) for t in (805, 1000, 1400)}
    if not near(got[805], green, 8) or not between(got[1000], base, green) or not near(got[1400], base):
        fail(f"from at a boundary: it leaves `from` for the look beneath over a pass, never a snap: {got}")


def check_pick_scale(r):
    """#1167 verification 7: a picked image's fade-through keeps its `scale` look, and settles back onto it."""
    img = lambda: {"type": "image", "id": "i", "alt": "x", "width": "12mm", "height": "12mm",
                   "src": pick(read("on"), "pause", "play"),
                   "while": [{"state": read("big"), "scale": 150, "duration": 0}]}
    doc = {"lumilang": 1, "id": "pk", "root": {"type": "col", "padding": "6mm", "children": [img()]}}
    flip = r.state("pk", [{"on": 0, "big": 1}, {"on": 1, "big": 1}])
    a = r.png(doc, "--state", flip, "--step-ms", 100, "--tick", 800)
    b = r.png(doc, "--state", r.state("pk1", {"on": 1, "big": 1}), "--tick", 800)
    if a and b and a.read_bytes() != b.read_bytes():
        fail("pick and scale: after the fade-through the image is at its look's 150 %, as if it had never flipped")


def check_track_order(run):
    """A node's properties settle in the order its looks first name them: a turn that leaves at the step a scale arrives leaves the image scaled."""
    looks = [{"state": read("turned"), "rotate": 90, "duration": 0}, {"state": read("big"), "scale": 150, "duration": 0}]
    document = {"lumilang": 1, "id": "to", "root": {"type": "col", "padding": "6mm", "children": [
        {"type": "image", "id": "i", "src": "pause", "alt": "x", "width": "14mm", "height": "8mm", "while": looks}]}}
    states = {"swapped": [{"turned": 1, "big": 0}, {"turned": 0, "big": 1}], "scaled": {"turned": 0, "big": 1}, "rest": {"turned": 0, "big": 0}}
    drawn = {name: run.png(document, "--state", run.state(f"to-{name}", state), "--step-ms", 100, "--tick", 200) for name, state in states.items()}
    if not all(drawn.values()):
        return
    if drawn["scaled"].read_bytes() == drawn["rest"].read_bytes():
        fail("track order: the image's 150 % look draws nothing (the check below would prove nothing)")
    if drawn["swapped"].read_bytes() != drawn["scaled"].read_bytes():
        fail("track order: a turn that leaves as a scale arrives draws the image at its look's 150 %, as if it had only been scaled")


def check_carried_tracks(run, fills):
    """A node carried across the rebuild that turns its look on moves every property in from where it was, the later named as the first."""
    look = [{"state": read("on"), "background-color": "danger", "border-color": "danger", "duration": 400, "timing-function": "linear"}]
    document = box_doc(look, children=[{"type": "label", "text": "x", "hidden": read("gone")}, LATE])
    document["root"]["children"][0]["style"]["border-width"] = "1mm"
    edge = (19, 40)   # inside the box's left border
    rest = run.px(document, "--state", run.state("ct0", {"on": 0, "gone": 0, "late": 1, "lv": 5}), "--tick", 0, at=edge)
    rebuilt = run.state("ct", [{"on": 0, "gone": 0, "late": 1, "lv": 5}, {"on": 1, "gone": 1, "late": 0, "lv": 5}])   # the late part shows: built again
    border = run.px(document, "--state", rebuilt, "--step-ms", 100, "--tick", 300, at=edge)
    if (run.builds(document, "--state", rebuilt, "--step-ms", 100, "--tick", 300) or 0) < 2:
        fail("carried tracks: the `hidden` flip as a late part shows did not build again (the check below would prove nothing)")
    if not rest or not border or abs(frac(border, rest, fills["danger"]) - 0.5) > 0.12:
        fail(f"carried tracks: built again as its look turns on, the border is half way at 200 of 400 ms, not snapped: {border} from {rest}")


def check_class_swap(r, c):
    """#1167 verification 8: a class swapping looks across a rebuild draws the new class's look, not the old one's tracks."""
    doc = box_doc(extra={"class": [pick(calc("mode == 1"), "a", "b")]})
    doc["root"]["children"][0]["style"]["border-width"] = "1mm"
    doc["classes"] = {"a": {"while": [{"state": read("on"), "background-color": "danger", "duration": 400}]},
                      "b": {"while": [{"state": read("on"), "border-color": "danger", "duration": 400}]}}
    swap = r.state("cs", [{"mode": 1, "on": 1}, {"mode": 0, "on": 1}])
    fill = r.px(doc, "--state", swap, "--step-ms", 100, "--tick", 150)
    edge = r.px(doc, "--state", swap, "--step-ms", 100, "--tick", 150, at=(19, 40))
    if not near(fill, c["surface-2"]) or not near(edge, c["danger"], 8):
        fail(f"class swap: class b's border look, not class a's fill carried over it: fill {fill}, border {edge}")


def check_states_named(r):
    """HA's tiles.py still sends `states` to a panel that draws `while`: rendered, and every `states` named, never refused (SPEC 10)."""
    doc = box_doc(extra={"class": "old", "style": {"states": {"checked": {"background-color": "accent"}}}})
    doc["classes"] = {"old": {"border-radius": "1mm", "states": {"pressed": {"background-color": "surface-3"}}}}
    if not r.png(doc, "--tick", 100):
        fail("states: a document with `states` still renders")
        return
    named = [ln for ln in r.err.splitlines() if "'states'" in ln and "not read" in ln]
    if len(named) < 2:
        fail(f"states: a class's and an inline style's `states` are each named, not read: {named}")

def duration_doc(duration):
    return box_doc([{"state": read("on"), "background-color": "danger", "duration": duration, "timing-function": "linear"}])


def clamped_count(run):
    """The load's sizes_clamped, off the harness's verdict line."""
    match = re.search(r'"sizes_clamped":(\d+)', run.err)
    return int(match.group(1)) if match else None


def duration_fraction(run, duration, tick, *extra):
    """How far a `$ on` colour look of `duration` has moved at `tick`, its state flipping on at 100 ms."""
    flip = run.state("dur-on", [{"on": 0}, {"on": 1}])
    return run.px(duration_doc(duration), "--state", flip, "--step-ms", 100, "--tick", tick, *extra, at=tw.PX)


def check_duration_edges(run, fills):
    """A look's `duration` plays as written up to motion.json's ease_cap_ms, the number the schema, SPEC and checker state."""
    cap = json.loads((tw.ROOT / "lumilang-tools" / "packages" / "lumilangcheck" / "motion.json").read_text())["ease_cap_ms"]
    base, red = fills["surface-2"], fills["danger"]
    for ms in (1, 999, 1000, 1001, 1500, cap):
        half, done = duration_fraction(run, ms, 100 + ms // 2), duration_fraction(run, ms, 200 + ms)
        duration_fraction(run, ms, 0, "--verdict")
        if ms > 1 and abs(frac(half, base, red) - 0.5) > 0.15:
            fail(f"duration {ms}: half way {ms // 2} ms in, as written: {half}")
        if not near(done, red, 8):
            fail(f"duration {ms}: complete 100 ms after its end: {done}")
        if clamped_count(run) != 0:
            fail(f"duration {ms}: in range, so nothing is counted as held: sizes_clamped {clamped_count(run)}")
    pair = run.px(box_doc([{"state": read("on"), "background-color": "danger", "duration": [1500, 200], "timing-function": "linear"}]),
                  "--state", run.state("dur-on", [{"on": 0}, {"on": 1}]), "--step-ms", 100, "--tick", 850)
    if abs(frac(pair, base, red) - 0.5) > 0.15:
        fail(f"duration [1500, 200]: the way in takes 1500 ms, half way at 750: {pair}")
    check_duration_held(run, fills, cap)


def check_duration_held(run, fills, cap):
    """Past its range a time is held at the cap and counted and logged, a non-number plays as the default, reported alike."""
    base, red = fills["surface-2"], fills["danger"]
    for over in (cap + 1, 65536 + 500, 70000):   # past a uint16: held, never wrapped to 500 ms
        got = duration_fraction(run, over, 100 + cap // 2)
        duration_fraction(run, over, 0, "--verdict")
        if abs(frac(got, base, red) - 0.5) > 0.15 or clamped_count(run) != 1 or "duration" not in run.log:
            fail(f"duration {over}: held at {cap} (half way at {cap // 2}), counted once and logged: {got} sizes_clamped {clamped_count(run)}")
    duration_fraction(run, [cap + 1, 5000], 0, "--verdict")   # both ends of an [in, out] are held and counted
    if clamped_count(run) != 2:
        fail(f"duration [{cap + 1}, 5000]: both times are held and counted: sizes_clamped {clamped_count(run)}")
    run.png(box_doc([{"state": read("on"), "background-color": {"to": "danger", "duration": 70000}}]), "--state", run.state("dur-on", {"on": 1}), "--verdict")
    if clamped_count(run) != 1:
        fail(f"a property's own duration of 70000 is held and counted once: sizes_clamped {clamped_count(run)}")
    five = box_doc(children=[
        {"type": "repeat", "count": 5, "children": [{"type": "box", "width": "4mm", "height": "4mm", "class": "slow"}]}])
    five["classes"] = {"slow": {"while": [{"state": read("on"), "background-color": "danger", "duration": 3000}]}}
    run.png(five, "--state", run.state("dur-on", {"on": 1}), "--verdict")
    said = len(re.findall(r"outside 0\.\.2000", run.log))
    if clamped_count(run) != 5 or not 1 <= said <= 3:
        fail(f"one class used by five boxes: five counted, logged at the 1st, 2nd and 4th, not each: sizes_clamped {clamped_count(run)}, {said} lines")
    for bad in (calc("1500"), read("ms"), [1500], "1500"):
        duration_fraction(run, bad, 0, "--verdict")
        if clamped_count(run) != 1 or "duration" not in run.log:
            fail(f"duration {bad!r} is not a number of ms: the default is used, counted and logged: sizes_clamped {clamped_count(run)}")


def check_caps():
    """The panel announces `while`: display-fleet-ha sends a `while` look only to a panel that draws it."""
    root = tw.ROOT
    header = (root / "lumilang" / "engine" / "lumilang_caps.h").read_text()
    js = next((ln for ln in (root / "tools" / "websim" / "panel.js").read_text().splitlines() if "LUMILANG_CAPS" in ln), "")
    if '\\"while\\"' not in header or '"while"' not in js:
        fail("caps: the announced LUMILANG_CAPS (lumilang_caps.h, panel.js) name `while`")


TAP_TICKS = (110, 130, 150, 180, 230, 330, 430, 490)


def press_doc(duration, minimum=None):
    look = {"state": "pressed", "background-color": "danger", "duration": duration, "timing-function": "linear"}
    if minimum is not None:
        look["min"] = minimum
    return box_doc([look], extra={"on": {"tap": "b.go"}})


def tap_fracs(r, c, doc, *touch):
    return {tick: round(frac(r.px(doc, *touch, "--tick", tick), c["surface-2"], c["danger"]), 2) for tick in TAP_TICKS}


def check_min_tap(r, c, show):
    """A 30 ms tap drives a longer press look: `duration` [in, out] and `min` play the whole way in, then out.
    The release waits for the next heartbeat (one 48 ms step here), so the bounds allow that frame."""
    doc = press_doc([80, 300], 80)
    tap = ("--down", "b@100", "--up", "b@130")
    got = tap_fracs(r, c, doc, *tap)
    if show:
        print(f"  30 ms tap, [80, 300] min 80: {got}")
    if got[180] < 0.95 or not 0.2 < got[330] < 0.7 or got[490] > 0.05 or not got[130] < got[150] < got[180]:
        fail(f"min tap: in over 80 ms to `to` though the finger left at 30, then out over 300 ms: {got}")
    sym = tap_fracs(r, c, press_doc(200), *tap)
    if not 0.05 < sym[130] < 0.3 or sym[180] > 0.05:
        fail(f"min tap: a plain number keeps today's meaning - a short press turns back after the time it ran: {sym}")
    check_min_held(r, c, doc, tap)


def check_min_held(r, c, doc, tap):
    """A long press holds `to` and eases out over `out`; pressed again mid-release it goes on forward."""
    def at(ticks, *touch):
        return {tick: round(frac(r.px(doc, *touch, "--tick", tick), c["surface-2"], c["danger"]), 2) for tick in ticks}
    held = at((1090, 1250, 1410), "--down", "b@100", "--up", "b@1100")
    if held[1090] < 0.95 or not 0.3 < held[1250] < 0.7 or held[1410] > 0.05:
        fail(f"min tap: a 1 s press holds `to`, then eases out over 300 ms: {held}")
    again = at((245, 262, 340), *tap, "--down", "b@250")
    if not 0.55 < again[245] < 0.95 or again[262] < again[245] or again[340] < 0.95:
        fail(f"min tap: pressed again mid-release it moves forward from where it is: {again}")


LAYER_SAID = "does not fit the LVGL pool"


def held_boxes(widths_mm, scale=80):
    """Boxes stacked from the top-left, each holding a `scale` look, as the board draws them: 40-line partial bands."""
    boxes = [{"type": "box", "id": f"h{i}", "width": f"{w}mm", "height": "17mm",
              "style": {"background-color": "danger"}, "while": [{"state": read("on"), "scale": scale, "duration": 0}]}
             for i, w in enumerate(widths_mm)]
    return {"lumilang": 1, "id": "lg", "root": {"type": "col", "gap": "0mm", "width": "fill", "height": "fill",
                                             "children": boxes}}


def check_layer_guard(r, c):
    """Held transforms at the pool's edge, in partial bands: drawn transformed below it, untransformed from it, never hung."""
    on = r.state("lg-on", {"on": 1})
    corner = [(3, 2), (3, 102)]   # inside each 17 mm box's corner, which an 80% scale leaves empty

    def render(widths):
        # 60,000 B is 76,048 B here (lv_host_pool.h): below a 54 mm layer's 85 KB with its reserve, so the edge stays on screen.
        png = r.png(held_boxes(widths), "--partial", "--state", on, "--tick", 100, "--pool", 60000)
        if not png:
            return None, 0
        rows = tw.read_png(png)[2]
        red = [near(tuple(rows[y][x * 3:x * 3 + 3]), c["danger"]) for x, y in corner[:len(widths)]]
        return red, r.log.count(LAYER_SAID)

    edge = next((w for w in range(10, 55) if render([w])[1]), None)
    if edge is None:
        fail("layers: no box width up to the full screen made the guard draw a layer untransformed")
        return
    red, said = render([edge - 1])
    if red is not None and (said or red[0]):
        fail(f"layers: a {edge - 1} mm box's layer fits beside the page: transformed, not logged ({red}, {said})")
    red, said = render([edge])
    if red is not None and (said != 1 or not red[0]):
        fail(f"layers: a {edge} mm box's layer is at the pool's edge: drawn untransformed and logged once ({red}, {said})")
    pair = max(10, edge * 2 // 3)   # each fits alone; LVGL keeps two layer buffers alive, so both at once don't
    red, said = render([pair, pair])
    if red is not None and (said != 1 or red.count(True) != 1):
        fail(f"layers: two {pair} mm boxes: one kept transformed, one drawn untransformed and logged once ({red}, {said})")
    if red is not None and render([pair])[1]:
        fail(f"layers: one {pair} mm box alone fits")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--keep", metavar="DIR", help="leave the PNGs in DIR")
    ap.add_argument("--print", action="store_true", help="print the sampled pixels")
    ap.add_argument("--san", action="store_true", help="run render_harness-san (build.py --sanitize): ASan+UBSan")
    args = ap.parse_args()
    if args.san:
        tw.BIN = tw.BIN.with_name("render_harness-san")
    if not tw.BIN.exists():
        print(f"test_while_edges: {tw.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(args.keep or tempfile.mkdtemp())
    tmp.mkdir(parents=True, exist_ok=True)
    r = Run(tmp)
    c = tw.fills(r)
    check_items(r, c)
    check_native_pressed(r, c)
    check_scroll_not_control(r, c)
    check_drops(r, c)
    check_pass_duration(r, c)
    check_keys(r)
    check_wrap(r)
    check_cost(r, args.print)
    check_grey_drop()
    check_own_phase(r, c)
    check_snap(r, c)
    check_checked_base(r, c)
    check_live_press(r, c)
    check_from_boundary(r, c)
    check_pick_scale(r)
    check_track_order(r)
    check_carried_tracks(r, c)
    check_class_swap(r, c)
    check_duration_edges(r, c)
    check_caps()
    check_states_named(r)
    check_min_tap(r, c, args.print)
    check_layer_guard(r, c)
    print(f"test_while_edges: {'FAIL' if tw.FAILS else 'ok'} ({len(tw.FAILS)} failure(s))")
    return 1 if tw.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
