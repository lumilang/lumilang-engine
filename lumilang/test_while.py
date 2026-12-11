#!/usr/bin/env python3
# @req UI-66
"""A node's `while` looks and its `on` motions, frame by frame, and a picked content's fade-through.

    python3 lumilang/test_while.py [--keep DIR] [--print] [--san]

A box's fill is read back off one pixel at chosen ticks. Every entry whose
condition holds applies, layered in list order; when the set of matches
changes each property moves from where it is to its new look, timed by the
entry that sets it, and an entry that stops holding moves its properties back
to what lies beneath. A counted entry plays its passes and holds; -1 plays
while its condition holds; a condition back mid-revert goes on forward from
where it is. `on` motions play once per trigger. A condition change is patched,
never built again (@@BUILDS), into a fresh build's glass, a `checked` flipped
beside it too. A label's or an image's picked content fades
through in place. The grey class snaps every look (tier 2's render,
which reads LUMILANG_THEME_DISPLAY).
Needs `python3 lumilang/render_harness/build.py` (and `--sanitize` for --san).
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[1])
ENGINE = Path(__file__).resolve().parents[1]   # the engine repository, which holds host/
BIN = HERE / "render_harness" / "build" / "render_harness"
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402
sys.path.insert(0, str(ROOT / "tools"))
from lumilangvalues import pick, read  # noqa: E402

W, H = 320, 240
RENDER_S = 60   # a sanitizer build of the slowest render is well inside it
FAILS = []
PX = (40, 40)   # inside the box at (3mm, 3mm), 20mm x 20mm at 150 dpi
CORNER = (22, 22)   # inside the box, near its corner: only a box near its own size covers it


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def box_doc(looks=None, extra=None, children=None, fill="surface-2"):
    box = {"type": "box", "id": "b", "width": "20mm", "height": "20mm",
           "style": {"background-color": fill}, **(extra or {})}
    if looks:
        box["while"] = looks
    kids = [box, *(children or [])]
    return {"lumilang": 1, "id": "look", "root": {"type": "col", "padding": "3mm", "gap": "2mm", "children": kids}}


SANITIZER = ("ERROR: AddressSanitizer", "runtime error:", "ERROR: LeakSanitizer")


class Run:
    def __init__(self, tmp):
        self.tmp = Path(tmp)
        self.n = 0
        self.err = ""

    def png(self, doc, *argv):
        self.n += 1
        src = self.tmp / f"d{self.n}.lumi.json"
        src.write_text(json.dumps(doc))
        out = self.tmp / f"d{self.n}.png"
        try:
            r = subprocess.run([str(BIN), "--doc", str(src), "--size", f"{W}x{H}", "--dpi", "150",
                                "--out", str(out), *map(str, argv)], capture_output=True, text=True, timeout=RENDER_S,
                               env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0", "UBSAN_OPTIONS": "print_stacktrace=1"})
        except subprocess.TimeoutExpired:   # a hang is a failure, not a stalled suite
            fail(f"render_harness hung on d{self.n} ({' '.join(map(str, argv))}): no frame in {RENDER_S} s")
            self.err = self.log = ""
            return None
        self.err = r.stderr
        self.log = r.stdout + r.stderr
        bad = next((m for m in SANITIZER if m in r.stderr), None)
        if bad:
            fail(f"d{self.n} ({' '.join(map(str, argv))}): {r.stderr[r.stderr.index(bad):][:600]}")
        if r.returncode or not out.exists():
            fail(f"render_harness refused d{self.n}: {r.stderr.strip()[-300:]}")
            return None
        return out

    def px(self, doc, *argv, at=PX):
        out = self.png(doc, *argv)
        if not out:
            return None
        rows = read_png(out)[2]
        return tuple(rows[at[1]][at[0] * 3:at[0] * 3 + 3])

    def builds(self, doc, *argv):
        self.png(doc, *argv, "--builds")
        m = re.search(r"@@BUILDS (\d+)", self.err)
        return int(m.group(1)) if m else None

    def state(self, name, steps):
        f = self.tmp / f"{name}.json"
        f.write_text(json.dumps(steps))
        return f

    def until(self, name, steps, step_ms, t):
        """A --state array cut at tick `t`: the harness applies every step before the frame, whatever --tick says."""
        return self.state(f"{name}-{t}", [s for i, s in enumerate(steps) if i * step_ms <= t])


def near(a, b, tol=6):
    return a and b and all(abs(x - y) <= tol for x, y in zip(a, b))


def between(p, a, b):
    """p strictly between a and b on the channel where they differ most."""
    if not (p and a and b):
        return False
    c = max(range(3), key=lambda k: abs(a[k] - b[k]))
    lo, hi = sorted((a[c], b[c]))
    return lo + 2 < p[c] < hi - 2


def frac(p, a, b):
    """How far p is from a towards b, 0..1, on the channel where they differ most."""
    c = max(range(3), key=lambda k: abs(a[k] - b[k]))
    return (p[c] - a[c]) / (b[c] - a[c]) if p and b[c] != a[c] else -1


def fills(r):
    """The box's own fill and two looks it takes."""
    return {name: r.px(box_doc(fill=name)) for name in ("surface-2", "danger", "ok")}


def check_held(r, c, show):
    """A held look: in over its entry's timing, held, and out when its condition drops; a first state snaps."""
    look = [{"state": read("on"), "background-color": "danger", "duration": 200, "timing-function": "linear"}]
    base, red = c["surface-2"], c["danger"]
    steps = [{"on": 0}, {"on": 1}, {"on": 1}, {"on": 1}, {"on": 1}, {"on": 0}]   # on at 100, off at 500
    flip = r.state("held", steps)
    seq = {t: r.px(box_doc(look), "--state", r.until("held", steps, 100, t), "--step-ms", 100, "--tick", t)
           for t in (100, 200, 300, 450, 600, 700)}
    if show:
        print("held:", base, red, seq)
    if not near(seq[100], base) or not between(seq[200], base, red) or not near(seq[300], red):
        fail(f"held: on at 100 ms it moves in over 200 ms: {seq}")
    if abs(frac(seq[200], base, red) - 0.5) > 0.1:
        fail(f"held: linear, half way at half its duration: {frac(seq[200], base, red):.2f}")
    if not near(seq[450], red):
        fail("held: it holds while the condition does")
    if not between(seq[600], base, red) or not near(seq[700], base):
        fail(f"held: off at 500 ms it moves out over the same 200 ms: {seq[600]} {seq[700]}")
    if not near(r.px(box_doc(look), "--state", r.state("h1", {"on": 1}), "--tick", 0), red):
        fail("held: a document's first state is not a change - it is drawn at once")
    if r.builds(box_doc(look), "--state", flip, "--step-ms", 100, "--tick", 700) != 1:
        fail(f"held: a condition change is patched, never built again ({r.err.strip()[-120:]})")


def check_layers(r, c, show):
    """Every match applies in list order; a later entry wins only what it names; leaving reverts to beneath."""
    base, red, green = c["surface-2"], c["danger"], c["ok"]
    looks = [{"state": read("a"), "background-color": "danger", "duration": 200, "timing-function": "linear"},
             {"state": read("b"), "background-color": "ok", "duration": 200, "timing-function": "linear"},
             {"state": read("c"), "border-color": "warn"}]
    doc = box_doc(looks)
    got = {k: r.px(doc, "--state", r.state(f"l{k}", s), "--tick", 0) for k, s in
           (("ab", {"a": 1, "b": 1, "c": 0}), ("a", {"a": 1, "b": 0, "c": 0}), ("ac", {"a": 1, "b": 0, "c": 1}))}
    if show:
        print("layers:", got)
    if not near(got["ab"], green):
        fail(f"layers: two matches on one property, the later entry wins: {got['ab']}")
    if not near(got["a"], red) or not near(got["ac"], red):
        fail("layers: an entry naming another property leaves this one to the entry beneath")
    # b leaves at 100 ms: the fill goes back to a's look, not to the box's own.
    leave = r.state("leave", [{"a": 1, "b": 1, "c": 0}, {"a": 1, "b": 0, "c": 0}])
    mid = r.px(doc, "--state", leave, "--step-ms", 100, "--tick", 200)
    end = r.px(doc, "--state", leave, "--step-ms", 100, "--tick", 400)
    if not between(mid, green, red) or not near(end, red):
        fail(f"layers: an entry that stops holding moves back to what lies beneath (a's look): {mid} {end}")
    # a off and b on at once: straight from one look to the other, never through the box's own.
    swap = r.state("swap", [{"a": 1, "b": 0, "c": 0}, {"a": 0, "b": 1, "c": 0}])
    mid = r.px(doc, "--state", swap, "--step-ms", 100, "--tick", 200)
    if not between(mid, red, green) or abs(frac(mid, red, green) - 0.5) > 0.15 or \
            not near(r.px(doc, "--state", swap, "--step-ms", 100, "--tick", 400), green):
        fail(f"layers: switching between two matches moves from one look to the other: {mid}")
    if near(mid, base, 20):
        fail("layers: a switch does not pass through the box's own look")


PULSE = [{"state": read("on"), "background-color": "danger", "duration": 400, "timing-function": "linear", "repeat": -1}]


def check_loop(r, c, show):
    """repeat -1: back and forth while it holds (alternate by default), from where it was when it drops."""
    base, red = c["surface-2"], c["danger"]
    on = r.state("on", {"on": 1})
    seq = {t: r.px(box_doc(PULSE), "--state", on, "--tick", t) for t in (0, 200, 400, 600, 800)}
    if show:
        print("loop:", seq)
    if not near(seq[0], base) or not between(seq[200], base, red) or not near(seq[400], red):
        fail(f"loop: it plays from the look beneath to `to` in one pass: {seq}")
    if not between(seq[600], base, red) or not near(seq[800], base):
        fail(f"loop: alternate by default for -1, back again: {seq[600]} {seq[800]}")
    restart = [dict(PULSE[0], alternate=False)]
    got = r.px(box_doc(restart), "--state", on, "--tick", 600)
    if not between(got, base, red) or frac(got, base, red) > 0.6:
        fail(f"loop: alternate false starts each pass from `from` again: {got}")
    late = r.state("late", [{"on": 0}, {"on": 1}])
    if not near(r.px(box_doc(PULSE), "--state", late, "--step-ms", 100, "--tick", 500), red):
        fail("loop: the phase counts from the tick the condition turned true (100 ms)")
    # Dropped 150 ms into a pass: back to the start of that pass over the same 150 ms.
    drop = r.state("drop", [{"on": 1}, {"on": 0}])
    at = {t: r.px(box_doc(PULSE), "--state", drop, "--step-ms", 150, "--tick", t) for t in (150, 225, 300, 700)}
    if not between(at[225], base, at[150]) or not near(at[300], base, 8) or not near(at[700], base):
        fail(f"loop: dropped mid-pass it runs back from where it is to the look beneath: {at}")


def check_patched_flips(run):
    """A `hidden` or class flip mid-loop is patched in place: one build, the loop's frame kept, the glass a fresh build's."""
    label = [{"type": "label", "text": "x", "hidden": read("gone")}]
    pulse = box_doc(PULSE, children=label)
    flipped = run.state("flip", [{"on": 1, "gone": 0}, {"on": 1, "gone": 1}])
    unflipped = run.state("keep", [{"on": 1, "gone": 0}, {"on": 1, "gone": 0}])
    gone = run.state("gone", [{"on": 1, "gone": 1}, {"on": 1, "gone": 1}])
    for tick in (450, 650):
        flipped_pixel = run.px(pulse, "--state", flipped, "--step-ms", 150, "--tick", tick)
        kept_pixel = run.px(pulse, "--state", unflipped, "--step-ms", 150, "--tick", tick)
        if flipped_pixel != kept_pixel:
            fail(f"patch: a `hidden` flip at 150 ms moves the loop's frame at {tick} ms ({flipped_pixel} against {kept_pixel})")
        same(run, pulse, ("--state", flipped, "--step-ms", 150, "--tick", tick), ("--state", gone, "--tick", tick),
             f"patch: {tick} ms after a `hidden` flip the glass is not a fresh build's of the flipped state")
    if run.builds(pulse, "--state", flipped, "--step-ms", 150, "--tick", 450) != 1:
        fail("patch: the `hidden` flip built the screen again instead of patching the label")
    # In a column that fills the screen the box's own conditional class is patched too (#1604, UI-15).
    own = box_doc(PULSE, extra={"class": pick(read("gone", eq=1), "k")})
    own["classes"] = {"k": {"border-width": 0}}
    own["root"].update(width="fill", height="fill")
    for tick in (450, 650):
        flipped_pixel, kept_pixel = (run.px(own, "--state", steps, "--step-ms", 150, "--tick", tick) for steps in (flipped, unflipped))
        if flipped_pixel != kept_pixel:
            fail(f"patch: a class flip at 150 ms moves the loop's frame at {tick} ms ({flipped_pixel} against {kept_pixel})")
    if run.builds(own, "--state", flipped, "--step-ms", 150, "--tick", 450) != 1:
        fail("patch: the class flip built the screen again instead of patching the box")
    # A held look mid-move keeps moving from where it was drawn across a `hidden` flip.
    look = [{"state": read("on"), "background-color": "danger", "duration": 400, "timing-function": "linear"}]
    moved = run.state("mv", [{"on": 0, "gone": 0}, {"on": 1, "gone": 0}, {"on": 1, "gone": 1}])
    kept = run.state("kp", [{"on": 0, "gone": 0}, {"on": 1, "gone": 0}, {"on": 1, "gone": 0}])
    flipped_pixel = run.px(box_doc(look, children=label), "--state", moved, "--step-ms", 100, "--tick", 300)
    kept_pixel = run.px(box_doc(look, children=label), "--state", kept, "--step-ms", 100, "--tick", 300)
    if not near(flipped_pixel, kept_pixel, 3):
        fail(f"patch: a look moving in goes on from where it was across a `hidden` flip: {flipped_pixel} {kept_pixel}")


def check_page_key_sets(r):
    """A record older than a shown page that comes to read the page's key set keeps it once the page hides (UI-15)."""
    doc = {"lumilang": 1, "id": "page_keys", "globals": {"g.time.hour": 12}, "root": {"type": "col", "children": [
        {"type": "box", "width": 20, "height": 10, "hidden": "{alpha == 1}"},
        {"type": "label", "text": "{show}"},
        {"type": "col", "hidden": "{show != 1}", "children": [{"type": "label", "text": "{g.time.hour}"}]}]}}
    steps = [{"alpha": 0, "show": 0}, {"alpha": 0, "show": 1}, {"alpha": 1, "show": 1}, {"alpha": 1, "show": 0}]
    patched = r.png(doc, "--state", r.state("pk", steps), "--step-ms", 100)
    fresh = r.png(doc, "--state", r.state("pk-fresh", steps[-1]))
    if patched and fresh and patched.read_bytes() != fresh.read_bytes():
        fail("page keys: the page hidden again draws other than a fresh build of that state")


def check_page_builds(run):
    """A state change that shows a page and one that leaves it again patch, never building the screen again: the glass
    is a fresh build's, and the walk ends with the records a fresh build of the last page holds (UI-15). A walk
    starts where the parts that are not pages are hidden as at its end: such a part hides in place, only a page is cut
    (weather-epaper's shape for cond 3 and 5 to 12)."""
    for name, key, start, through, to in (("weather-epaper", "cond", 2, 4, 1), ("pages_sheet", "page", 2, 4, 1)):
        folder = ROOT / "lumilang" / "examples" / name
        doc = json.loads((folder / f"{name}.lumi.json").read_text())
        state = {**json.loads((folder / f"{name}.state.json").read_text()), key: start}
        walks = {}
        for label, values in (("through", (through, to)), ("direct", (to,))):
            steps = run.state(f"pb-{name}-{label}", [state] + [{**state, key: value} for value in values])
            dump = run.tmp / f"pb-{name}-{label}-dump.json"
            walks[label] = run.builds(doc, "--state", steps, "--step-ms", 100, "--tick", 400, "--dump", dump)
            if walks[label] != 1:
                fail(f"pages: {name}'s {key} {state[key]} -> {' -> '.join(map(str, values))} built the screen {walks[label]} times, not once")
            walks[label] = len(json.loads(dump.read_text())["nodes"]) if dump.exists() else None
        if walks["through"] != walks["direct"]:
            fail(f"pages: {name}'s {key} page {through}, shown and left, keeps records: {walks['through']} against {walks['direct']}")
        fresh, dump = run.state(f"pb-{name}-fresh", {**state, key: to}), run.tmp / f"pb-{name}-fresh-dump.json"
        run.builds(doc, "--state", fresh, "--tick", 400, "--dump", dump)
        built = len(json.loads(dump.read_text())["nodes"]) if dump.exists() else None
        if walks["through"] != built:
            fail(f"pages: {name}'s walk to {key} {to} ends with {walks['through']} records, a fresh build of that page with {built}")
        same(run, doc, ("--state", run.tmp / f"pb-{name}-through.json", "--step-ms", 100, "--tick", 400), ("--state", fresh, "--tick", 400),
             f"pages: {name} after its {key} moved is not drawn as a fresh build of that state")


def check_state_flip(run):
    """A patch that flips the box's `checked` and moves the key its `while` reads draws a fresh build's look."""
    look = [{"state": read("held"), "background-color": "danger", "duration": 120}]
    doc = box_doc(look, extra={"checked": read("on", eq=1)})
    pairs = (({"on": 1, "held": 1}, {"on": 0, "held": 0}), ({"on": 0, "held": 0}, {"on": 1, "held": 1}),
             ({"on": 1, "held": 1}, {"on": 1, "held": 0}))   # the last moves the `while` key alone
    for index, (was, now) in enumerate(pairs):
        patched, fresh = run.state(f"flip{index}", [was, now]), run.state(f"fresh{index}", [now, now])
        same(run, doc, ("--state", patched, "--step-ms", 100, "--tick", 600),
             ("--state", fresh, "--step-ms", 100, "--tick", 600),
             f"patch: {was} -> {now} (`checked` and the `while` key) leaves glass a fresh build of {now} does not draw")


def check_tap_gate(harness):
    """A tap's `set` that flips a label's `hidden` is patched in place, and the glass is a fresh build's."""
    column = {"type": "col", "width": "fill", "height": "fill", "gap": 4, "children": [
        {"type": "button", "id": "b", "text": "go", "width": "20mm", "height": "10mm", "on": {"tap": {"set": {"gone": 1}}}},
        {"type": "label", "id": "in", "text": "hello", "hidden": read("gone", eq=0)},
        {"type": "label", "id": "out", "text": "bye", "hidden": read("gone", eq=1)}]}
    doc = {"lumilang": 1, "id": "tap_gate", "root": column}
    before, after = harness.state("tg0", [{"gone": 0}]), harness.state("tg1", [{"gone": 1}])
    if harness.builds(doc, "--state", before, "--tap", "b@100", "--tick", 400) != 1:
        fail("tap gate: a tap's `set` that flips a `hidden` built the screen again instead of patching the labels")
    tapped, fresh = harness.png(doc, "--state", before, "--tap", "b@100", "--tick", 400), harness.png(doc, "--state", after, "--tick", 400)
    if tapped and fresh and tapped.read_bytes() != fresh.read_bytes():
        fail("tap gate: the glass after the tap is not the fresh build of the state it wrote")


def check_counted(r, c, show):
    """A count plays its passes, then holds where the last ended; a return mid-revert goes on forward."""
    base, red = c["surface-2"], c["danger"]
    three = [{"state": read("on"), "background-color": "danger", "duration": 200, "timing-function": "linear", "repeat": 3}]
    on = r.state("c-on", {"on": 1})
    seq = {t: r.px(box_doc(three), "--state", on, "--tick", t) for t in (100, 210, 500, 700, 1000)}
    if show:
        print("counted:", seq)
    if not between(seq[100], base, red) or frac(seq[210], base, red) > 0.2:
        fail(f"counted: alternate false for a count, each pass from `from`: {seq[100]} {seq[210]}")
    if not near(seq[700], red) or not near(seq[1000], red):
        fail(f"counted: after three passes (600 ms) it holds `to`: {seq[700]} {seq[1000]}")
    check_counted_return(r, c, three)


def check_counted_return(r, c, three):
    """Off while held, back through its last pass; on again, forward from there - no jump, no replay."""
    base, red = c["surface-2"], c["danger"]
    on = r.state("c-on2", {"on": 1})
    steps = [{"on": 1}] * 10 + [{"on": 0}, {"on": 1}]   # off at 1000, on at 1100
    at = {t: r.px(box_doc(three), "--state", r.until("c-back", steps, 100, t), "--step-ms", 100, "--tick", t)
          for t in (1050, 1095, 1105, 1150, 1210, 1400)}
    if not between(at[1050], base, red) or not between(at[1095], base, red):
        fail(f"counted: off while held, it runs back through its last pass: {at}")
    if abs(frac(at[1105], base, red) - frac(at[1095], base, red)) > 0.12:
        fail(f"counted: back on mid-revert, it turns forward from where it is - no jump: {at[1095]} {at[1105]}")
    if not near(at[1210], red) or not near(at[1400], red):
        fail(f"counted: and reaches its held end again, without replaying its passes: {at[1210]} {at[1400]}")
    # Round trips: a count with alternate goes there and back, and holds where it ended (its `from`).
    trip = [dict(three[0], repeat=1, alternate=True)]
    if not near(r.px(box_doc(trip), "--state", on, "--tick", 200), red) or \
            not near(r.px(box_doc(trip), "--state", on, "--tick", 600), base):
        fail("counted: alternate true, one repeat is a round trip")
    # #1165 review 1: back on just after a revert ends, before a frame saw it end - no jump.
    edge = [{"on": 1}, {"on": 0}, {"on": 1}]   # 100 ms in, off: back over 100 ms, ending at 200; on again at 200
    got = [r.px(box_doc(PULSE), "--state", r.until("c-edge", edge, 100, t), "--step-ms", 100, "--tick", t)
           for t in (195, 205, 215, 245)]
    if not all(got) or not all(abs(frac(got[k + 1], base, red) - frac(got[k], base, red)) < 0.2 for k in range(3)):
        fail(f"counted: back on at the tick a revert ends, the fill moves on without a jump: {got}")


def check_per_property(r, c):
    """An entry's properties keep their own timing: scale snaps while the colour fades."""
    base, red = c["surface-2"], c["danger"]
    page = r.px(box_doc(), at=(W - 2, H - 2))
    look = [{"state": read("on"), "scale": {"to": 50, "duration": 0}, "background-color": "danger", "duration": 400, "timing-function": "linear"}]
    flip = r.state("pp", [{"on": 0}, {"on": 1}])
    corner = r.px(box_doc(look), "--state", flip, "--step-ms", 100, "--tick", 110, at=CORNER)
    fill = r.px(box_doc(look), "--state", flip, "--step-ms", 100, "--tick", 300, at=(76, 76))
    if not near(corner, page):
        fail(f"per property: `scale` with duration 0 is at 50% at once, the corner bare: {corner}")
    if not between(fill, base, red):
        fail(f"per property: the colour is still fading at 200 ms of its 400: {fill}")
    if r.png(box_doc(look), "--state", r.state("pp2", [{"on": 1}, {"on": 0}]), "--step-ms", 100,
             "--tick", 900).read_bytes() != r.png(box_doc(), "--tick", 900).read_bytes():
        fail("per property: once it leaves, the box is its own size and fill again")


def check_pressed(r, c):
    """`state: pressed` reads the node's control: in at press_down, out at press_up."""
    base = c["surface-2"]
    look = [{"state": "pressed", "background-color": "danger"}]
    doc = box_doc(look, extra={"on": {"tap": "b.go"}})
    held = r.px(doc, "--press", "b", "--tick", 10)
    if not near(held, c["danger"]):
        fail(f"pressed: press_down is 0 ms, the look is on at once: {held}")
    mid = r.px(doc, "--press", "b", "--release", 100, "--tick", 150)
    if not between(mid, base, c["danger"]) or not near(r.px(doc, "--press", "b", "--release", 100, "--tick", 400), base):
        fail(f"pressed: released, it eases back over press_up (120 ms): {mid}")
    # A label inside a pressed row reads the row's state.
    row = {"type": "row", "id": "rw", "width": "30mm", "height": "10mm", "on": {"tap": "rw.go"},
           "while": [{"state": "pressed", "background-color": "surface-3"}],
           "children": [{"type": "box", "id": "k", "width": "5mm", "height": "5mm", "style": {"background-color": "surface-2"},
                         "while": [{"state": "pressed", "background-color": "danger"}]}]}
    doc2 = {"lumilang": 1, "id": "rw", "root": {"type": "col", "padding": "3mm", "children": [row]}}
    kid = r.px(doc2, "--press", "rw", "--tick", 10, at=(30, 30))
    if not near(kid, c["danger"]):
        fail(f"pressed: a node reads its control's (the nearest tappable ancestor's) pressed state: {kid}")
    if r.builds(doc, "--press", "b", "--release", 100, "--tick", 400) != 1:
        fail("pressed: a press and release build nothing again")


def check_classes(r, c):
    """A class's entries come first, in `class` order, then the node's own."""
    doc = box_doc([{"state": read("on"), "background-color": "ok"}], extra={"class": ["k1", "k2"]})
    doc["classes"] = {"k1": {"while": [{"state": read("on"), "background-color": "warn"}]},
                      "k2": {"while": [{"state": read("on"), "background-color": "danger"}, {"state": read("x"), "background-color": "accent"}]}}
    got = r.px(doc, "--state", r.state("cls", {"on": 1, "x": 1}), "--tick", 0)
    if not near(got, c["ok"]):
        fail(f"classes: the node's own entries layer over its classes': {got}")
    del doc["root"]["children"][0]["while"]
    got = r.px(doc, "--state", r.state("cls2", {"on": 1, "x": 0}), "--tick", 0)
    if not near(got, c["danger"]):
        fail(f"classes: a later class's entry layers over an earlier one's: {got}")


def check_on_motions(r, c, show):
    """A one-shot on tap, hold and a watched change: a round trip; a trigger mid-play does not restart it."""
    base, red = c["surface-2"], c["danger"]
    doc = box_doc(extra={"on": {"tap": {"emit": "b.go", "background-color": "danger", "duration": 200,
                                        "timing-function": "linear"}}})
    seq = {t: r.px(doc, "--tap", "b@100", "--tick", t) for t in (100, 200, 300, 400, 500)}
    if show:
        print("tap:", seq)
    if not near(r.px(doc, "--tick", 300), base):
        fail("tap: untapped, the node is at its own look")
    if not between(seq[200], base, red) or not near(seq[300], red):
        fail(f"tap: 100 ms after the tap half way, 200 ms after at `to`: {seq}")
    if not between(seq[400], base, red) or not near(seq[500], base):
        fail(f"tap: a round trip by default, back to its own look: {seq}")
    if r.px(doc, "--tap", "b@100,b@250", "--tick", 400) != seq[400]:
        fail("tap: a tap during playback does not restart it")
    if not near(r.px(doc, "--tap", "b@100,b@600", "--tick", 700), seq[200]):
        fail("tap: a tap after playback plays it again")
    check_on_set_hold_change(r, c, seq)


def check_on_set_hold_change(run, colours, tap_pixels):
    """A tap's motion through its own `set`; a hold; a watched change up and down; the look beneath comes back."""
    base, red = colours["surface-2"], colours["danger"]
    setter = box_doc(extra={"on": {"tap": {"set": {"gone": 1}, "background-color": "danger", "duration": 200,
                                           "timing-function": "linear"}}},
                     children=[{"type": "label", "id": "lx", "text": "x", "hidden": read("gone")}])
    shown = run.state("g0", {"gone": 0})
    if run.builds(setter, "--state", shown, "--tap", "b@100", "--tick", 200) != 1:
        fail("tap: the tap's `set` built the screen again instead of patching the label")
    if run.px(setter, "--state", shown, "--tap", "b@100", "--tick", 200) != tap_pixels[200]:
        fail("tap: a motion a tap started goes on through the patch its own `set` causes")
    same(run, setter, ("--state", shown, "--tap", "b@100", "--tick", 600), ("--state", run.state("g1", {"gone": 1}), "--tick", 600),
         "tap: after its motion the glass is not a fresh build's of the state the tap's `set` wrote")
    held = box_doc(extra={"on": {"hold": {"emit": "b.go", "background-color": "danger", "duration": 200,
                                          "timing-function": "linear"}}})
    if not near(run.px(held, "--hold", "b@100", "--tick", 500), base) or \
            not between(run.px(held, "--hold", "b@100", "--tick", 616), base, red):
        fail("hold: the long press lands after the press time (416 ms) and plays it")
    up = box_doc(extra={"on": {"change": {"$": "v", "direction": "up", "background-color": "danger", "duration": 200,
                                          "timing-function": "linear"}}})
    rise, fall = run.state("rise", [{"v": 1}, {"v": 2}]), run.state("fall", [{"v": 2}, {"v": 1}])
    if not near(run.px(up, "--state", rise, "--step-ms", 100, "--tick", 300), red):
        fail("on.change up: a rise plays it")
    if not near(run.px(up, "--state", fall, "--step-ms", 100, "--tick", 300), base):
        fail("on.change up: a fall does not")
    down = json.loads(json.dumps(up).replace('"up"', '"down"'))
    if not near(run.px(down, "--state", fall, "--step-ms", 100, "--tick", 300), red):
        fail("on.change down: a fall plays it")
    if not near(run.px(up, "--state", run.state("first", {"v": 5}), "--tick", 100), base):
        fail("on.change: the document's first state is not a change")
    # A one-shot layers over the node's held looks, and hands the property back to them.
    over = box_doc([{"state": read("on"), "background-color": "ok"}],
                   extra={"on": {"tap": {"emit": "b.go", "background-color": "danger", "duration": 200}}})
    if not near(run.px(over, "--state", run.state("ov", {"on": 1}), "--tap", "b@100", "--tick", 700), colours["ok"]):
        fail("on: after a one-shot the held look beneath it is back")


def check_many(r, c):
    """Far more than sixteen animated nodes on one screen: no cap, every one moves."""
    box = lambda i: {"type": "box", "id": f"m{i}", "width": "3mm", "height": "3mm",
                     "style": {"background-color": "surface-2"}, "while": PULSE}
    doc = {"lumilang": 1, "id": "many", "root": {"type": "row", "wrap": True, "padding": "2mm", "gap": "1mm",
                                               "children": [box(i) for i in range(48)]}}
    on = r.state("m-on", {"on": 1})
    last = r.png(doc, "--state", on, "--tick", 400)
    if not last:
        return
    rows = read_png(last)[2]
    reds = sum(1 for y in range(0, H, 2) for x in range(0, W, 2)
               if near(tuple(rows[y][x * 3:x * 3 + 3]), c["danger"], 10))
    first = read_png(r.png(doc, "--state", on, "--tick", 0))[2]
    base_reds = sum(1 for y in range(0, H, 2) for x in range(0, W, 2)
                    if near(tuple(first[y][x * 3:x * 3 + 3]), c["danger"], 10))
    if reds < 48 or base_reds:
        fail(f"many: all 48 boxes reach `to` together at 400 ms ({reds} red samples, {base_reds} at 0)")
    if "more than" in r.err:
        fail(f"many: nothing is drawn still for want of a slot: {r.err.strip()[-200:]}")


def check_unknown_repeat(r, c):
    """A repeat that is not an integer is named and read as none: a held look, never a silent count of 1."""
    bad = [{"state": read("on"), "background-color": "danger", "duration": 200, "repeat": "alternate"}]
    got = r.px(box_doc(bad), "--state", r.state("ur", {"on": 1}), "--tick", 1000)
    if not near(got, c["danger"]) or "repeat" not in r.err:
        fail(f"unknown repeat: logged, and the look held: {got} {r.err.strip()[-160:]}")


def check_finish_forward(r, fan, plain, drop):
    """UI-67: a one-way loop dropped 800 ms into its turn (200 ms from the end of the cycle) is at rest 250 ms on, and still
    turning 100 ms on; dropped at 50 ms it is at rest a cycle later and not before. A counted loop and a there-and-back one run back."""
    rest = r.png({**fan, "root": {**fan["root"], "children": [plain]}}, "--tick", 550).read_bytes()
    for what, edit, at, after, rests in (
            ("one-way", {}, 800, 250, True), ("one-way", {}, 800, 100, False),
            ("one-way, early in its turn", {}, 50, 1000, True), ("one-way, early in its turn", {}, 50, 900, False),
            ("shorter one-way", {"duration": 600}, 500, 150, True), ("shorter one-way", {"duration": 600}, 500, 60, False),
            ("one-way dropped on a cycle start", {}, 1000, 1050, True), ("one-way dropped on a cycle start", {}, 1000, 900, False),
            ("counted", {"repeat": 100}, 800, 250, False), ("there and back", {"alternate": True}, 800, 250, False)):
        turned = json.loads(json.dumps(fan))
        turned["root"]["children"][0]["while"][0].update(edit)
        got = r.png(turned, "--state", drop, "--step-ms", at, "--tick", at + after).read_bytes()
        if (got == rest) != rests:
            fail(f"rotate, {what}: dropped {at} ms into a turn, at rest {after} ms on is {rests}")


def check_transform(r):
    """`rotate` turns an image by its own rotation and a polygon through its points; a turn reaches past the box."""
    on = r.state("t-on", {"on": 1})
    fan = {"lumilang": 1, "id": "fan", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "image", "id": "f", "src": "pause", "alt": "fan", "width": "8mm", "height": "8mm",
         "while": [{"state": read("on"), "rotate": {"from": 0, "to": 360}, "duration": 1000, "timing-function": "linear", "repeat": -1, "alternate": False}]}]}}
    turn = {t: r.png(fan, "--state", on, "--tick", t).read_bytes() for t in (0, 250, 1000)}
    if turn[250] == turn[0] or turn[1000] != turn[0]:
        fail("rotate on an image: a quarter turned at 250 ms, home again at 1000 ms")
    plain = dict(fan["root"]["children"][0])
    del plain["while"]
    drop = r.state("fit", [{"on": 1}, {"on": 0}])
    a = r.png(fan, "--state", drop, "--step-ms", 100, "--tick", 1500)
    b = r.png({**fan, "root": {**fan["root"], "children": [plain]}}, "--tick", 1500)
    if not (a and b and a.read_bytes() == b.read_bytes()):
        fail("rotate on an image: once it stops the image is drawn fitted again, as the node without `while`")
    check_finish_forward(r, fan, plain, drop)
    # #1165 review 2: a polygon with no `rotate` of its own turns without its corners clipped.
    tri = {"lumilang": 1, "id": "tri", "root": {"type": "col", "padding": "8mm", "children": [
        {"type": "polygon", "id": "p", "width": "16mm", "height": "16mm", "style": {"fill-color": "accent"},
         "points": [[50, 0], [100, 100], [0, 100]],
         "while": [{"state": read("on"), "rotate": 45, "duration": 0}]}]}}
    lit = read_png(r.png(tri, "--state", on, "--tick", 100))[2]
    accent = r.px({"lumilang": 1, "id": "a", "root": {"type": "box", "width": "fill", "height": "fill",
                                                   "style": {"background-color": "accent"}}}, at=(10, 10))
    x0 = int(8 * 150 / 25.4)
    outside = [(x, y) for y in range(H) for x in range(W) if (x < x0 or y < x0) and
               near(tuple(lit[y][x * 3:x * 3 + 3]), accent, 30)]
    if not outside:
        fail("rotate on a polygon: turned 45 degrees, a corner reaches past its box and is drawn there")
    # #1163 review 7: an overshoot dropped past its end moves back from where it is, never scaled to nothing.
    bounce = [{"state": read("on"), "scale": 50, "duration": 400, "timing-function": "overshoot", "repeat": 1}]
    fill = r.px(box_doc(), at=(76, 76))
    for d in (700, 740):
        got = r.px(box_doc(bounce), "--state", r.state(f"ov{d}", [{"on": 1}, {"on": 0}]), "--step-ms", d,
                   "--tick", d + 5, at=(76, 76))
        if not near(got, fill):
            fail(f"overshoot: dropped at {d} ms the box runs back from its half size, never scaled to nothing: {got}")


def probe(r, doc, state_a, state_b, tick=50):
    """The pixel lit most in `state_a`'s settled render against `state_b`'s, and its value in each."""
    ra = read_png(r.png(doc, "--state", state_a, "--tick", tick))[2]
    rb = read_png(r.png(doc, "--state", state_b, "--tick", tick))[2]
    at = max(((x, y) for y in range(H) for x in range(W)),
             key=lambda q: sum(ra[q[1]][q[0] * 3 + k] - rb[q[1]][q[0] * 3 + k] for k in range(3)))
    return at, tuple(ra[at[1]][at[0] * 3:at[0] * 3 + 3]), tuple(rb[at[1]][at[0] * 3:at[0] * 3 + 3])


def nodes(r, doc, *argv):
    out = r.tmp / f"dump{r.n}.json"
    r.png(doc, *argv, "--dump", out)
    d = json.loads(out.read_text())
    return len(d if isinstance(d, list) else d.get("nodes", []))


def one(node):
    return {"lumilang": 1, "id": "one", "root": {"type": "col", "padding": "3mm", "children": [node]}}


def same(r, doc, a, b, what):
    fa, fb = r.png(doc, *a), r.png(doc, *b)
    if not (fa and fb and fa.read_bytes() == fb.read_bytes()):
        fail(what)


def check_swap(r, show):
    """Content a condition picks fades through over the state role
    (180 ms), patched in place: out by the midpoint, the other content lands, back in."""
    word = {"type": "label", "id": "w", "text": pick(read("on"), "ON", "OFF"), "style": {"font": "display"}}
    icon = {"type": "image", "id": "i", "src": pick(read("on"), "pause", "play"), "alt": "play",
            "width": "12mm", "height": "12mm"}
    for name, node in (("word", word), ("icon", icon)):
        doc = one(node)
        off, on = r.state("s-off", {"on": 0}), r.state("s-on", {"on": 1})
        flip = r.state("s-flip", [{"on": 0}, {"on": 1}])
        at_off, px_off, px_off_on = probe(r, doc, off, on)
        at_on, px_on_on, px_on_off = probe(r, doc, on, off)
        f = {t: (r.px(doc, "--state", flip, "--step-ms", 100, "--tick", t, at=at_off),
                 r.px(doc, "--state", flip, "--step-ms", 100, "--tick", t, at=at_on)) for t in (145, 190, 235)}
        if show:
            print(f"swap {name}:", px_off, px_on_on, f)
        if not between(f[145][0], px_off_on, px_off) or not near(f[145][1], px_on_off, 8):
            fail(f"{name}: 45 ms into the swap the old content is fading out, the new one not drawn: {f[145]}")
        if not near(f[190][0], px_off_on, 12) or not near(f[190][1], px_on_off, 12):
            fail(f"{name}: at the midpoint (90 ms) neither content shows: {f[190]}")
        if not between(f[235][1], px_on_off, px_on_on) or not near(f[235][0], px_off_on, 8):
            fail(f"{name}: 135 ms in the new content is fading in and the old one is gone: {f[235]}")
        same(r, doc, ("--state", flip, "--step-ms", 100, "--tick", 400), ("--state", on, "--tick", 400),
             f"{name}: after the swap the frame is the settled frame of the new state")
        if nodes(r, doc, "--state", flip, "--step-ms", 100, "--tick", 190) != nodes(r, doc, "--state", on, "--tick", 400):
            fail(f"{name}: a swap adds no LVGL object")
        if r.builds(doc, "--state", flip, "--step-ms", 100, "--tick", 400) != 1:
            fail(f"{name}: a pick that flips is patched in place, never built again")
    reading = one({"type": "label", "id": "v", "text": read("v"), "style": {"font": "display"}})
    same(r, reading, ("--state", r.state("v12", [{"v": 1}, {"v": 2}]), "--step-ms", 100, "--tick", 101),
         ("--state", r.state("v2", {"v": 2}), "--tick", 101), "a bound reading snaps: the new value is on the first frame")
    # Flipped back 40 ms into a swap, the word never on glass stays unseen.
    doc = one(word)
    on, off = r.state("pk1", {"on": 1}), r.state("pk0", {"on": 0})
    at_on, px_on, px_on_off = probe(r, doc, on, off)
    back = r.state("pk010", [{"on": 0}, {"on": 0}, {"on": 1}, {"on": 0}])
    for t in (125, 130, 180):
        got = r.px(doc, "--state", back, "--step-ms", 40, "--tick", t, at=at_on)
        if not near(got, px_on_off, 12):
            fail(f"pick: flipped back 40 ms into a swap, the unseen word stays unseen at {t} ms: {got}")
    same(r, doc, ("--state", back, "--step-ms", 40, "--tick", 500), ("--state", off, "--tick", 500),
         "pick: flipped back, it settles on the word it came from")
    # To a link, a placeholder or a bound branch it cuts.
    for name, other in (("link", "https://ha.local/api/c/a"), ("placeholder", "nope")):
        d = one({"type": "image", "id": "i", "alt": "x", "width": "12mm", "height": "12mm",
                 "src": pick(read("on"), "pause", other)})
        same(r, d, ("--state", r.state(f"c{name}", [{"on": 1}, {"on": 0}]), "--step-ms", 100, "--tick", 101),
             ("--state", r.state(f"c{name}0", {"on": 0}), "--tick", 101), f"pick to a {name}: cuts, no fade")
    bound = one({"type": "label", "id": "w", "text": pick(read("on"), read("word"), "OFF")})
    same(r, bound, ("--state", r.state("cw", [{"on": 0, "word": "YES"}, {"on": 1, "word": "YES"}]), "--step-ms", 100,
                    "--tick", 101), ("--state", r.state("cw1", {"on": 1, "word": "YES"}), "--tick", 101),
         "a pick whose branch is a binding: cuts")


def check_fill_opaque(run, colours):
    """A look's fill on a node with no paint of its own is opaque; one stating its opacity, or a node with a fill, keeps that."""
    def bare(look, style=None):
        node = {"type": "box", "id": "b", "width": "20mm", "height": "20mm", "while": [dict({"state": read("on"), "background-color": "danger"}, **look)]}
        return one(dict(node, style=style) if style else node)
    on = run.state("fo-on", {"on": 1})
    page = run.px(one({"type": "box", "id": "b", "width": "20mm", "height": "20mm"}))
    solid = run.px(bare({}), "--state", on)
    half = run.px(bare({"background-opacity": 50}), "--state", on)
    kept = run.px(bare({}, {"background-color": "surface-2", "background-opacity": 50}), "--state", on)
    if not near(solid, colours["danger"]):
        fail(f"fill: a look's fill on a node with none of its own is opaque: {solid}")
    if not between(half, page, colours["danger"]):
        fail(f"fill: a look that states its opacity keeps it: {half}")
    if not near(kept, half, 8):
        fail(f"fill: a node with a fill keeps its own opacity under a look's colour: {kept} against {half}")


def check_grey(show):
    sys.path.insert(0, str(ENGINE / "host" / "render"))
    from render_test_util import clock_faces_render_binary, render_raw  # noqa: E402
    exe = clock_faces_render_binary(ROOT, f"{W}x{H}")
    tmp = Path(tempfile.mkdtemp())
    held = [{"state": read("on"), "background-color": "danger", "duration": 400}]
    counted = [{"state": read("on"), "background-color": "danger", "duration": 400, "repeat": 2}]
    tap = {"on": {"change": {"$": "on", "background-color": "danger", "duration": 400}}}
    docs = {name: d for name, d in (
        ("held", box_doc(held)), ("counted", box_doc(counted)), ("loop", box_doc(PULSE)),
        ("tap", box_doc(extra=tap)), ("red", box_doc(fill="danger")), ("plain", box_doc()))}
    paths = {}
    for name, d in docs.items():
        paths[name] = tmp / f"{name}.lumi.json"
        paths[name].write_text(json.dumps(d))
    os.environ["LUMILANG_THEME_DISPLAY"] = "grey"
    try:
        def raw(name, *argv):
            return render_raw(exe, tmp, f"g-{name}-{len(argv)}", paths[name], W, H, list(argv))
        red = raw("red", "--tick", "100")
        plain = raw("plain", "--tick", "100")
        if raw("held", "--state", '{"on":0}', "--again-state", '{"on":1}', "--tick", "10") != red:
            fail("grey: a held look snaps to its `to` at once")
        if raw("counted", "--state", '{"on":1}', "--tick", "10") != red:
            fail("grey: a counted entry snaps to where its passes end")
        if raw("loop", "--state", '{"on":1}', "--tick", "100") != plain:
            fail("grey: a loop draws the look beneath, settled")
        if raw("tap", "--state", '{"on":0}', "--again-state", '{"on":1}', "--tick", "100") != plain:
            fail("grey: an `on` motion is not drawn")
    finally:
        os.environ.pop("LUMILANG_THEME_DISPLAY", None)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--keep", metavar="DIR", help="leave the PNGs in DIR")
    ap.add_argument("--print", action="store_true", help="print the sampled pixels")
    ap.add_argument("--san", action="store_true", help="run render_harness-san (build.py --sanitize): ASan+UBSan")
    args = ap.parse_args()
    global BIN
    if args.san:
        BIN = BIN.with_name("render_harness-san")
    if not BIN.exists():
        print(f"test_while: {BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(args.keep or tempfile.mkdtemp())
    tmp.mkdir(parents=True, exist_ok=True)
    r = Run(tmp)
    c = fills(r)
    check_held(r, c, args.print)
    check_layers(r, c, args.print)
    check_loop(r, c, args.print)
    check_patched_flips(r)
    check_state_flip(r)
    check_tap_gate(r)
    check_page_key_sets(r)
    check_page_builds(r)
    check_counted(r, c, args.print)
    check_per_property(r, c)
    check_pressed(r, c)
    check_classes(r, c)
    check_on_motions(r, c, args.print)
    check_many(r, c)
    check_unknown_repeat(r, c)
    check_transform(r)
    check_swap(r, args.print)
    check_fill_opaque(r, c)
    check_grey(args.print)
    print(f"test_while: {'FAIL' if FAILS else 'ok'} ({len(FAILS)} failure(s))")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
