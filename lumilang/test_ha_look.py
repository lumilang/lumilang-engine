#!/usr/bin/env python3
# @req UI-66 @req HA-23
"""display-fleet-ha docs/ux/look.md's on-glass acceptance, over the HA gallery on 320x240.

    python3 lumilang/test_ha_look.py

- Press feedback: every tap target of every page on the glass - an emit, a
  set or a nav - draws differently held down than at rest, at tick 0 and 100
  ms (TOUCH.md's 100 ms); at least 66 of them, `set`-only taps among them.
- No swap pairs: no parent holds two hidden labels or images, whatever their
  conditions - a pick fades through on one object instead (test_while.py's
  check_swap); a component reverted to pairs is the control.
- Calm at rest: with everything off, and with everything on but what moves
  (lights on, locks locked), frames 0, 137, 421 and 1000 ms apart are
  identical; with a fan on, a lock busy, a cover moving or an alarm
  triggered they are not, and a still class still shows each of those.
- #1178's tile: the note is the consumer's words (the kitchen's "64 %"), a
  `lines: 2` name takes two lines, `lit_fill` draws HA's own lit look and
  the lit look fades after a tap, and a sensor with `act: {}` is no target.
Needs `python3 lumilang/render_harness/build.py`.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
BIN = HERE / "render_harness" / "build" / "render_harness"
sys.path.insert(0, str(HERE))
import libdoc  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc, read  # noqa: E402

SIZE, DPI = "320x240", 167
BUSY_SIZE = "452x340"   # the 68.8 mm the busy_*.json grids are laid out for; rendered at 320x240 they do not pulse
FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


class Page:
    def __init__(self, name, tmp):
        d = ROOT / "lumilang" / "examples" / name
        self.name, self.tmp = name, tmp
        self.doc = libdoc.resolved_path(d / f"{name}.lumi.json", tmp)
        side = d / f"{name}.state.json"
        self.state = json.loads(side.read_text()) if side.exists() else {}

    def render(self, state, *argv, dump=False, size=SIZE, dpi=DPI):
        st = self.tmp / "s.json"
        st.write_text(json.dumps(state))
        out = self.tmp / "r.png"
        cmd = [str(BIN), "--doc", str(self.doc), "--state", str(st), "--size", size, "--dpi", str(dpi), "--out", str(out),
               *map(str, argv)]
        if dump:
            cmd += ["--dump", str(self.tmp / "d.json")]
        subprocess.run(cmd, check=True, capture_output=True, timeout=60)
        return out.read_bytes(), (json.loads((self.tmp / "d.json").read_text())["nodes"] if dump else None)


def off(st):
    """Every 0/1 key 0: nothing on, triggered, moving or busy."""
    if isinstance(st, dict):
        return {k: off(v) for k, v in st.items()}
    return 0 if st in (0, 1) and not isinstance(st, bool) else st


# The keys that move a node while they hold (a spinning fan, a pulse): everything else on is still calm.
MOTION = (".moving", ".busy", ".triggered")
SPINNERS = {"fan.on"}
GAPS = (2000, 2137, 2421, 3000)   # non-harmonic: a loop whose period divides 1000 ms still shows
MIN_TAPS = 66   # the gallery's on-glass targets at 320x240 when this was written (CI-14: a count that falls is a failure)


def on(st):
    """Every 0/1 key 1 - lights on, locks locked - but the ones that move a node, and every demo sheet closed."""
    if not isinstance(st, dict):
        return st
    return {k: (1 if v in (0, 1) and not isinstance(v, bool) and not k.endswith(MOTION + (".more",)) and k not in SPINNERS
                else off(v)) for k, v in st.items()}


def taps(nodes, w, h):
    """Every tap target on the glass: an id'd node that takes a tap - an `emit`, a `set` or a `nav` - not a scrolling
    container (LVGL makes one clickable) nor a drag part, whose feedback is the drag."""
    return sorted({n["name"] for n in nodes if n.get("clickable") and n.get("name") and n.get("enabled", True)
                   and not n.get("scroll") and n.get("gesture") != "exclude"
                   and 0 <= n["x"] + n["w"] // 2 < w and 0 <= n["y"] + n["h"] // 2 < h})


def check_press(p):
    _, nodes = p.render(p.state, "--tick", 1000, dump=True)
    w, h = map(int, SIZE.split("x"))
    ids = taps(nodes, w, h)   # a target below the fold draws nothing pressed until scrolled to
    for tick in (0, 100):
        rest = p.render(p.state, "--tick", tick)[0]
        silent = [i for i in ids if p.render(p.state, "--press", i, "--tick", tick)[0] == rest]
        if silent:
            fail(f"{p.name}: no press feedback at {tick} ms on {silent}")
    return ids


def pairs_in(doc):
    """Two hidden labels or images under one parent, whatever their conditions: an on/off drawn twice."""
    found = []

    def walk(n):
        if isinstance(n, list):
            for v in n:
                walk(v)
            return
        if not isinstance(n, dict):
            return
        kids = n.get("children") if isinstance(n.get("children"), list) else []
        for t in ("label", "image"):
            hidden = [k for k in kids if isinstance(k, dict) and k.get("type") == t and "hidden" in k]
            if len(hidden) > 1:
                found.append((t, [json.dumps(k.get("hidden"))[:40] for k in hidden]))
        for v in n.values():
            walk(v)
    walk(doc)
    return found


def check_pairs(p):
    got = pairs_in(json.loads(p.doc.read_text()))
    if got:
        fail(f"{p.name}: on/off drawn as hidden pairs, not one picked object: {got}")


def pairs_seen():
    """The control: a tile reverted to hidden pairs (the retired form, opposite conditions) is found."""
    reverted = {"root": {"type": "row", "children": [
        {"type": "label", "text": "On", "hidden": read("on", eq=0)},
        {"type": "label", "text": "Off", "hidden": calc("on == 1")}]}}
    return bool(pairs_in(reverted))


def frames(p, st, **kw):
    return [p.render(st, "--tick", t, **kw)[0] for t in GAPS]


def check_calm(p):
    for label, st in (("off", off(p.state)), ("on", on(p.state))):
        if len(set(frames(p, st))) > 1:
            fail(f"{p.name}: at rest with everything {label}, frames {GAPS} ms differ (idle motion)")


def check_motion(p, key):
    """The control and the still rule: with `key` on the page moves, and a still class shows it without the motion."""
    st = {**off(p.state), key: 1}
    if len(set(frames(p, st, size="800x480", dpi=133))) < 2:   # the whole page on the glass
        fail(f"{p.name}: with {key} on nothing moves - the calm check would prove nothing")
    still = [p.render(s, "--display", "grey", "--tick", 2000, size="800x480", dpi=133)[0] for s in (st, off(p.state))]
    if still[0] == still[1]:
        fail(f"{p.name}: on a still class {key} is shown by nothing but its motion (UI-66's still rule)")


def texts(nodes):
    return {n.get("text"): n for n in nodes if n.get("text")}


def check_tile_gaps(tmp):
    """#1178: what the HA integration needs of `tile` and `tile_info` before it draws library tiles."""
    p = Page("ha_widgets", tmp)
    lit, dark = (texts(p.render({**p.state, "kitchen.on": v}, "--tick", 1000, dump=True)[1]) for v in (1, 0))
    if "64 %" not in lit or "64 %" in dark:
        fail("ha_widgets: the kitchen tile's note is not the consumer's words while on only")
    two, one = lit.get("Guest mode for the long weekend"), lit.get("Kitchen")
    if not two or not one or two["h"] < 1.8 * one["h"]:
        fail(f"ha_widgets: a `lines: 2` name is not two lines tall ({two and two['h']} px vs {one and one['h']} px)")
    base = {**p.state, "kitchen.on": 0}
    mid, end = (p.render(base, "--tap", "kitchen@0", "--tick", t)[0] for t in (100, 1000))
    if mid == end:
        fail("ha_widgets: the kitchen's lit look does not fade in after a tap")
    ha_look = p.render({**p.state, "kitchen.on": 1}, "--tick", 1000)[0]
    text = p.doc.read_text()
    p.doc = tmp / "lit100.json"
    p.doc.write_text(text.replace('"lit_fill": 20', '"lit_fill": 100'))
    if '"lit_fill": 20' not in text or ha_look == p.render({**p.state, "kitchen.on": 1}, "--tick", 1000)[0]:
        fail("ha_widgets: `lit_fill: 20` draws the same as a solid circle")
    r = Page("ha_widgets_readings", tmp)
    _, nodes = r.render(r.state, "--tick", 1000, dump=True)
    ids = taps(nodes, *map(int, SIZE.split("x")))
    if "humid" in ids or "window" not in ids:   # the window's tile_info keeps its default tap: the control
        fail(f"ha_widgets_readings: `act: {{}}` does not take the sensor's tap away alone (targets {ids})")


def main():
    if not BIN.exists():
        print(f"test_ha_look: {BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(tempfile.mkdtemp())
    names = sorted(d.name for d in (ROOT / "lumilang" / "examples").glob("ha_widgets*"))
    ids = []
    for name in names:
        p = Page(name, tmp)
        ids += [f"{name}:{i}" for i in check_press(p)]
        check_pairs(p)
        check_calm(p)
    if len(ids) < MIN_TAPS:
        fail(f"only {len(ids)} tap targets pressed, {MIN_TAPS} expected: the check lost its producer")
    for want in ("ha_widgets_group:left.more", "ha_widgets_alarm:alarm.d1"):
        if want not in ids:
            fail(f"a `set`-only tap ({want}) was not pressed: the check sees emits only")
    if not pairs_seen():
        fail("a component reverted to hidden on/off pairs is not found: check_pairs sees nothing")
    for page, key in (("ha_widgets", "fan.on"), ("ha_widgets_lock", "front.busy"), ("ha_widgets_keys", "gate.moving"),
                      ("ha_widgets_alarm", "alarm.triggered")):
        check_motion(Page(page, tmp), key)
    check_tile_gaps(tmp)
    if check_busy(tmp) != 4:
        fail("the wait was not rendered for 2 tiles, unlit and lit: check_busy lost its producer")
    print(f"test_ha_look: {'FAIL' if FAILS else 'ok'} - {len(names)} pages, {len(ids)} tap targets, {len(FAILS)} failure(s)")
    return 1 if FAILS else 0


def check_busy(tmp):
    """HA-23: the screens display-fleet-ha compiles (copied to lumilang/fixtures/ha/busy_*.json, as value strings) draw
    a tap's wait from the state it sends - `t0.busy` 1 pulses the icon disc, 2 turns it red - unlit and lit, for its own tile and the library's.
    Returns how many screens it rendered."""
    rendered = 0
    for name in ("busy_own", "busy_lib"):
        fixture = json.loads((ROOT / "lumilang" / "fixtures" / "ha" / f"{name}.json").read_text())
        p = Page.__new__(Page)
        p.name, p.tmp, p.doc, p.state = name, tmp, tmp / f"{name}.doc.json", fixture["state"]
        p.doc.write_text(json.dumps(fixture["document"]))
        wait = [patch["t0.busy"] for patch in fixture["patches"] if "t0.busy" in patch]
        if wait != [1, 2]:
            fail(f"{name}: the tap sent busy {wait}, not [1, 2]")
            continue
        for lit in (0, 1):
            base = {**fixture["state"], "t0.on": lit, **({"t0.tone": lit} if "t0.tone" in fixture["state"] else {})}
            rest, one, two = (p.render({**base, "t0.busy": v}, "--tick", 350 if v == 1 else 1000, size=BUSY_SIZE)[0]
                              for v in (0, 1, 2))
            start = p.render({**base, "t0.busy": 1}, "--tick", 0, size=BUSY_SIZE)[0]   # the pulse moves: another tick, another frame
            if len({rest, one, two}) < 3 or one == start:
                fail(f"{name} lit={lit}: the wait does not draw: rest, busy 1, busy 2 differ, busy 1 pulses")
            rendered += 1
    return rendered


if __name__ == "__main__":
    sys.exit(main())
