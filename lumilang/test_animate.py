#!/usr/bin/env python3
# @req UI-66
"""A node's `animate`, frame by frame, and a picked content's fade-through.

    python3 lumilang/test_animate.py [--keep DIR] [--print]

A box's fill is read back off one pixel at chosen ticks. `while` plays from
the tick its flag turns true, holds its phase across a rebuild and eases back
when the flag drops; `on: tap` plays once per tap, a tap mid-play does not
restart it, and it releases the node's own look at the end; `on.change` with a
direction plays on a rise and not on a fall, and not for the first state. A
label's or an image's picked content fades through on its one object - out,
the other content at the midpoint, back in - and a bound reading snaps. The
grey class draws every entry as the node's own look (tier 2's render, which
reads LUMILANG_THEME_DISPLAY).
Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BIN = HERE / "render_harness" / "build" / "render_harness"
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402

W, H = 320, 240
FAILS = []
PX = (40, 40)   # inside the box at (3mm, 3mm), 20mm x 20mm at 150 dpi


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def box_doc(animate, extra=None, children=None):
    box = {"type": "box", "id": "b", "width": "20mm", "height": "20mm",
           "style": {"background_color": "surface_2"}, "animate": animate, **(extra or {})}
    kids = [box, *(children or [])]
    return {"lumilang": 1, "id": "anim", "root": {"type": "col", "padding": "3mm", "gap": "2mm", "children": kids}}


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
        r = subprocess.run([str(BIN), "--doc", str(src), "--size", f"{W}x{H}", "--dpi", "150",
                            "--out", str(out), *map(str, argv)], capture_output=True, text=True,
                           env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0", "UBSAN_OPTIONS": "print_stacktrace=1"})
        self.err = r.stderr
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

    def state(self, name, steps):
        f = self.tmp / f"{name}.json"
        f.write_text(json.dumps(steps))
        return f


def near(a, b, tol=6):
    return a and b and all(abs(x - y) <= tol for x, y in zip(a, b))


def between(p, a, b):
    """p strictly between a and b on the channel where they differ most."""
    if not (p and a and b):
        return False
    c = max(range(3), key=lambda k: abs(a[k] - b[k]))
    lo, hi = sorted((a[c], b[c]))
    return lo + 2 < p[c] < hi - 2


PULSE = [{"while": {"$": "on"}, "property": "background_color", "to": "danger",
          "duration": 400, "timing_function": "linear"}]


def check_while(r, show):
    """Returns the resting fill, `to` and the frame one pass in, for the checks after it."""
    pulse = PULSE
    base = r.px(box_doc([]))
    red = r.px({**box_doc([]), "root": {**box_doc([])["root"], "children": [
        {"type": "box", "id": "b", "width": "20mm", "height": "20mm", "style": {"background_color": "danger"}}]}})
    off = r.state("off", {"on": 0})
    on = r.state("on", {"on": 1})
    seq = {t: r.px(box_doc(pulse), "--state", on, "--tick", t) for t in (0, 200, 400, 600, 800)}
    if show:
        print("while:", base, red, seq)
    if r.px(box_doc(pulse), "--state", off, "--tick", 200) != base:
        fail("while: a false flag leaves the node's own look")
    if not near(seq[0], base):
        fail(f"while: at the tick it turns true the fill is at `from` (its own look), not {seq[0]}")
    if not between(seq[200], base, red):
        fail(f"while: half a pass in the fill is between its look and `to`, not {seq[200]}")
    if not near(seq[400], red):
        fail(f"while: one pass in (400 ms) it is at `to`, not {seq[400]}")
    if not between(seq[600], base, red) or not near(seq[800], base):
        fail(f"while: alternate goes back: {seq[600]} at 600 ms, {seq[800]} at 800 ms")
    return base, red, seq[400]


def check_while_state(r, base, red, pass_end):
    """When the flag turns true, a rebuild mid-loop, and the ease back when it drops."""
    pulse = PULSE
    # A --state array's first element is the build's state; the next lands --step-ms later.
    late = r.state("late", [{"on": 0}, {"on": 1}])
    if not near(r.px(box_doc(pulse), "--state", late, "--step-ms", 100, "--tick", 500), pass_end):
        fail("while: the phase counts from the tick the flag turned true (100 ms), not from the build")
    # A rebuild mid-loop: an unrelated `hidden` flips at 150 ms, which the patch path cannot follow.
    rb = r.state("rb", [{"on": 1, "gone": 0}, {"on": 1, "gone": 1}])
    extra = [{"type": "label", "text": "x", "hidden": {"$": "gone"}}]
    same = r.state("same", [{"on": 1, "gone": 0}, {"on": 1, "gone": 0}])
    for t in (450, 650):
        a = r.px(box_doc(pulse, children=extra), "--state", rb, "--step-ms", 150, "--tick", t)
        b = r.px(box_doc(pulse, children=extra), "--state", same, "--step-ms", 150, "--tick", t)
        if a != b:
            fail(f"while: a rebuild at 150 ms draws a different frame at {t} ms ({a} against {b})")
    # Dropped at 150 ms (mid-pass): eases back over the state role and is settled after it.
    drop = r.state("drop", [{"on": 1}, {"on": 0}])
    mid = r.px(box_doc(pulse), "--state", drop, "--step-ms", 150, "--tick", 210)
    if not between(mid, base, red):
        fail(f"while: 60 ms after the flag drops the fill is easing back, not {mid}")
    if not near(r.px(box_doc(pulse), "--state", drop, "--step-ms", 150, "--tick", 700), base):
        fail("while: well after the flag drops the node is at its own look")


def check_transform(r):
    on = r.state("on", {"on": 1})
    # A transform scales about the centre: half size at the peak leaves the box's corner bare.
    shrink = [{"while": {"$": "on"}, "property": "transform_scale", "to": 50, "duration": 400,
               "timing_function": "linear", "repeat": "once_back"}]
    page = r.px(box_doc([]), at=(W - 2, H - 2))
    if not near(r.px(box_doc(shrink), "--state", on, "--tick", 400, at=(22, 22)), page):
        fail("transform_scale: at 50% the box's corner is the page")
    if r.png(box_doc(shrink), "--state", on, "--tick", 800).read_bytes() != r.png(box_doc([]), "--tick", 800).read_bytes():
        fail("transform_scale: once back, the box is its own size")
    # An image turns by lv_image's own rotation, fitted or not: a quarter turn in it differs, a whole turn is home.
    fan = {"lumilang": 1, "id": "fan", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "image", "id": "f", "src": "pause", "alt": "fan",
         "animate": [{"while": {"$": "on"}, "property": "transform_rotation", "from": 0, "to": 360,
                      "duration": 1000, "timing_function": "linear", "repeat": "loop"}]}]}}
    turn = {t: r.png(fan, "--state", on, "--tick", t).read_bytes() for t in (0, 250, 1000)}
    if turn[250] == turn[0] or turn[1000] != turn[0]:
        fail("transform_rotation on an image: turned a quarter at 250 ms, home again at 1000 ms")


def check_tap(r, show):
    flash = [{"on": "tap", "property": "background_color", "to": "danger", "duration": 200,
              "timing_function": "linear"}]
    doc = box_doc(flash, extra={"on": {"tap": "b.go"}})
    base = r.px(box_doc([]))
    seq = {t: r.px(doc, "--tap", "b@100", "--tick", t) for t in (100, 200, 300, 400, 500)}
    if show:
        print("tap:", seq)
    if not near(r.px(doc, "--tick", 300), base):
        fail("tap: untapped, the node is at its own look")
    if not between(seq[200], base, seq[300]) or near(seq[300], base):
        fail(f"tap: 100 ms after the tap it is half way, 200 ms after at `to`: {seq}")
    if not between(seq[400], base, seq[300]) or not near(seq[500], base):
        fail(f"tap: once_back returns, and releases the node's look at the end: {seq}")
    twice = r.px(doc, "--tap", "b@100,b@250", "--tick", 400)
    if twice != seq[400]:
        fail("tap: a tap during playback does not restart it")
    again = r.px(doc, "--tap", "b@100,b@600", "--tick", 700)
    if not near(again, seq[200]):
        fail("tap: a tap after playback plays it again")
    # A tap whose `set` rebuilds the screen (a bound hidden flips) keeps playing through the rebuild.
    rebuilt = box_doc(flash, extra={"on": {"tap": {"set": {"gone": 1}}}},
                      children=[{"type": "label", "id": "lx", "text": "x", "hidden": {"$": "gone"}}])
    st = r.state("g0", {"gone": 0})
    if "lx" not in dump_ids(r, rebuilt, "--state", st, "--tick", 200):
        fail("tap: the label is on screen before the tap (the rebuild check below would prove nothing)")
    if "lx" in dump_ids(r, rebuilt, "--state", st, "--tap", "b@100", "--tick", 200):
        fail("tap: the tap's `set` hides the label - a rebuild happened")
    if r.px(rebuilt, "--state", st, "--tap", "b@100", "--tick", 200) != seq[200]:
        fail("tap: a play started by a tap goes on through the rebuild its own `set` causes")
    held = [{"on": "hold", "property": "background_color", "to": "danger", "duration": 200,
             "timing_function": "linear", "repeat": "once_back"}]
    hdoc = box_doc(held, extra={"on": {"hold": "b.go"}})
    if not near(r.px(hdoc, "--hold", "b@100", "--tick", 500), base) or \
            not between(r.px(hdoc, "--hold", "b@100", "--tick", 616), base, seq[300]):
        fail("hold: the long press lands after the press time (416 ms) and plays it")


def check_change(r, show):
    up = [{"on": {"change": {"$": "v"}, "direction": "up"}, "property": "background_color", "to": "danger",
           "duration": 200, "timing_function": "linear"}]
    base = r.px(box_doc([]))
    rise = r.state("rise", [{"v": 1}, {"v": 2}])
    fall = r.state("fall", [{"v": 2}, {"v": 1}])
    first = r.state("first", {"v": 5})
    a = r.px(box_doc(up), "--state", rise, "--step-ms", 100, "--tick", 300)
    if show:
        print("change:", a)
    if near(a, base):
        fail("on.change up: a rise plays it")
    if not near(r.px(box_doc(up), "--state", fall, "--step-ms", 100, "--tick", 300), base):
        fail("on.change up: a fall does not")
    if not near(r.px(box_doc(up), "--state", first, "--tick", 100), base):
        fail("on.change: the document's first state is not a change")


def probe(r, doc, state_a, state_b, tick=50):
    """The pixel lit most in `state_a`'s settled render against `state_b`'s, and its value in each."""
    ra = read_png(r.png(doc, "--state", state_a, "--tick", tick))[2]
    rb = read_png(r.png(doc, "--state", state_b, "--tick", tick))[2]
    at = max(((x, y) for y in range(H) for x in range(W)),
             key=lambda q: sum(ra[q[1]][q[0] * 3 + k] - rb[q[1]][q[0] * 3 + k] for k in range(3)))
    return at, tuple(ra[at[1]][at[0] * 3:at[0] * 3 + 3]), tuple(rb[at[1]][at[0] * 3:at[0] * 3 + 3])


def dump_ids(r, doc, *argv):
    out = r.tmp / f"dump{r.n}.json"
    r.png(doc, *argv, "--dump", out)
    d = json.loads(out.read_text())
    return {n.get("name") for n in (d if isinstance(d, list) else d.get("nodes", []))}


def nodes(r, doc, *argv):
    out = r.tmp / f"dump{r.n}.json"
    r.png(doc, *argv, "--dump", out)
    d = json.loads(out.read_text())
    return len(d if isinstance(d, list) else d.get("nodes", []))


def check_swap(r, show):
    """Content a condition picks fades through on its one object over the state
    role (180 ms): out by the midpoint, the other content lands, back in. A bound
    reading snaps."""
    word = {"type": "label", "id": "w", "text": {"$": "on", "then": "ON", "else": "OFF"},
            "style": {"font": "display"}}
    icon = {"type": "image", "id": "i", "src": {"$": "on", "then": "pause", "else": "play"}, "alt": "play",
            "width": "12mm", "height": "12mm"}
    for name, node in (("word", word), ("icon", icon)):
        doc = {"lumilang": 1, "id": "swap", "root": {"type": "col", "padding": "3mm", "children": [node]}}
        off, on = r.state("s-off", {"on": 0}), r.state("s-on", {"on": 1})
        flip = r.state("s-flip", [{"on": 0}, {"on": 1}])
        at_off, px_off, px_off_on = probe(r, doc, off, on)
        at_on, px_on_on, px_on_off = probe(r, doc, on, off)
        f = {t: (r.px(doc, "--state", flip, "--step-ms", 100, "--tick", t, at=at_off),
                 r.px(doc, "--state", flip, "--step-ms", 100, "--tick", t, at=at_on)) for t in (145, 190, 235, 400)}
        if show:
            print(f"swap {name}:", px_off, px_on_on, f)
        # 45 ms in: the old content, part way out; none of the new.
        if not between(f[145][0], px_off_on, px_off) or not near(f[145][1], px_on_off, 8):
            fail(f"{name}: 45 ms into the swap the old content is fading out and the new one is not drawn: {f[145]}")
        # the midpoint: neither.
        if not near(f[190][0], px_off_on, 12) or not near(f[190][1], px_on_off, 12):
            fail(f"{name}: at the midpoint (90 ms) neither content shows: {f[190]}")
        if not between(f[235][1], px_on_off, px_on_on) or not near(f[235][0], px_off_on, 8):
            fail(f"{name}: 135 ms in the new content is fading in and the old one is gone: {f[235]}")
        if r.png(doc, "--state", flip, "--step-ms", 100, "--tick", 400).read_bytes() != \
                r.png(doc, "--state", on, "--tick", 400).read_bytes():
            fail(f"{name}: after the swap the frame is the settled frame of the new state")
        if nodes(r, doc, "--state", flip, "--step-ms", 100, "--tick", 190) != nodes(r, doc, "--state", on, "--tick", 400):
            fail(f"{name}: a swap adds no LVGL object")
    # A reading snaps: a bound number is at its new value on the first frame after it changes.
    reading = {"lumilang": 1, "id": "r", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "label", "id": "v", "text": {"$": "v"}, "style": {"font": "display"}}]}}
    if r.png(reading, "--state", r.state("v12", [{"v": 1}, {"v": 2}]), "--step-ms", 100, "--tick", 101).read_bytes() != \
            r.png(reading, "--state", r.state("v2", {"v": 2}), "--tick", 101).read_bytes():
        fail("a bound reading snaps: the new value is on the first frame")
    # An image's bound `src` swaps the same way, through the patch.
    bound_icon = {"lumilang": 1, "id": "b", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "image", "id": "i", "src": {"$": "pic"}, "alt": "media", "width": "12mm", "height": "12mm"}]}}
    at, px_play, px_pause = probe(r, bound_icon, r.state("p1", {"pic": "play"}), r.state("p2", {"pic": "pause"}))
    mid = r.px(bound_icon, "--state", r.state("p12", [{"pic": "play"}, {"pic": "pause"}]), "--step-ms", 100,
               "--tick", 190, at=at)
    bg = r.px(bound_icon, "--state", r.state("p0", {"pic": "play"}), "--tick", 50, at=(W - 2, H - 2))
    if not near(mid, bg, 12):
        fail(f"a bound image's `src` fades through: at the midpoint the picture is out ({mid}, the page {bg})")



ICON = {"type": "image", "id": "i", "src": {"$": "pic"}, "alt": "media", "width": "12mm", "height": "12mm"}
LINK = "https://ha.local/api/c/a"


def one(node):
    return {"lumilang": 1, "id": "one", "root": {"type": "col", "padding": "3mm", "children": [node]}}


def same(r, doc, a, b, what):
    """The frame `a` (argv) draws is the frame `b` draws."""
    fa, fb = r.png(doc, *a), r.png(doc, *b)
    if not (fa and fb and fa.read_bytes() == fb.read_bytes()):
        fail(what)


def check_image_retarget(r):
    """#1163 review 1, 2: a running image fade follows every patch, owns what it lands, and a finished one is reused."""
    doc = one(ICON)
    back = r.state("rb", [{"pic": "play"}, {"pic": "pause"}, {"pic": "play"}])
    same(r, doc, ("--state", back, "--step-ms", 40, "--tick", 400), ("--state", r.state("r1", {"pic": "play"}), "--tick", 400),
         "image fade: back to the picture on glass mid-fade ends on that picture")
    link = r.state("rl", [{"pic": "play"}, {"pic": "pause"}, {"pic": LINK}])
    same(r, doc, ("--state", link, "--step-ms", 40, "--tick", 400), ("--state", r.state("r2", {"pic": LINK}), "--tick", 400),
         "image fade: a link arriving mid-fade cuts to the link")
    steps = [{"pic": "play" if i % 2 == 0 else "pause"} for i in range(21)]
    at, lit, _ = probe(r, doc, r.state("r3", {"pic": "play"}), r.state("r4", {"pic": "pause"}))
    page = r.px(doc, "--state", r.state("r5", {"pic": "play"}), "--tick", 50, at=(W - 2, H - 2))
    mid = r.px(doc, "--state", r.state("r6", steps), "--step-ms", 300, "--tick", 20 * 300 + 90, at=at)
    if not near(mid, page, 12):
        fail(f"image fade: the 20th change still fades (a finished fade's slot is reused): {mid}, the page {page}")


def check_pick_lands(r):
    """#1163 review 3, 4: a pick with no slot shows the new branch; a flip back mid-fade never shows the unseen one."""
    word = {"type": "label", "id": "w", "text": {"$": "on", "then": "ON", "else": "OFF"}, "style": {"font": "display"}}
    pulse = {"while": True, "property": "background_color", "to": "danger", "duration": 400}
    full = {"lumilang": 1, "id": "full", "root": {"type": "col", "padding": "3mm", "children": [
        {"type": "row", "children": [{"type": "repeat", "count": 16, "children": [
            {"type": "box", "width": "3mm", "height": "3mm", "animate": [pulse]}]}]}, word]}}
    on, off = r.state("pk1", {"on": 1}), r.state("pk0", {"on": 0})
    at, lit, _ = probe(r, full, on, off, tick=400)
    got = r.px(full, "--state", r.state("pk01", [{"on": 0}, {"on": 1}]), "--step-ms", 100, "--tick", 400, at=at)
    if not near(got, lit, 8):
        fail(f"pick: with every slot taken the new word is drawn at once, not never: {got} against {lit}")
    doc = one(word)
    at_on, px_on, px_on_off = probe(r, doc, on, off)
    back = r.state("pk010", [{"on": 0}, {"on": 0}, {"on": 1}, {"on": 0}])   # on at 80 ms, off again at 120
    for t in (125, 130, 180):
        got = r.px(doc, "--state", back, "--step-ms", 40, "--tick", t, at=at_on)
        if not near(got, px_on_off, 12):
            fail(f"pick: flipped back 40 ms into a swap, the word never on glass stays unseen at {t} ms: {got}")
    same(r, doc, ("--state", back, "--step-ms", 40, "--tick", 500), ("--state", off, "--tick", 500),
         "pick: flipped back, it settles on the word it came from")


def check_cuts(r):
    """#1163 review 6: a pick or a bound src to a link, inline data, a placeholder or a bound branch cuts."""
    for name, other in (("link", LINK), ("placeholder", "nope")):
        doc = one({"type": "image", "id": "i", "alt": "x", "width": "12mm", "height": "12mm",
                   "src": {"$": "on", "then": "pause", "else": other}})
        same(r, doc, ("--state", r.state(f"c{name}", [{"on": 1}, {"on": 0}]), "--step-ms", 100, "--tick", 101),
             ("--state", r.state(f"c{name}0", {"on": 0}), "--tick", 101), f"pick to a {name}: cuts, no fade")
    same(r, one(ICON), ("--state", r.state("cb", [{"pic": "play"}, {"pic": LINK}]), "--step-ms", 100, "--tick", 101),
         ("--state", r.state("cb0", {"pic": LINK}), "--tick", 101), "a bound src from a built-in to a link: cuts")
    bound = one({"type": "label", "id": "w", "text": {"$": "on", "then": {"$": "word"}, "else": "OFF"}})
    same(r, bound, ("--state", r.state("cw", [{"on": 0, "word": "YES"}, {"on": 1, "word": "YES"}]), "--step-ms", 100, "--tick", 101),
         ("--state", r.state("cw1", {"on": 1, "word": "YES"}), "--tick", 101), "a pick whose branch is a binding: cuts")


def check_image_fit(r):
    """#1163 review 5: a turning image draws unfitted; its fit is back when the turn ends."""
    turning = one({"type": "image", "id": "f", "src": "pause", "alt": "p", "width": "8mm", "height": "8mm",
                   "animate": [{"while": {"$": "on"}, "property": "transform_rotation", "to": 360, "duration": 400,
                                "repeat": "loop"}]})
    plain = one({"type": "image", "id": "f", "src": "pause", "alt": "p", "width": "8mm", "height": "8mm"})
    drop = r.state("fit", [{"on": 1}, {"on": 0}])
    a, b = r.png(turning, "--state", drop, "--step-ms", 100, "--tick", 1000), r.png(plain, "--tick", 1000)
    if not (a and b and a.read_bytes() == b.read_bytes()):
        fail("image turn: once the flag drops the image is drawn as the node without `animate` - its fit restored")


def check_overshoot_back(r):
    """#1163 review 7: dropped where an overshoot has carried a play past its end, the ease back starts where it is."""
    bounce = [{"while": {"$": "on"}, "property": "transform_scale", "to": 50, "duration": 400,
               "timing_function": "overshoot"}]
    corner = (22, 22)   # inside the box, near its corner: only a box near its own size covers it
    base = r.px(box_doc([]), at=corner)
    for drop in (700, 720, 740, 760):
        got = r.px(box_doc(bounce), "--state", r.state(f"ov{drop}", [{"on": 1}, {"on": 0}]), "--step-ms", drop,
                   "--tick", drop + 5, at=corner)
        if not near(got, base):
            fail(f"overshoot: dropped at {drop} ms the box still covers its corner 5 ms later, not scaled to nothing: {got}")


def check_rotation_cap(r):
    """#1163 review 8: a fourth turn waits and starts when one stops; an image's turn is not a layer; W99 once."""
    spin = lambda flag, ms: [{"while": flag, "property": "transform_rotation", "to": 360, "duration": ms,
                              "timing_function": "linear", "repeat": "loop"}]
    box = lambda i, a: {"type": "box", "id": f"r{i}", "width": "8mm", "height": "8mm",
                        "style": {"background_color": "accent"}, "animate": a}
    doc = {"lumilang": 1, "id": "cap", "root": {"type": "row", "padding": "3mm", "gap": "3mm", "children": [
        box(0, spin({"$": "a"}, 100)), box(1, spin(True, 100)), box(2, spin(True, 100)), box(3, spin(True, 1000))]}}
    drop = r.state("cap", [{"a": 1}, {"a": 0}])
    f8, f9 = (r.png(doc, "--state", drop, "--step-ms", 300, "--tick", t) for t in (800, 900))
    if f8 and f9 and f8.read_bytes() == f9.read_bytes():
        fail("rotation cap: the fourth turn starts once the first stops")
    held = r.state("cap2", [{"a": 1, "x": i} for i in range(6)])
    r.png(doc, "--state", held, "--step-ms", 50, "--tick", 400)
    if r.err.count("turning at once") > 1:
        fail(f"rotation cap: the held turn is logged once, not on every patch ({r.err.count('turning at once')})")
    img = dict(ICON, src="pause", animate=spin(True, 1000))
    del img["id"]
    doc2 = {"lumilang": 1, "id": "cap3", "root": {"type": "row", "padding": "3mm", "gap": "3mm", "children": [
        box(1, spin(True, 100)), box(2, spin(True, 100)), box(4, spin(True, 100)), img]}}
    f8, f9 = (r.png(doc2, "--tick", t) for t in (800, 900))
    if f8 and f9 and f8.read_bytes() == f9.read_bytes():
        fail("rotation cap: an image turns by its own rotation, no layer - three turning boxes do not hold it")


def check_grey(show):
    sys.path.insert(0, str(ROOT / "plugin" / "host" / "render"))
    from render_test_util import clock_faces_render_binary, render_raw  # noqa: E402
    exe = clock_faces_render_binary(ROOT, f"{W}x{H}")
    tmp = Path(tempfile.mkdtemp())
    pulse = [{"while": {"$": "on"}, "property": "background_color", "to": "danger", "duration": 400}]
    tap = [{"on": {"change": {"$": "on"}}, "property": "background_color", "to": "danger", "duration": 400}]
    red = {"lumilang": 1, "id": "r", "root": {"type": "col", "padding": "3mm", "gap": "2mm", "children": [
        {"type": "box", "id": "b", "width": "20mm", "height": "20mm", "style": {"background_color": "danger"}}]}}
    plain = box_doc([])
    docs = {}
    for name, d in (("pulse", box_doc(pulse)), ("tap", box_doc(tap)), ("red", red), ("plain", plain)):
        docs[name] = tmp / f"{name}.lumi.json"
        docs[name].write_text(json.dumps(d))
    os.environ["LUMILANG_THEME_DISPLAY"] = "grey"
    try:
        held = render_raw(exe, tmp, "g-pulse", docs["pulse"], W, H, ["--state", '{"on":1}', "--tick", "100"])
        if held != render_raw(exe, tmp, "g-plain1", docs["plain"], W, H, ["--state", '{"on":1}', "--tick", "100"]):
            fail("grey: a `while` draws the node's own look, not the animation or its `to`")
        skipped = render_raw(exe, tmp, "g-tap", docs["tap"], W, H,
                             ["--state", '{"on":0}', "--again-state", '{"on":1}', "--tick", "100"])
        if skipped != render_raw(exe, tmp, "g-plain", docs["plain"], W, H, ["--state", '{"on":1}', "--tick", "100"]):
            fail("grey: an `on` entry is skipped")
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
        print(f"test_animate: {BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(args.keep or tempfile.mkdtemp())
    tmp.mkdir(parents=True, exist_ok=True)
    r = Run(tmp)
    check_while_state(r, *check_while(r, args.print))
    check_transform(r)
    check_tap(r, args.print)
    check_change(r, args.print)
    check_swap(r, args.print)
    check_image_retarget(r)
    check_pick_lands(r)
    check_cuts(r)
    check_image_fit(r)
    check_overshoot_back(r)
    check_rotation_cap(r)
    check_grey(args.print)
    print(f"test_animate: {'FAIL' if FAILS else 'ok'} ({len(FAILS)} failure(s))")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
