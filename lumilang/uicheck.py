#!/usr/bin/env python3
# @req UI-2
"""
Checks that a laid-out screen can actually be touched.

`lumilangcheck.py` validates a document before anything is laid out: the shape of
the JSON, the names of the types, the references between them. Everything it
can see is true of the document on disk. But almost every rule in
`lumilang/TOUCH.md` is about pixels that only exist *after* layout — how big a
button ended up, what is next to it, whether a finger aimed at it lands on it —
and none of those questions have an answer until something has laid the
document out. That is why rule 19's list ("a minimum height per size class, an
overlap test, a gap test, a clickable-container test") never arrived in
lumilangcheck.py: it was filed in the one place that structurally cannot answer it.

So this is the other half, and it takes the *result* of a layout rather than
the document: a tree dump, described in TREEDUMP.md, produced either by the
emulator's `@@W` stream or by the host harness. Everything here is a pure
function of that dump plus the panel's geometry and density. No renderer, no
emulator, no board — which is what makes these runnable as unit tests against
hand-written fixtures, and what keeps the checker honest about its one real
assumption: that `resolve()` below hit-tests the way LVGL does. That assumption
is a model of somebody else's code and it is the thing most likely to be wrong,
so it is stated here rather than buried, and TREEDUMP.md says how to check it
against the real thing.

Two levels of finding, and the distinction is the whole reason this is worth
having in CI:

  error   the screen is wrong in a way a person will hit. Gates.
  advice  worth a look, does not gate. A check that fails a build for
          something arguable gets switched off within a week, and then the
          errors go with it.

Every error is silenceable by a `note` on the node — that is TOUCH.md rule 17's
exemption made mechanical, and it is deliberately the *only* escape: a stated
reason on one node, visible in the diff, rather than a flag in CI that turns
the whole check off and is never turned back on.
"""

import json
import math
import sys
from pathlib import Path

# --------------------------------------------------------------------- model


class Finding:
    """One thing wrong, at one place, traceable to one rule in TOUCH.md."""

    def __init__(self, level, rule, where, message):
        self.level = level          # "error" | "advice"
        self.rule = rule            # e.g. "TOUCH-1"
        self.where = where          # widget name, or "" for whole-screen
        self.message = message

    def __str__(self):
        at = f" [{self.where}]" if self.where else ""
        return f"{self.level:<6} {self.rule}{at}: {self.message}"


class Widget:
    def __init__(self, d, index):
        self.index = index
        self.name = d.get("name", "")
        self.type = d.get("type", "obj")
        self.depth = int(d.get("depth", 0))
        self.x = int(d["x"])
        self.y = int(d["y"])
        self.w = int(d["w"])
        self.h = int(d["h"])
        self.text = d.get("text", "")
        self.hidden = bool(d.get("hidden", False))
        # The fields today's @@W line does not carry. Their defaults are chosen
        # so that a dump without them degrades to "nothing is actionable"
        # rather than to a screen that silently passes every check: a checker
        # that reports all-clear on a dump it cannot read is worse than one
        # that reports nothing at all.
        self.clickable = bool(d.get("clickable", False))
        # "exclude" where the document claimed its rectangle back from the
        # system gesture strips. @req UI-4
        self.gesture = d.get("gesture", "")
        self.enabled = bool(d.get("enabled", True))
        self.emit = d.get("emit") or ""
        self.emit_change = d.get("emit_change") or ""
        self.note = d.get("note") or ""
        self.has = set(d.keys())
        self.parent = None

    # Coordinates as dumped, before any ancestor clips them.
    @property
    def rect(self):
        return (self.x, self.y, self.w, self.h)

    @property
    def cx(self):
        return self.x + self.w // 2

    @property
    def cy(self):
        return self.y + self.h // 2

    @property
    def live(self):
        """Takes part in hit resolution: clickable, visible, not disabled.

        Everything LVGL would hand a press to, including the things nobody
        meant to be pressable. The screen is one of these — LVGL leaves it
        clickable — and so is the row that swallowed a tap.
        """
        if self.hidden or not self.enabled or not self.clickable:
            return False
        return self.w > 0 and self.h > 0

    @property
    def target(self):
        """Something a person is meant to operate: live, and it does something.

        The distinction between this and `live` is the whole difference between
        a checker somebody keeps and one somebody deletes. The first run of
        these checks graded the *screen object* as a touch target — LVGL leaves
        it clickable, it is 320x240, and it is an ancestor of everything — so
        every screen came back with a reachability failure, a misfire against
        whatever sat in the middle, and one "nested target" advice per widget.
        All of it noise, all of it about one object nobody touches on purpose.

        A target carries an emit. Everything else that is clickable is a
        *blocker*: it still eats presses, so the hit model must know about it,
        but it is not measured against the millimetre floors. Blockers are not
        thereby forgiven — check_inert_clickable is where they answer for
        themselves, and it is the mechanical form of TOUCH.md rule 2.
        """
        return self.live and bool(self.emit or self.emit_change)

    def visible_rect(self, panel):
        """The rect after every ancestor has clipped it, and then the screen.

        `lv_obj_get_coords` reports where a widget *would* be. A child of a
        container that ran out of room is dumped at its full size and drawn at
        a fraction of it, so a check that trusts the dumped rect will happily
        pass a button that is two thirds off the bottom of the panel. This is
        the rect that is actually on the glass.
        """
        x1, y1, x2, y2 = self.x, self.y, self.x + self.w, self.y + self.h
        a = self.parent
        while a is not None:
            x1, y1 = max(x1, a.x), max(y1, a.y)
            x2, y2 = min(x2, a.x + a.w), min(y2, a.y + a.h)
            a = a.parent
        x1, y1 = max(x1, 0), max(y1, 0)
        x2, y2 = min(x2, panel.w), min(y2, panel.h)
        return (x1, y1, max(0, x2 - x1), max(0, y2 - y1))

    def is_ancestor_of(self, other):
        a = other.parent
        while a is not None:
            if a is self:
                return True
            a = a.parent
        return False


class Panel:
    def __init__(self, d):
        self.w = int(d["w"])
        self.h = int(d["h"])
        # 150 is what lumilang.c assumes when nothing told it otherwise, and the
        # same default is repeated here on purpose: a checker that invented its
        # own default would grade a panel against a density the panel is not
        # using, and the disagreement would show up as mm numbers that do not
        # match the ones on the glass.
        self.dpi = int(d.get("dpi", 150))
        self.shape = d.get("shape", "rect")
        self.classes = list(d.get("classes", []))
        # The system gesture strips, in device pixels: the inset lumilang.c
        # applies to every document's root. Zero for a dump from a panel with
        # no gestures, which is what every dump written before UI-3 is - so
        # check_gesture_strips has nothing to say about them rather than
        # failing them all. @req UI-4
        self.safe = int(d.get("safe", 0))

    def px(self, mm):
        """Millimetres to device pixels, rounded as lumilang.c rounds them."""
        return int((mm * self.dpi / 25.4) + 0.5)

    def mm(self, px):
        return px * 25.4 / self.dpi


class Screen:
    def __init__(self, dump):
        self.panel = Panel(dump["panel"])
        self.doc = dump.get("doc", "")
        # A dump may carry the plugin manifest it was produced for. The app
        # rules (a way out, a declared shape) are about the plugin rather than
        # the pixels, and carrying it here is what lets one fixture file
        # describe one whole case instead of two files that must be kept
        # together by hand.
        self.manifest = dump.get("manifest")
        self.widgets = [Widget(d, i) for i, d in enumerate(dump["widgets"])]
        # Parents from the depth column. This works only because the dump is a
        # pre-order walk with children in z-order, which is a property of the
        # producer rather than of the format, and is therefore written down in
        # TREEDUMP.md rather than left to be noticed.
        stack = []
        for w in self.widgets:
            del stack[w.depth:]
            w.parent = stack[-1] if stack else None
            stack.append(w)

    @property
    def targets(self):
        return [w for w in self.widgets if w.target]

    @property
    def blockers(self):
        return [w for w in self.widgets if w.live and not w.target]

    def children(self, w):
        return [c for c in self.widgets if c.parent is w]

    def roots(self):
        return [c for c in self.widgets if c.parent is None]

    # ------------------------------------------------------------ hit model

    def resolve(self, x, y):
        """Which widget a press at (x, y) would operate — None for nothing.

        This models `lv_indev_search_obj`: descend, try children last-to-first
        because later siblings draw on top, and fall back to the object itself
        only if it is clickable. A subtree that contains nothing clickable does
        not consume the press — the search continues to the sibling underneath,
        which is why a label lying across a button does not break it and a
        clickable row does.

        It is a model. It is not LVGL, it will drift from LVGL, and the check
        that keeps it honest is a conformance run against the real renderer
        (TREEDUMP.md, "keeping the model honest"): tap a spread of coordinates
        on a device, compare each @@FEV to what this predicts.
        """
        for r in reversed(self.roots()):
            hit = self._search(r, x, y)
            if hit is not None:
                return hit
        return None

    def _search(self, w, x, y):
        if w.hidden:
            return None
        vx, vy, vw, vh = w.visible_rect(self.panel)
        if not (vx <= x < vx + vw and vy <= y < vy + vh):
            return None
        for c in reversed(self.children(w)):
            hit = self._search(c, x, y)
            if hit is not None:
                return hit
        return w if (w.clickable and w.enabled) else None


def load(path_or_dump):
    if isinstance(path_or_dump, dict):
        return Screen(path_or_dump)
    return Screen(json.loads(Path(path_or_dump).read_text()))


def load_at_stream(lines, panel):
    """A Screen from the emulator's `@@W` stream plus a panel description.

    The emulator prints one JSON object per line between @@TREE_BEGIN and
    @@TREE_END and says nothing about the panel, so the geometry has to be
    supplied. That is the whole of the difference between the two producers.
    """
    widgets = []
    for line in lines:
        line = line.strip()
        if line.startswith("@@W "):
            widgets.append(json.loads(line[4:]))
    return Screen({"panel": panel, "widgets": widgets})


# -------------------------------------------------------------- geometry aid


def _inter(a, b):
    ax, ay, aw, ah = a
    bx, by, bw, bh = b
    x1, y1 = max(ax, bx), max(ay, by)
    x2, y2 = min(ax + aw, bx + bw), min(ay + ah, by + bh)
    return max(0, x2 - x1) * max(0, y2 - y1)


def _gap(a, b):
    """Shortest distance between two rectangles' edges; 0 if they touch."""
    ax, ay, aw, ah = a
    bx, by, bw, bh = b
    dx = max(bx - (ax + aw), ax - (bx + bw), 0)
    dy = max(by - (ay + ah), ay - (by + bh), 0)
    return math.hypot(dx, dy)


def _disc(cx, cy, r, rings=(1.0, 0.66, 0.33), n=24):
    """Sample points of a contact patch: the centre, then rings out to r.

    The inner ring is not padding. A hostile widget entirely inside a large
    target touches no perimeter sample, and a perimeter-only spread would call
    that target reachable while a real finger lands on the intruder.
    """
    pts = [(cx, cy)]
    for frac in rings:
        rr = r * frac
        if rr < 1:
            continue
        for i in range(n):
            a = 2 * math.pi * i / n
            pts.append((int(round(cx + rr * math.cos(a))),
                        int(round(cy + rr * math.sin(a)))))
    return pts


def _excused(w, rule):
    """TOUCH.md rule 17: a stated reason passes where silence fails."""
    return bool(w.note)


# -------------------------------------------------------------------- checks
#
# Each is a pure function of a Screen and returns Findings. They are separate
# functions rather than one pass because a caller wants to choose: a plugin's
# required check runs the mandatory set, a plugin that wants more opts in, and
# a test can exercise exactly one rule against exactly one fixture.


def check_dump_fields(s):
    """The dump must carry what these checks need, and say so if it does not.

    Every check here is gated on `clickable`, and today's `@@W` line does not
    have it. A dump without it produces a screen with no touch targets, and a
    screen with no touch targets passes every rule in this file — a green run
    that means "unreadable", which is the worst thing a checker can say,
    because it is indistinguishable from "fine". So the absence is an error in
    its own right, and it names the field.
    """
    out = []
    if not s.widgets:
        return [Finding("error", "UI-2/dump", "",
                        "the dump contains no widgets at all")]
    need = {"clickable": "which widgets a press can operate",
            "emit": "which verb a widget produces, and so which are targets"}
    for field, why in need.items():
        if not any(field in w.has for w in s.widgets):
            out.append(Finding("error", "UI-2/dump", "",
                               f"no widget carries `{field}` — {why}. See "
                               f"lumilang/TREEDUMP.md; without it every check "
                               f"here passes for want of anything to check"))
    return out


def check_ids(s):
    """Every touch target has a name, and no two share one.

    Not a design rule — a testability one. `@@FEV` identifies the widget that
    emitted by its id, so an unnamed target is one no assertion can name and a
    duplicated id is one no assertion can distinguish. A checker that cannot
    name what it found produces bug reports nobody can act on.
    """
    out = []
    seen = {}
    for w in s.targets:
        if not w.name:
            out.append(Finding("error", "UI-2/id", f"{w.type}@{w.x},{w.y}",
                               "a touch target with no id: nothing can assert "
                               "which widget an emit came from"))
            continue
        seen.setdefault(w.name, []).append(w)
    for name, ws in seen.items():
        if len(ws) > 1:
            out.append(Finding("error", "UI-2/id", name,
                               f"{len(ws)} touch targets share this id; an "
                               f"@@FEV naming it is ambiguous"))
    return out


def check_size_floor(s, floor_mm=7.0):
    """TOUCH.md rule 1: a target is at least 7 mm on the glass."""
    out = []
    floor = s.panel.px(floor_mm)
    for w in s.targets:
        _, _, vw, vh = w.visible_rect(s.panel)
        small = min(vw, vh)
        if small >= floor:
            continue
        got = s.panel.mm(small)
        msg = (f"{vw}x{vh} px is {got:.1f} mm on its short side; the floor is "
               f"{floor_mm} mm ({floor} px at {s.panel.dpi} dpi)")
        if _excused(w, "TOUCH-1"):
            out.append(Finding("advice", "TOUCH-1", w.name,
                               msg + f" — excused: {w.note}"))
        else:
            out.append(Finding("error", "TOUCH-1", w.name, msg))
    return out


def check_overlap(s):
    """TOUCH.md rule 2: two touch surfaces must not share a pixel.

    Ancestor/descendant pairs are excluded, and that is not a loophole: a
    button containing a clickable row genuinely overlaps it, and which one wins
    is decided by the hit model rather than by z-order chance. That case is
    what check_reachable is for, and reporting it here as well would mean every
    swallowed-container bug arrives as two findings pointing at each other.
    """
    out = []
    acts = s.targets
    for i, a in enumerate(acts):
        for b in acts[i + 1:]:
            if a.is_ancestor_of(b) or b.is_ancestor_of(a):
                continue
            area = _inter(a.visible_rect(s.panel), b.visible_rect(s.panel))
            if area > 0:
                out.append(Finding("error", "TOUCH-2", a.name or "?",
                                   f"overlaps {b.name or '?'} by {area} px²; "
                                   f"which one fires is decided by document "
                                   f"order, which nobody is thinking about"))
    return out


def check_reachable(s):
    """Every touch target has at least its own centre.

    This is the one that already bit: a row used to put an icon beside a label
    inside a button was clickable, sat in front of the button, and took every
    tap. The button highlighted and nothing happened, which reads as a broken
    handler and sends you looking in the plugin — the one place the fault was
    not. Nothing before this could fail on it.
    """
    out = []
    for w in s.targets:
        vx, vy, vw, vh = w.visible_rect(s.panel)
        if vw <= 0 or vh <= 0:
            out.append(Finding("error", "TOUCH-2", w.name or "?",
                               "clipped to nothing: on screen in the tree, "
                               "absent from the glass"))
            continue
        hit = s.resolve(vx + vw // 2, vy + vh // 2)
        if hit is w:
            continue
        if hit is None:
            out.append(Finding("error", "TOUCH-2", w.name or "?",
                               "a press at its own centre reaches nothing"))
        elif not hit.target:
            out.append(Finding("error", "TOUCH-2", w.name or "?",
                               f"{hit.name or hit.type} is clickable, has no "
                               f"action of its own, and sits in front of this: "
                               f"the press lands, the widget highlights, and "
                               f"nothing happens"))
        else:
            out.append(Finding("error", "TOUCH-2", w.name or "?",
                               f"a press at its own centre operates "
                               f"{hit.name or hit.type}, not it"))
    return out


def check_inert_clickable(s):
    """TOUCH.md rule 2: a container that does not act must not be clickable.

    lumilang.c strips CLICKABLE from every container and puts it back only for a
    node carrying an `on`, so a document cannot produce one of these today.
    A plugin that builds its view in C can — launcher.c does exactly that — and
    the whole point of checking a tree dump rather than a document is that both
    routes end up here.

    Two verdicts, because they are two different bugs. One that covers a real
    target is the swallowing bug and is an error; one that covers nothing is
    just an object that will take a press and do nothing with it, which costs a
    person one confused tap and is worth a mention.
    """
    out = []
    for b in s.blockers:
        if b.parent is None:
            continue                       # the screen; LVGL always leaves it
        covered = [w for w in s.targets
                   if b.is_ancestor_of(w) and _inter(b.visible_rect(s.panel),
                                                     w.visible_rect(s.panel)) > 0]
        if covered:
            out.append(Finding("error", "TOUCH-2", b.name or f"{b.type}@{b.x},{b.y}",
                               f"clickable with no action of its own, in front "
                               f"of {', '.join(x.name or '?' for x in covered)}"))
        else:
            out.append(Finding("advice", "TOUCH-2", b.name or f"{b.type}@{b.x},{b.y}",
                               "clickable with no action of its own: it will "
                               "take a press and do nothing with it"))
    return out


def check_hit_spread(s, finger_mm=8.0, misfire_frac=0.05, miss_advice=0.34):
    """A contact is a disc, not a point — the check the rest of these serve.

    A person aims at the middle of a control and is off by up to about a
    fingertip's radius. So the question is not "is the target big enough" but
    "over the whole spread of plausible aims, what does the panel do", and it
    is asked by sampling a disc of `finger_mm` centred on the target and
    resolving every sample through the same hit model LVGL uses.

    Two things can go wrong and they are not the same failure:

      a *misfire* — some of the spread resolves to a different target, so a
      mis-aim does something the person did not ask for. This is the failure
      the millimetre floors exist to prevent, and it is the one thing here
      that no cheaper check finds: a keypad can pass the 7 mm floor on every
      key and still misfire, because the floor is about the target and the
      misfire is about the gap.

      a *miss* — some of the spread resolves to nothing, or falls through to
      the container. Costs a repeated tap and nothing else.

    Misfire is graded by how much of the spread goes wrong rather than by
    whether any of it does, and that threshold is the difference between a
    check people keep and one they turn off. On this project's own calculator
    a single sample out of seventy-three lands one pixel inside the key below —
    true, and reported, but as advice: the aim has to be off by nearly the full
    radius *and* in one particular direction. One sample in twenty going to the
    neighbour is a control that fires the wrong thing in ordinary use.

    Aiming only at the centre is deliberate, and it is why check_separation
    still earns its place: on a target much wider than a finger no centred
    spread can reach the neighbour, and the ambiguity lives at the shared edge
    instead.
    """
    out = []
    r = s.panel.px(finger_mm) / 2.0
    for w in s.targets:
        vx, vy, vw, vh = w.visible_rect(s.panel)
        if vw <= 0 or vh <= 0:
            continue
        pts = _disc(vx + vw // 2, vy + vh // 2, r)
        wrong, miss = {}, 0
        for (px_, py_) in pts:
            hit = s.resolve(px_, py_)
            if hit is w:
                continue
            if hit is None or hit.is_ancestor_of(w) or not hit.target:
                # Falling through to the container the target sits in — or to
                # the screen, which LVGL leaves clickable — is a miss and not a
                # wrong action. Counting those as misfires made every target on
                # every screen fail the first time these ran, which is exactly
                # how a required check gets switched off.
                miss += 1
            else:
                k = hit.name or hit.type
                wrong[k] = wrong.get(k, 0) + 1
        n = len(pts)
        if wrong:
            worst = max(wrong.values()) / n
            who = ", ".join(f"{k} ({v * 100 // n}% of the spread)"
                            for k, v in sorted(wrong.items(), key=lambda kv: -kv[1]))
            msg = (f"an {finger_mm:.0f} mm contact aimed at its centre also "
                   f"reaches {who}: a mis-aim does the wrong thing, not nothing")
            level = "error" if worst >= misfire_frac else "advice"
            if level == "error" and _excused(w, "TOUCH-3"):
                level, msg = "advice", msg + f" — excused: {w.note}"
            out.append(Finding(level, "TOUCH-3", w.name or "?", msg))
        frac = miss / n
        reached = s.resolve(vx + vw // 2, vy + vh // 2) is w
        if frac > miss_advice and not wrong and reached:
            out.append(Finding("advice", "TOUCH-1", w.name or "?",
                               f"{frac:.0%} of an {finger_mm:.0f} mm contact "
                               f"falls outside it; a mis-aim costs a repeat"))
    return out


def check_separation(s, gap_mm=2.0):
    """TOUCH.md rule 3: at least 2 mm between two tappable edges.

    Two targets each comfortably over the floor, flush against each other,
    behave like one target with an ambiguous middle. The gap is the error
    margin, not decoration — and it is the half of the problem a centred
    contact patch cannot see.

    Reported as one finding for the screen rather than one per pair, which is
    not cosmetic: a 4x4 keypad with a 3 px gap produces forty-four pair
    findings for one design decision, and forty-four findings about one thing
    is a checker nobody reads to the end of.
    """
    out = []
    need = s.panel.px(gap_mm)
    acts = s.targets
    close = []
    for i, a in enumerate(acts):
        for b in acts[i + 1:]:
            if a.is_ancestor_of(b) or b.is_ancestor_of(a):
                continue
            ra, rb = a.visible_rect(s.panel), b.visible_rect(s.panel)
            if _inter(ra, rb) > 0:
                continue                      # check_overlap owns this one
            d = _gap(ra, rb)
            if d < need:
                close.append((d, a, b))
    if not close:
        return out
    close.sort(key=lambda c: c[0])
    d, a, b = close[0]
    excused = all(_excused(x, "TOUCH-3") for _, x, _ in close)
    out.append(Finding("advice" if excused else "error", "TOUCH-3", "",
                       f"{len(close)} pair(s) of targets are closer than "
                       f"{gap_mm} mm ({need} px); the tightest is "
                       f"{a.name or '?'}/{b.name or '?'} at {d:.0f} px "
                       f"({s.panel.mm(d):.1f} mm)"))
    return out


def check_onscreen(s):
    """TOUCH.md rule 16: nothing clipped at an edge, at any tested size.

    Already paid for twice in this tree — a header that overflowed and a note
    that was clipped — and both were visible in a screenshot only if somebody
    looked at the right corner of it.
    """
    out = []
    for w in s.targets:
        vx, vy, vw, vh = w.visible_rect(s.panel)
        if (vx, vy, vw, vh) == w.rect:
            continue
        lost = w.w * w.h - vw * vh
        where = "the screen" if (w.x < 0 or w.y < 0 or w.x + w.w > s.panel.w
                                 or w.y + w.h > s.panel.h) else "an ancestor"
        out.append(Finding("error", "TOUCH-16", w.name or "?",
                           f"{w.w}x{w.h} at {w.x},{w.y} is clipped by {where} "
                           f"to {vw}x{vh} ({lost} px² lost)"))
    return out


def check_round(s):
    """TOUCH.md rule 13: on a round panel the corners are not there.

    Cheap, and it catches a class of bug that otherwise waits for hardware:
    a layout that fills a bounding box puts controls in pixels the glass does
    not have, and every emulator screenshot of it looks fine because the
    emulator's framebuffer is a rectangle.
    """
    out = []
    if s.panel.shape != "round":
        return out
    cx, cy = s.panel.w / 2.0, s.panel.h / 2.0
    rad = min(cx, cy)
    for w in s.targets:
        vx, vy, vw, vh = w.visible_rect(s.panel)
        corners = [(vx, vy), (vx + vw, vy), (vx, vy + vh), (vx + vw, vy + vh)]
        outside = [c for c in corners if math.hypot(c[0] - cx, c[1] - cy) > rad]
        if outside:
            level = "advice" if _excused(w, "TOUCH-13") else "error"
            out.append(Finding(level, "TOUCH-13", w.name or "?",
                               f"{len(outside)} of its corners fall outside "
                               f"the glass on a round panel"))
    return out


def check_bottom_edge(s, px=10):
    """TOUCH.md rule 9: nothing critical in the bottom 10 px.

    A wall panel is often above eye level, which makes its bottom edge the part
    hardest to see and easiest to smear. Advice — the rule says "critical" and
    a checker cannot tell which control that is.
    """
    out = []
    band = s.panel.h - px
    for w in s.targets:
        vx, vy, vw, vh = w.visible_rect(s.panel)
        if vy + vh > band:
            out.append(Finding("advice", "TOUCH-9", w.name or "?",
                               f"reaches into the bottom {px} px, the part of "
                               f"a mounted panel hardest to see"))
    return out


# ------------------------------------------------------- rules about the app
#
# Still pure functions of the dump, but they need one thing the dump does not
# carry: what the plugin claimed for itself. That lives in plugin.json, and it
# is passed in rather than read, so these stay as testable as the rest.

EXIT_VERBS = {"home", "back", "close", "exit", "quit"}


def check_exit(s, manifest=None):
    """TOUCH.md rule 18: every app screen carries a visible way out.

    There is no window chrome here and no home button in hardware. There is a
    system back gesture now (rule 20), and rule 18 is deliberately not relaxed
    by it: an edge swipe is invisible, so it is an escape for somebody who
    knows it is there and none at all for the person meeting the panel for the
    first time - which is the person this rule is about. If the document does
    not draw the way out there is still not one.

    Mechanically: some actionable widget emits an exit verb, or the manifest
    claims one of rule 18's exemptions. The exemptions are real and the check
    honours them — a launcher that drew a "home" button reopening itself would
    be noise — but it will not honour one that is merely absent, which is the
    difference between an exemption and an oversight.
    """
    m = manifest or {}
    if m.get("kind") not in (None, "app"):
        return []
    if m.get("home"):
        return []                              # rule 18: the home app itself
    why = m.get("ui_exempt", {}).get("exit") if isinstance(m.get("ui_exempt"), dict) else None
    if why:
        return [Finding("advice", "TOUCH-18", "",
                        f"no way out, exempted: {why}")]
    for w in s.targets:
        # Any dotted segment, not just the first. Verbs here are namespaced -
        # `open.<id>` from a launcher, `sys.close` from the runtime's own
        # sheet - and a check that only read the first segment saw "sys" and
        # reported a screen with a close button on it as a screen that strands
        # you. @req UI-3
        if any(part in EXIT_VERBS for part in w.emit.split(".")):
            return []
    return [Finding("error", "TOUCH-18", "",
                    "no actionable widget emits an exit verb "
                    f"({'/'.join(sorted(EXIT_VERBS))}) and the manifest claims "
                    "no exemption: this screen strands whoever opens it")]


def check_designed_for(s, manifest=None):
    """TOUCH.md rule 14: a plugin states the shape it was drawn for.

    Not a gate on where it runs — a panel that refuses every plugin not drawn
    for it is a panel with almost no plugins. It is what lets the store say
    "designed for a rectangle; this one is round" instead of presenting every
    plugin as equally at home everywhere, and it is what makes a layout
    complaint legible: from outside the declared range it is a different bug.
    """
    m = manifest or {}
    if m.get("kind") not in (None, "app"):
        return []
    d = m.get("designed_for")
    if not d:
        return [Finding("error", "TOUCH-14", "",
                        "the manifest declares no designed_for, so nothing can "
                        "say whether this panel is one it was drawn for")]
    out = []
    shape = d.get("shape")
    if shape and shape != "any" and shape != s.panel.shape:
        out.append(Finding("advice", "TOUCH-14", "",
                           f"drawn for a {shape} panel, checked on a "
                           f"{s.panel.shape} one: findings below may be the "
                           f"scaling fallback rather than the layout"))
    mn = d.get("min")
    if mn and (s.panel.w < mn[0] or s.panel.h < mn[1]):
        out.append(Finding("advice", "TOUCH-14", "",
                           f"checked at {s.panel.w}x{s.panel.h}, below the "
                           f"declared minimum {mn[0]}x{mn[1]}"))
    return out


# Widgets whose whole interaction is a drag. A tap on any of these is fine
# anywhere - the strips do not consume taps - so it is only the draggable ones
# that a strip can take anything from.
DRAGGABLE = ("slider", "arc", "bar", "switch", "chart")


def check_gesture_strips(s):
    """Rule 20: nothing draggable in the system gesture strips. @req UI-4

    This is the check that makes the strips visible to something other than a
    reviewer, and the shape of it follows from what a strip actually is.

    A strip is a motion filter, not a touch surface: a press inside one goes to
    the app, and the stroke is claimed only after the finger has travelled
    inward past a threshold. So a *button* at the edge of the panel is fine and
    is deliberately not reported - reporting it would put a finding on almost
    every screen in the fleet for a conflict that does not exist, and a check
    that cries wolf is a check somebody switches off.

    What a strip does take is a drag. A slider or an arc with part of itself
    inside a strip loses exactly the interaction it exists for, and only when
    dragged from that part, which is the worst way for it to fail: it works
    when you grab the middle and does nothing when you grab the end.

    A node may say `"gesture": "exclude"` and keep its drag - on the left and
    right strips only. The bottom and top carry home and settings, gesture.c
    ignores an exclusion there, and a document claiming one is stating
    something untrue about its own behaviour. That is an error even though
    nothing unsafe happens, because a claim the runtime silently drops is how a
    plugin author comes to believe a thing that is not so.
    """
    if not s.panel.safe:
        return []
    out = []
    k = s.panel.safe
    strips = {
        "left":   (0, 0, k, s.panel.h),
        "right":  (s.panel.w - k, 0, k, s.panel.h),
        "top":    (0, 0, s.panel.w, k),
        "bottom": (0, s.panel.h - k, s.panel.w, k),
    }
    claimable = ("left", "right")

    for w in s.widgets:
        if w.hidden:
            continue
        hit = [name for name, r in strips.items()
               if _inter((w.x, w.y, w.w, w.h), r) > 0]
        if not hit:
            continue

        if w.gesture == "exclude":
            forbidden = [n for n in hit if n not in claimable]
            if forbidden:
                out.append(Finding(
                    "error", "TOUCH-20", w.name or w.type,
                    f"claims the {'/'.join(sorted(forbidden))} gesture strip. "
                    f"Only left and right may be claimed: the bottom and top "
                    f"carry home and settings, and the runtime ignores this "
                    f"claim - so the document says something about itself "
                    f"that is not true"))
            continue

        if w.type in DRAGGABLE or w.emit_change:
            level = "advice" if _excused(w, "TOUCH-20") else "error"
            out.append(Finding(
                level, "TOUCH-20", w.name or w.type,
                f"is dragged, and overlaps the {'/'.join(sorted(hit))} gesture "
                f"strip ({k} px, {s.panel.mm(k):.1f} mm). A drag starting "
                f"there is taken by the system gesture. Move it inside the "
                f"safe area, or say \"gesture\": \"exclude\" if it is on the "
                f"left or right"))
    return out


def check_nested_actionable(s):
    """A touch target inside a touch target — ambiguous by construction.

    Reachability already fails the fatal version of this, where the outer one
    swallows the inner. This is the survivable version: both are reachable
    somewhere, but the boundary between "operate the row" and "operate the
    button in it" is invisible, and rule 5 says there is no hover to reveal it.
    Advice, because a list row with a delete button on it is a legitimate thing
    to draw and a checker cannot tell it from a mistake.
    """
    out = []
    for w in s.targets:
        a = w.parent
        while a is not None:
            if a.target:
                out.append(Finding("advice", "TOUCH-2", w.name or "?",
                                   f"is a touch target inside touch target "
                                   f"{a.name or a.type}; where one ends and "
                                   f"the other begins is not visible"))
                break
            a = a.parent
    return out


# The set every plugin must pass, and the set a plugin may opt into. The
# division is not about which rules matter — they all do — but about which ones
# can fail a correct screen. A required check that cries wolf gets disabled,
# and the checks that mattered go out with it.
REQUIRED = [check_dump_fields, check_ids, check_reachable, check_inert_clickable, check_hit_spread,
            check_overlap, check_onscreen, check_size_floor, check_round,
            check_gesture_strips]
# Required too, but they need the manifest, so they take a second argument.
REQUIRED_APP = [check_exit, check_designed_for]
OPTIONAL = [check_separation, check_bottom_edge, check_nested_actionable]

ALL = {f.__name__: f for f in REQUIRED + REQUIRED_APP + OPTIONAL}


def run(s, checks=None, manifest=None):
    """Every check, or a named subset. The app rules always run.

    `manifest` defaults to an empty one rather than to skipping those checks:
    a plugin that shipped without a manifest is exactly the plugin whose claims
    nobody can check, and answering that with silence would make the absence of
    a manifest the cheapest way to pass.
    """
    out = []
    for c in (checks if checks is not None else REQUIRED + OPTIONAL):
        out.extend(c(s))
    if checks is None:
        m = manifest if manifest is not None else (s.manifest or {})
        for c in REQUIRED_APP:
            out.extend(c(s, m))
    return out


def errors(findings):
    return [f for f in findings if f.level == "error"]


# ----------------------------------------------------------------------- cli


def main(argv):
    if len(argv) < 2:
        print(__doc__.strip().splitlines()[0])
        print("usage: uicheck.py [--manifest=plugin.json] <tree-dump.json> ..."
              "   (see lumilang/TREEDUMP.md)")
        return 2
    bad = 0
    args = [a for a in argv[1:] if not a.startswith("--manifest=")]
    mf = [a.split("=", 1)[1] for a in argv[1:] if a.startswith("--manifest=")]
    manifest = json.loads(Path(mf[0]).read_text()) if mf else None
    for path in args:
        s = load(path)
        found = run(s, manifest=manifest)
        name = s.doc or Path(path).name
        errs = errors(found)
        print(f"{name}: {s.panel.w}x{s.panel.h} @ {s.panel.dpi} dpi "
              f"({s.panel.shape}), {len(s.targets)} touch target(s), "
              f"{len(errs)} error(s), {len(found) - len(errs)} advice")
        for f in found:
            print("  " + str(f))
        bad += len(errs)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
