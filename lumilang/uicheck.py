#!/usr/bin/env python3
# @req UI-2
"""
Checks that a laid-out screen can actually be touched.

`lumilangcheck.js` validates a document before anything is laid out: the shape of
the JSON, the names of the types, the references between them. Everything it
can see is true of the document on disk. But almost every rule in
`lumilang/TOUCH.md` is about pixels that only exist *after* layout — how big a
button ended up, what is next to it, whether a finger aimed at it lands on it —
and none of those questions have an answer until something has laid the
document out. That is why rule 19's list ("a minimum height per size class, an
overlap test, a gap test, a clickable-container test") never arrived in
lumilangcheck.js: it was filed in the one place that structurally cannot answer it.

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
from fractions import Fraction
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
import uihit   # a hit shape's pixel test and geometry (UI-88)

# The touch floors and the rounding of a millimetre length are lumilang-tools' touch.json, which lumilangcheck reads too.
TOUCH = json.loads((Path(__file__).absolute().parent.parent / "lumilang-tools/packages/lumilangcheck/touch.json").read_text())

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
    hit = []        # the union of convex pieces a press lands in, in place of the box (UI-88); set by _widget()
    outline = []    # a polygon target's vertices, flat px of its box: touchable inside it (even-odd) and within `pad` of it
    pad = 0
    grip = None     # the drag node a press on this clickable child bubbles to (UI-57); set by _grips()
    off_glass = False   # a shaped drag node with none of its shape on the glass, reached through its grips alone
    _pole = None

    def __init__(self, d, index):
        self.index = index
        self._read_box(d)
        self._read_touch(d)
        self._read_look(d)
        self._read_virtual(d)
        self.has = set(d.keys())
        self.parent = None

    def _read_box(self, fields):
        self.name = fields.get("name", "")
        self.type = fields.get("type", "obj")
        self.depth = int(fields.get("depth", 0))
        self.x, self.y, self.w, self.h = int(fields["x"]), int(fields["y"]), int(fields["w"]), int(fields["h"])  # namecheck: ok dump field, TREEDUMP.md
        self.text = fields.get("text", "")
        self.hidden = bool(fields.get("hidden", False))

    def _read_touch(self, fields):
        # The fields today's @@W line does not carry. Their defaults are chosen
        # so that a dump without them degrades to "nothing is actionable"
        # rather than to a screen that silently passes every check: a checker
        # that reports all-clear on a dump it cannot read is worse than one
        # that reports nothing at all.
        self.clickable = bool(fields.get("clickable", False))
        # "exclude" where the document claimed its rectangle back from the
        # system gesture strips. @req UI-4
        self.gesture = fields.get("gesture", "")
        self.enabled = bool(fields.get("enabled", True))
        self.emit = fields.get("emit") or ""
        self.emit_change = fields.get("emit_change") or ""
        self.note = fields.get("note") or ""
        # "" | "x" | "y" | "xy": which way this node moves, the one fact no
        # geometry carries - outside a pinned container is clipped, outside a
        # scrolling one below the fold. Absent in older dumps: pinned. @req UI-5
        self.scroll = fields.get("scroll") or ""
        self.scrollbar = bool(fields.get("scrollbar", False))
        self.scroll_x, self.scroll_x_max = fields.get("scroll_x"), fields.get("scroll_x_max")   # None: absent, not 0 (scrolled to the start) @req UI-5
        self.scroll_y, self.scroll_y_max = fields.get("scroll_y"), fields.get("scroll_y_max")
        self.settled = fields.get("settled")   # False while a finger or animation still moves it
        # A long press is a target's action as much as a tap is; the edge
        # pill's whole second function is one. Absent from older dumps, and
        # absent means none.
        self.emit_hold = fields.get("emit_hold") or ""
        self.drag = bool(fields.get("drag"))   # its action is the finger's (UI-57)
        # "child" for a scrolling container that settles on a child boundary.
        self.snap = fields.get("snap") or ""
        # "screen" or "top": which of the display's layers this widget is on.
        # The top layer holds the system chrome and a document's overlays;
        # everything on it is in front of everything on the screen, which
        # the hit model already knew from root order. What it did not know is
        # *whose* widget it hit - see `chrome` and `overlay`.
        self.layer = fields.get("layer") or "screen"

    def _read_look(self, fields):
        # What this node's text is drawn in and what it is drawn ON, as
        # "#rrggbb". The second is not a property of the node - LVGL's
        # background is transparent by default, so the ground under a label is
        # the nearest ancestor that actually paints - which is why the producer
        # resolves it (lumilang_dump.c) rather than the consumer guessing. A dump
        # from before the token model carries neither, and check_contrast has
        # nothing to say about it rather than failing every old fixture.
        # @req UI-11
        self.fg, self.bg = fields.get("fg") or "", fields.get("bg") or ""  # namecheck: ok dump field, TREEDUMP.md
        self.bg2 = fields.get("bg2", "")   # far end of a `bg_to` ramp, "" if flat  # namecheck: ok dump field, TREEDUMP.md
        # Which of the six type roles this node's text is in. Reported rather
        # than inferred from the box: a contrast floor is stated per role and
        # the boundary between "body" and "large" is a font size, which no
        # laid-out rectangle carries. "" for a dump that predates the roles,
        # and check_contrast falls back to the box height for those.
        self.font = fields.get("font") or ""

    def _read_virtual(self, fields):
        # --- lazy realisation ------------------------------------ @req UI-15
        # A virtualised container builds the items its viewport shows plus a
        # margin, and rebinds them as the viewport moves. Everything below is
        # "" or 0 for a node that is not one, so a pinned dump computes what
        # it always did and `virt` is the one field that switches any of it on.
        # `virt` is about what the viewport *shows*, not how it moves: "scroll"
        # slides and "page" jumps, under one realisation rule.
        self.virt = fields.get("virt") or ""            # "" | "scroll" | "page"  # namecheck: ok dump field, TREEDUMP.md
        # N, the logical item count, and whether the producer said it at all:
        # `items: 0` is an empty list, an ordinary state before the first scan
        # answers; no `items` key is a producer that did not disclose, and only
        # that is a fault. `offset` below draws the same distinction. @req UI-15
        self.items_stated = fields.get("items") is not None
        self.items = int(fields.get("items", 0))
        # The realised window: items [real_first, real_first + real_n).
        # Two scalars rather than a pair, because every off-by-one this format
        # could have is an argument about whether a range's end is inclusive.
        self.real_first = int(fields.get("real_first", 0))
        self.real_n = int(fields.get("real_n", 0))  # namecheck: ok dump field, TREEDUMP.md
        # What the viewport actually shows. Not derivable from the window and
        # the margin at the two ends - at offset 0 there is no margin above -
        # and the two ends are exactly what gets graded, so it is reported.
        self.view_first = int(fields.get("view_first", 0))
        self.view_n = int(fields.get("view_n", 0))  # namecheck: ok dump field, TREEDUMP.md
        # Items realised either side of the viewport so that a row is built
        # before it is needed rather than during the frame that reveals it.
        self.margin = int(fields.get("margin", 0))
        # Where the viewport is, and how far it goes: pixels for "scroll",
        # page index for "page". `None` means the producer did not say, which
        # `check_virtualised` reports - a dump that cannot state its own
        # offset describes a picture nobody can reproduce.
        self.offset = fields.get("offset", None)
        self.offset_max = fields.get("offset_max", None)
        # On a realised item's root: which logical item it is showing. The
        # *logical* index, never the slot - a recycled object changes item and
        # its name changes with it, or an @@FEV names a row that has moved.
        self.item = fields.get("item", None)
        # The LVGL states this node is in: "pressed", "focused", "checked".
        # Absent means none, which is what every older dump means. It is here
        # for one reason: the failure mode of recycling is a row that comes
        # back still looking pressed, or a focus ring left on whatever took
        # the object next, and neither is visible in any coordinate.
        self.state = list(fields.get("state") or [])

    @property
    def root(self):
        w = self
        while w.parent is not None:
            w = w.parent
        return w

    @property
    def is_scrim(self):
        """A document layer's scrim (lumilang.c names it `<layer>.scrim`): the
        modal ground, clickable so presses stop at it, a target only when
        the layer dismisses on tap-outside."""
        return self.overlay and self.name.endswith(".scrim")

    @property
    def is_sheet(self):
        """A document layer's sheet (`<layer>.sheet`): clickable so a press
        on its padding stops at it instead of reaching the scrim, which on
        a tap-outside layer would dismiss the sheet from inside it."""
        return self.overlay and self.name.endswith(".sheet")

    @property
    def holder(self):
        """The top-layer holder this widget lives in - the child of the top
        layer itself - or None on the screen. lv_layer_top() is dumped as a
        nameless root of its own, so the holder is one below it, not the
        root: the first version compared the root's name and never found a
        `sys_*` in a real dump, only in the hand-typed fixtures."""
        if self.layer != "top":
            return None
        w = self
        while w.parent is not None and w.parent.parent is not None:
            w = w.parent
        return w if w.parent is not None else None

    @property
    def chrome(self):
        """Part of the system's own navigation - the button bar or the edge
        pill (navbar.c), in a system layer named `sys_*`. An app target
        under it is covered by something the app did not draw and cannot
        move, which is a finding against the app's layout."""
        h = self.holder
        return h is not None and h.name.startswith("sys_")

    @property
    def overlay(self):
        """On the top layer and not the system's: a document layer (SPEC.md
        section 11) or the settings sheet. What it covers is blocked for as
        long as it is up, which is what a modal is for, and not a fault."""
        return self.holder is not None and not self.chrome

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
        if self.hidden or not self.enabled or not self.clickable or self.off_glass:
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
        return self.live and bool(self.emit or self.emit_change or self.emit_hold or self.drag)

    @property
    def shaped(self):
        return bool(self.hit or self.outline)

    def hit_at(self, x, y):
        """Whether a press at panel pixel (x, y), inside the box, lands on this node: the whole box unless it is shaped."""
        if self.outline:
            return uihit.outline_contains(self.outline, x - self.x, y - self.y, 0)
        return not self.hit or uihit.contains(self.hit, self.w, self.h, x - self.x, y - self.y)

    def area(self, panel):
        """The touchable area as a uihit.Region, clipped to what is on the glass: a shape, its pad round it, or the rectangle."""
        vx, vy, vw, vh = self.visible_rect(panel)
        on = lambda x, y: vx <= x < vx + vw and vy <= y < vy + vh   # noqa: E731
        if self.outline:
            on = lambda x, y: 0 <= x < panel.w and 0 <= y < panel.h   # noqa: E731  a pad reaches past its parent's box
            p = self.pad
            return uihit.Region((self.x - p, self.y - p, self.x + self.w + p, self.y + self.h + p),
                                lambda x, y: on(x, y) and uihit.outline_contains(self.outline, x - self.x, y - self.y, p))
        if self.hit:
            return uihit.Region((self.x, self.y, self.x + self.w, self.y + self.h), lambda x, y: on(x, y) and self.hit_at(x, y))
        return uihit.Region((vx, vy, vx + vw, vy + vh), on)

    def region(self, panel):
        """What a finger can touch of this node on the glass, as convex polygons: the visible rectangle, or the shape in it."""
        vx, vy, vw, vh = self.visible_rect(panel)
        box = uihit.rect_poly(vx, vy, vw, vh)
        if not self.hit:
            return [box]
        return [c for c in (uihit.clip(p, box) for p in uihit.polygons(self.hit, self.x, self.y, self.w, self.h)) if len(c) >= 3]

    def pole(self, panel):
        """(x, y, diameter): the pixel at the heart of the widest disc the touchable area holds, and that disc's width in px."""
        if self._pole is None:
            p = self.pad if self.outline else 0
            has = self.area(panel).has if self.outline else None
            rect = (0, 0, panel.w, panel.h) if self.outline else self.reachable_rect(panel)
            self._pole = (uihit.pole_of(has, self.x - p, self.y - p, self.w + 2 * p, self.h + 2 * p, rect) if has
                          else uihit.pole(self.hit, self.x, self.y, self.w, self.h, rect))
        return self._pole

    def anchor(self, panel):
        """A pixel a person aims at: the middle of the visible rectangle, or the heart of the shape (a U's middle is its notch)."""
        if not self.shaped:
            vx, vy, vw, vh = self.visible_rect(panel)
            return vx + vw // 2, vy + vh // 2
        return self.pole(panel)[:2]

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

    def reachable_rect(self, panel):
        """The rect a drag could bring onto the glass — the size to grade.

        `visible_rect` is what is on the glass now, and for a pinned layout
        that is also everything there will ever be. Inside a scrolling
        container it is not: a row half over the fold is a whole row that
        happens to be half shown, and grading it at its clipped height would
        fail a correct screen for the crime of not being scrolled to the top.

        So on an axis an ancestor scrolls, the widget is clipped to that
        ancestor's *size* rather than to its position — it can be anywhere
        inside, but never larger than the viewport. A row taller than the
        container it scrolls in really is unshowable, and comes out short here
        the way it deserves to.
        """
        x1, y1, x2, y2 = self.x, self.y, self.x + self.w, self.y + self.h
        set_x = set_y = False
        a = self.parent
        while a is not None:
            # A scrolling ancestor settles its axis and every ancestor above
            # it stops mattering on that axis. The drag moves the widget
            # inside the viewport, and the viewport is already inside
            # everything further out - so the box that bounds what a drag can
            # show is this one, not the screen. Getting this wrong reads a row
            # near the bottom of a list as 29 px tall, because the *outer*
            # column's edge was applied to a widget that will never be there.
            if not set_x:
                if "x" in a.scroll:
                    x2, set_x = x1 + min(x2 - x1, a.w), True
                else:
                    x1, x2 = max(x1, a.x), min(x2, a.x + a.w)
            if not set_y:
                if "y" in a.scroll:
                    y2, set_y = y1 + min(y2 - y1, a.h), True
                else:
                    y1, y2 = max(y1, a.y), min(y2, a.y + a.h)
            a = a.parent
        if not set_x:
            x1, x2 = max(x1, 0), min(x2, panel.w)
        if not set_y:
            y1, y2 = max(y1, 0), min(y2, panel.h)
        return (x1, y1, max(0, x2 - x1), max(0, y2 - y1))

    def scrolled_under(self):
        """The scrolling ancestor whose box this widget is outside, or None.

        The one fact no geometry carries. A widget outside the box of a
        container that cannot scroll is clipped — TOUCH.md rule 16, an error,
        content the panel will never show. A widget outside the box of one
        that can is *below the fold*: it is one drag from the glass, which is
        a different finding with a different fix, and telling the two apart is
        the whole reason the dump reports `scroll`.
        """
        a = self.parent
        while a is not None:
            if a.scroll:
                out_y = self.y < a.y or self.y + self.h > a.y + a.h
                out_x = self.x < a.x or self.x + self.w > a.x + a.w
                if (out_y and "y" in a.scroll) or (out_x and "x" in a.scroll):
                    return a
            a = a.parent
        return None

    @property
    def realiser(self):
        """The virtualised container whose item this widget is part of.

        None for everything on a pinned screen. What it gates is the half of
        the grading split that has to *stop* happening: a rule about the item
        template is answered once, against the template, and running it again
        on each realised copy establishes the same thing once per row.
        @req UI-15
        """
        a = self.parent
        while a is not None:
            if a.virt:
                return a
            a = a.parent
        return None

    @property
    def item_root(self):
        """This widget's realised item root, or None - the node carrying
        `item`, which is the template's root object as bound for one item."""
        w = self
        while w is not None:
            if w.item is not None and w.parent is not None and w.parent.virt:
                return w
            w = w.parent
        return None

    def hands_drag_to(self, other):
        """A tap-only target drawn over drag target `other`, not its container: a press that moves is `other`'s (UI-57)."""
        return other.drag and not self.drag and self.target and self.index > other.index and not self.is_ancestor_of(other)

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
        # The navigation setting the dump was made under: `buttons` puts an opaque
        # bar across the bottom and insets every document by it; `edge` puts one
        # pill at the bottom edge and insets nothing; `gesture` draws nothing. Bar
        # and pill are top-layer widgets under a `sys_nav` root, so the hit model
        # covers what they cover. A target in the bar's rectangle is not clipped,
        # it is behind a button, and the fold of a scrolling view is above the bar.
        self.nav = d.get("nav", "gesture")
        self.bar = int(d.get("bar", 0))
        # Which of the token model's answers these pixels came out of. The same
        # document passes in hearth-dark and can fail in hearth-night, so a
        # contrast finding that does not say which theme it is about is not
        # actionable. Absent in a dump from before the model, which is the
        # signal check_contrast uses to stay quiet. @req UI-11
        self.theme = d.get("theme", "")
        self.mode = d.get("mode", "")
        self.display = d.get("display", "colour")
        self.seed = d.get("seed", "")
        # The edge swipes the document claimed from back and home, direction
        # to verb. Absent in a dump from before UI-53: nothing claimed.
        self.swipe = dict(d.get("swipe") or {})

    @property
    def viewport_h(self):
        """The height a document actually gets: the glass less the bar."""
        return self.h - self.bar

    def px(self, mm):
        """Millimetres to device pixels, rounded up, as lumilang.c rounds them.

        The two have to agree, and they have to agree *deliberately*. They
        used to agree by both rounding to nearest, which meant they were both
        wrong in the same direction: 7 mm at 165 dpi is 45.47 px, both made it
        45, and 45 px at 165 dpi is 6.93 mm. A document asked for the floor,
        got less than the floor, and the checker said the floor was met. Two
        halves of one guide agreeing on a wrong answer is worse than either
        being wrong alone, because it produces a green run.

        A minimum rounds up. The 0.05 px tolerance is what stops that being
        pedantic: 7 mm at 167 dpi is 46.02 px, and calling 46 a violation over
        two hundredths of a pixel would be arithmetic rather than touch. With
        it, this reproduces TOUCH.md rule 1's table exactly, and
        test_uicheck.py asserts that against the table itself.

        Exact, as lumilang.c's mm_milli_px() is: in floats a length landing on
        the slack itself (1.27 mm at 61 dpi, 3.05 px) rounded either way.
        """
        raw = Fraction(str(mm)) * self.dpi / Fraction("25.4")
        down = int(raw)
        return down if raw - down <= Fraction(str(TOUCH["round_slack_px"])) else down + 1

    def mm(self, px):
        return px * 25.4 / self.dpi


# How many items either side of the viewport a virtualised container realises,
# so a row is built before the frame that reveals it. One row, a named constant
# because the number is a measurement and belongs beside it: realisation cost is
# not yet measured (the renderer half of UI-15, issue #52, can time it), so this
# is a stated starting point, not a justified one. `lumilang/engine/lumilang.c` must
# define LUMILANG_LAZY_MARGIN_ROWS to the same number, and `lumilang.schema.json`'s
# default for `each.margin` is asserted equal to it in `test_uicheck.py`.  @req UI-15
LAZY_MARGIN_ROWS = 1


def _link(widgets):
    """Parents from the depth column, for a pre-order walk in z-order.

    This works only because the dump is a pre-order walk with children in
    z-order, which is a property of the producer rather than of the format and
    is therefore written down in TREEDUMP.md. Factored out because a template
    block is the same walk, at its own origin.
    """
    stack = []
    for w in widgets:
        del stack[w.depth:]
        w.parent = stack[-1] if stack else None
        stack.append(w)
    return widgets


def _grips(widgets, panel):
    """A clickable child of a drag node with no action of its own bubbles its press to the drag (UI-57): it is the
    drag's grip, a drag target where it is drawn. A shaped drag node with none of its shape on the glass but a grip
    is pressed through its grips alone, so it is not graded as a target of its own."""
    for w in widgets:
        a = _drag_above(w)
        if a is not None and w.clickable and not (w.emit or w.emit_change or w.emit_hold or w.drag):
            w.drag, w.grip = True, a.grip or a
    for g in {w.grip for w in widgets} - {None}:
        g.off_glass = bool(g.hit) and not g.region(panel)


def _drag_above(w):
    a = w.parent
    while a is not None and not a.drag:
        a = a.parent
    return a


def _shape_area(w, rect):
    """The px² of a shaped node's pieces inside `rect` (x, y, w, h); overlapping pieces count twice, alike everywhere."""
    return uihit.overlap_area(uihit.polygons(w.hit, w.x, w.y, w.w, w.h), [uihit.rect_poly(*rect)])


def _lost(w, visible):
    """px² of a target off the glass: its hit shape's (UI-88), else its box's (a polygon's outline too)."""
    if not w.hit:
        return w.w * w.h - visible[2] * visible[3]
    return round(_shape_area(w, w.rect) - _shape_area(w, visible))


class Template:
    """One virtualised container's item, laid out once and graded once.

    The answer to the question the issue said to settle first. If a dump
    carries only the realised nodes then it describes a *window* rather than a
    list, and a per-item rule - a touch target's size, a contrast pair, a verb,
    a caption that does not fit - would be checked for the six rows on the
    glass and not for the forty in the state.

    The alternative was to dump the whole logical list with a realised flag,
    and it was rejected for the reason the feature exists: it means laying out
    N items in order to check them, which is most of the cost being removed.

    So the dump carries the template once, laid out, at its own origin - and
    the per-item rules are answered here instead of once per realised copy.
    The rules that are *not* answered here are the ones that are about where
    the item is rather than what it is: clipping, the safe inset, the system
    bar, the curve of a round panel. Those are graded on the realised window,
    at the two offsets where an item can be somewhere it should not be - the
    top of the list and the bottom of it. Template plus extremes: three cheap
    checks that cover what grading all N would.  @req UI-15
    """

    def __init__(self, d):
        self.of = d.get("of", "")
        # Which logical item was laid out to produce it. Reported rather than
        # assumed, because a template's bindings differ per item - a `lit` row
        # and a `dim` row are the same template with different styles - and a
        # reader is owed the knowledge of which one they are looking at.
        self.item = d.get("item", None)
        self.raw = list(d.get("widgets", []))

    def screen(self, panel, box):
        """A Screen holding just this template, on a synthetic panel.

        The synthetic panel carries the real one's density, theme and size
        classes - the inputs to every per-item rule - on a glass the size of
        the container's viewport, with no system bar, no gesture strips and no
        curve. Every one of those omissions is deliberate: they are the
        position-dependent facts, and grading them here would grade them
        against a position the template does not have.

        A synthetic root is prepended so the sub-screen has the same shape as
        a real one - a root at depth 0 whose child is the item. Without it the
        item root *is* the root, and two checks that skip the screen object
        (`check_inert_clickable`, `check_content_overflow`) would skip the
        thing they were pointed at.
        """
        w, h = box
        p = {"w": w, "h": h, "dpi": panel.dpi, "shape": "rect",
             "classes": panel.classes, "safe": 0, "nav": "gesture", "bar": 0,
             "theme": panel.theme, "mode": panel.mode,
             "display": panel.display, "seed": panel.seed}
        root = {"name": f"{self.of}#template", "type": "obj", "depth": 0,
                "x": 0, "y": 0, "w": w, "h": h, "text": "", "hidden": False,
                "clickable": False, "enabled": True, "emit": "",
                "emit_change": "", "scroll": "", "scrollbar": False}
        kids = [dict(d, depth=int(d.get("depth", 0)) + 1) for d in self.raw]
        return Screen({"panel": p, "widgets": [root] + kids})


def _widget(d, index):
    w = Widget(d, index)
    w.hit = d.get("hit", [])
    w.outline, w.pad = d.get("outline", []), d.get("pad", 0)
    return w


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
        self.widgets = _link([_widget(d, i)
                              for i, d in enumerate(dump["widgets"])])
        _grips(self.widgets, self.panel)
        # The item template of every virtualised container on this screen,
        # laid out once at its own origin. Empty for every pinned screen and
        # for every dump written before UI-15, which is what keeps those
        # computing exactly what they computed before.  @req UI-15
        self.templates = [Template(t) for t in dump.get("templates", [])]
        self.routes = dump.get("routes") or {}

    @property
    def targets(self):
        return [w for w in self.widgets if w.target]

    @property
    def on_glass(self):
        """Targets a finger can reach without scrolling anything first.

        Every check about what happens *now* — what a contact patch hits, what
        two neighbours do to each other — is about these. A target below a
        fold has no position on the glass to compare anything against, and
        scoring one produces findings about a place nobody is looking.
        """
        out = []
        for w in self.targets:
            _, _, vw, vh = w.visible_rect(self.panel)
            if vw > 0 and vh > 0:
                out.append(w)
        return out

    def folded(self, w):
        """Entirely below a fold: nothing of it is on the glass, and a
        scrolling ancestor is why.

        Partly over the fold is deliberately not this. A row half shown at the
        bottom of a list is the affordance rather than a fault — it is the
        thing that tells a person the list continues — so it stays a target
        like any other and is graded like one.
        """
        _, _, vw, vh = w.visible_rect(self.panel)
        return (vw <= 0 or vh <= 0) and w.scrolled_under() is not None

    @property
    def blockers(self):
        return [w for w in self.widgets if w.live and not w.target]

    @property
    def chrome_rects(self):
        """The rectangles the system navigation occupies, as drawn now."""
        out = []
        for w in self.widgets:
            if w.chrome and not w.hidden and w.holder is w:
                out.append(w.visible_rect(self.panel))
        return [r for r in out if r[2] > 0 and r[3] > 0]

    def children(self, w):
        return [c for c in self.widgets if c.parent is w]

    def roots(self):
        return [c for c in self.widgets if c.parent is None]

    def viewport_box(self, name):
        """The size of a named container's viewport - the glass an item of it
        gets. The template is graded inside this rather than inside the panel,
        because an item wider than its own list is a fault the template can
        have and the panel cannot see.  @req UI-15"""
        for w in self.widgets:
            if w.name == name:
                return (w.w, w.h)
        return (self.panel.w, self.panel.viewport_h)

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
                return hit if not hit.target else self._owner(hit, x, y)
        return None

    def _owner(self, top, x, y):
        """The target that owns a press at (x, y) once `top`, the topmost one, is known (UI-57).

        Among the targets whose drawn area holds the point and that are of the topmost one's kind, drag or
        tap-only, the nearest box centre; a node holding another of them loses to it, and a tie goes to the
        one drawn later. The rest lose the press; a tap-only owner hands a moving press to the drag node below.
        """
        layer = bool(top.chrome or top.overlay)
        pool = [t for t in self.targets if t.drag == top.drag and bool(t.chrome or t.overlay) == layer
                and not t.hidden and t.hit_at(x, y)
                and t.visible_rect(self.panel)[0] <= x < t.visible_rect(self.panel)[0] + t.visible_rect(self.panel)[2]
                and t.visible_rect(self.panel)[1] <= y < t.visible_rect(self.panel)[1] + t.visible_rect(self.panel)[3]]
        pool = [t for t in pool if not any(t.is_ancestor_of(o) for o in pool)]
        if not pool:
            return top
        return min(pool, key=lambda t: ((2 * x - 2 * t.x - t.w) ** 2 + (2 * y - 2 * t.y - t.h) ** 2, -t.index))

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
        return w if (w.clickable and w.enabled and w.hit_at(x, y)) else None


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
    widgets, templates, cur_tmpl = [], [], None
    for line in lines:
        line = line.strip()
        if line.startswith("@@W "):
            widgets.append(json.loads(line[4:]))
        elif line.startswith("@@TEMPLATE "):
            cur_tmpl = json.loads(line[11:])
            cur_tmpl["widgets"] = []
            templates.append(cur_tmpl)
        elif line.startswith("@@TW "):
            if cur_tmpl is not None:
                cur_tmpl["widgets"].append(json.loads(line[5:]))
    return Screen({"panel": panel, "widgets": widgets, "templates": templates})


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


def check_size_floor(screen, floor_millimetres=None):
    """TOUCH.md rule 1: a target is at least touch.json's min_target_mm (6) on the glass."""
    floor_millimetres = float(TOUCH["min_target_mm"]) if floor_millimetres is None else floor_millimetres
    out = []
    floor = screen.panel.px(floor_millimetres)
    for target in screen.targets:
        if target.realiser is not None:
            continue        # graded once against the template. @req UI-15
        # The rect a drag can bring onto the glass, not the rect on it now.
        # Inside a scrolling container these differ, and grading the second
        # fails a correct row for being scrolled halfway past.
        _, _, visible_width, visible_height = target.reachable_rect(screen.panel)
        # A shaped target is measured by the widest disc it holds (UI-88): the same number as the short side of a
        # rectangle, and a star's thin arm adds nothing to it.
        small = target.pole(screen.panel)[2] if target.shaped else min(visible_width, visible_height)
        if small >= floor:
            continue
        got = screen.panel.mm(small)
        message = (f"{visible_width}x{visible_height} px is {got:.1f} mm on its short side; the floor is "
               f"{floor_millimetres} mm ({floor} px at {screen.panel.dpi} dpi)")
        if target.shaped:
            message = (f"the widest disc its hit shape holds is {small:.0f} px, {got:.1f} mm; the floor is "
                   f"{floor_millimetres} mm ({floor} px at {screen.panel.dpi} dpi)")
        if target.outline:
            # A polygon has no default pad (UI-88): a warning that names the size and the way out, not an error.
            out.append(Finding("advice", "TOUCH-1", target.name,
                               message.replace("hit shape", "outline") + "; give it `zone.pad` (`drag.zone.pad` on a drag) to grow it"))
            continue
        if _excused(target, "TOUCH-1"):
            out.append(Finding("advice", "TOUCH-1", target.name,
                               message + f" — excused: {target.note}"))
        else:
            out.append(Finding("error", "TOUCH-1", target.name, message))
    return out


def _target_size(target, panel):
    """The size rule 1 grades, in px: the widest disc a shaped area holds, else the short side a drag can bring on."""
    if target.shaped:
        return target.pole(panel)[2]
    _, _, width, height = target.reachable_rect(panel)
    return min(width, height)


def _scroller(target):
    """The nearest ancestor that scrolls, or None."""
    box = target.parent
    while box is not None and not box.scroll:
        box = box.parent
    return box


def _square_reach(square, other, panel):
    """How far, in px, `other`'s touchable area reaches into `square` (x1, y1, x2, y2, fractional): the smaller side of the shared box; 0 when none."""
    region = other.area(panel)
    x1, y1 = max(square[0], region.bbox[0]), max(square[1], region.bbox[1])
    x2, y2 = min(square[2], region.bbox[2]), min(square[3], region.bbox[3])
    if x1 >= x2 or y1 >= y2:
        return 0
    pixels = (math.floor(square[0]), math.floor(square[1]), math.ceil(square[2]), math.ceil(square[3]))
    if other.shaped and not uihit.raster_overlap(uihit.Region(pixels, lambda x, y: True), region):
        return 0
    return min(x2 - x1, y2 - y1)


def check_clear_square(screen):
    """TOUCH.md rule 1: a target from min_target_mm (6) to clear_square_mm (7) keeps a 7 mm square, centred on it, clear of every other target's hit area; advice for a polygon, as its size is."""
    out = []
    panel = screen.panel
    floor, side = panel.px(float(TOUCH["min_target_mm"])), panel.px(float(TOUCH["clear_square_mm"]))
    acts = screen.on_glass
    for target in acts:
        small = _target_size(target, panel)
        if not floor <= small < side:
            continue
        if target.shaped:
            x, y = (value + 0.5 for value in target.pole(panel)[:2])   # the middle of the pole's pixel
        else:
            left, top, width, height = target.reachable_rect(panel)   # the whole row, not what the fold leaves of it
            x, y = left + width / 2, top + height / 2
        square = (x - side / 2, y - side / 2, x + side / 2, y + side / 2)
        scroller = _scroller(target)
        for other in acts:
            if other is target or target.is_ancestor_of(other) or other.is_ancestor_of(target):
                continue
            if target.hands_drag_to(other) or other.hands_drag_to(target):
                continue                      # a key drawn over a drag shares its pixels on purpose (UI-57)
            if (target.chrome or target.overlay) != (other.chrome or other.overlay) or target.is_scrim or other.is_scrim:
                continue                      # a layer or a scrim decides that press, as in check_overlap
            room = square
            if scroller and not scroller.is_ancestor_of(other):   # no drag brings the target past its viewport
                room = (max(square[0], scroller.x), max(square[1], scroller.y), min(square[2], scroller.x + scroller.w), min(square[3], scroller.y + scroller.h))
            reach = _square_reach(room, other, panel)
            if not reach:
                continue
            message = (f"{other.name or '?'} reaches {math.ceil(panel.mm(reach) * 100) / 100:.2f} mm ({math.ceil(reach)} px) into the "
                       f"{TOUCH['clear_square_mm']} mm square ({side} px) around it, which is {panel.mm(small):.1f} mm; "
                       f"a target under {TOUCH['clear_square_mm']} mm keeps that square clear of other targets")
            excused = _excused(target, "TOUCH-1")
            out.append(Finding("advice" if excused or target.outline else "error", "TOUCH-1/room", target.name,
                               message + (f" — excused: {target.note}" if excused else "")))
    return out


def _shared(s, a, b):
    """Pixels two targets' touchable areas share: rectangles, convex hit pieces or polygon outlines (UI-88)."""
    if a.outline or b.outline:
        return uihit.raster_overlap(a.area(s.panel), b.area(s.panel))
    if a.shaped or b.shaped:
        return uihit.overlap_area(a.region(s.panel), b.region(s.panel))
    return _inter(a.visible_rect(s.panel), b.visible_rect(s.panel))


def _distance(s, a, b):
    """The shortest distance between two targets' touchable areas, in the same terms."""
    if a.outline or b.outline:
        return uihit.raster_gap(a.area(s.panel), b.area(s.panel))
    if a.shaped or b.shaped:
        return uihit.gap(a.region(s.panel), b.region(s.panel))
    return _gap(a.visible_rect(s.panel), b.visible_rect(s.panel))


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
            if (a.chrome or a.overlay) != (b.chrome or b.overlay):
                # One is on the top layer and one is not: which fires is not
                # document order, it is the layer, and the top one wins every
                # time. check_reachable and check_covered_by_chrome report
                # that in words that say so.
                continue
            if a.is_scrim or b.is_scrim:
                # A tap-outside scrim is a target that spans the glass, and
                # the sheet sits on it by construction; the sheet's keys are
                # in front of it by z-order, which here is not chance.
                continue
            area = _shared(s, a, b)
            if area > 0:
                out.append(_overlap_finding(a, b, area))
    return out


def _overlap_finding(a, b, area):
    """What an overlap of two targets means under UI-57: both are well defined but a finger may not get the one it aimed at.

    A tap-only node drawn over a drag node: a tap is the tap node's, a press that moves is handed to the drag node (advice).
    Two nodes of one kind: the nearer centre owns the press, a tie the one drawn later (advice). A drag node drawn over a
    tap-only one keeps every press, so the overlapped part of the tap node cannot be tapped (error).
    """
    lo, hi = sorted((a, b), key=lambda t: t.index)   # hi is drawn later, so on top
    nb, nlo, nhi = (t.name or "?" for t in (b, lo, hi))
    head = f"overlaps {nb} by {area} px²; "
    if hi.drag and not lo.drag:
        return Finding("error", "TOUCH-2", a.name or "?", head + f"{nhi} has a drag and is drawn over {nlo}, so it keeps "
                       f"every press there and {nlo} cannot be tapped in the overlap")
    if lo.drag != hi.drag:
        return Finding("advice", "TOUCH-2", a.name or "?", head + f"a tap there is {nhi}'s, a press that moves past the "
                       f"slop is handed to {nlo}'s drag")
    return Finding("advice", "TOUCH-2", a.name or "?", head + "a press goes to the nearer centre, a tie to "
                   f"{nhi}, so a finger near the middle gets either one")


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
        if s.folded(w):
            # Not on the glass, and that is not this check's finding: it is
            # below a fold, it is one drag away, and check_below_fold says so
            # in the words that fit. Reporting it here as "absent from the
            # glass" would be true of the pixels and wrong about the screen.
            continue
        vx, vy, vw, vh = w.visible_rect(s.panel)
        if vw <= 0 or vh <= 0:
            out.append(Finding("error", "TOUCH-2", w.name or "?",
                               "clipped to nothing: on screen in the tree, "
                               "absent from the glass"))
            continue
        hit = s.resolve(*w.anchor(s.panel))
        if hit is w:
            continue
        out.append(_blocked_finding(s, w, hit))
    return out


def _blocked_finding(screen, widget, hit):
    """Why a press at the centre of `widget` reaches `hit` (or nothing) and not `widget`."""
    name = widget.name or "?"
    if hit is None:
        return Finding("error", "TOUCH-2", name, "a press at its own centre reaches nothing")
    if not hit.target:
        return Finding("error", "TOUCH-2", name,
                       f"{hit.name or hit.type} is clickable, has no "
                       f"action of its own, and sits in front of this: "
                       f"the press lands, the widget highlights, and "
                       f"nothing happens")
    if hit.chrome and not widget.chrome:
        # The system's navigation sits in front of it. The bar is opaque
        # and never moves; the pill is small, but what is under it is
        # under it in every document on the panel. Either way the fix is
        # in the app's layout, and check_covered_by_chrome says which
        # mode did it.
        return Finding("error", "TOUCH-22", name,
                       f"covered by the system navigation "
                       f"({hit.name}) in `{screen.panel.nav}` mode: a press "
                       f"at its centre goes to the system, not the app")
    if hit.overlay and not widget.overlay:
        # A layer is up and this is under it. That is the layer working:
        # a modal's scrim exists to take these presses. Advice, so the
        # reviewer sees what the layer blocks; not an error, because the
        # same document with the layer hidden has no finding here.
        return Finding("advice", "TOUCH-2", name,
                       f"blocked while the overlay ({hit.holder.name or 'layer'}) "
                       f"is up: a press at its centre reaches the scrim")
    if hit.hands_drag_to(widget):
        # UI-57: a drag from there is handed to it; only a tap at its centre is the other node's.
        return Finding("advice", "TOUCH-2", name,
                       f"a tap at its own centre operates {hit.name or hit.type}, drawn over it; "
                       f"a press that moves from there is handed to this drag")
    return Finding("error", "TOUCH-2", name,
                   f"a press at its own centre operates "
                   f"{hit.name or hit.type}, not it")


def check_covered_by_chrome(s):
    # @req UI-6
    """TOUCH.md rule 22: nothing of the app's under the system navigation.

    In `buttons` mode the renderer insets every document by the bar, so a
    target can only end up under it by bleeding or by overflowing. In `edge`
    mode nothing is inset - the pill is small, and a full-width inset for a
    12 mm tab would waste the bottom of every screen - so the pill covers
    whatever the document put at the bottom centre. The Thermostat's
    backlight slider is the first casualty: fine in gesture mode, half under
    the pill in edge mode. A document has to be checked in every mode the
    device can be in, and this is the finding that makes the edge run mean
    something.

    Any overlap is reported: the centre case is check_reachable's error, in
    the words of a press that went to the wrong owner, and this check adds
    the partial case - a target the pill takes a corner of is one a finger
    aimed at that corner loses. Advice, since the centre still works; the
    centre-gone case is left to check_reachable rather than reported twice.
    """
    out = []
    rects = s.chrome_rects
    if not rects:
        return out
    for w in s.on_glass:
        if w.chrome or w.overlay:
            continue
        vx, vy, vw, vh = w.visible_rect(s.panel)
        for cx, cy, cw, ch in rects:
            area = _inter((vx, vy, vw, vh), (cx, cy, cw, ch))
            if area <= 0:
                continue
            centre_gone = cx <= vx + vw // 2 < cx + cw and cy <= vy + vh // 2 < cy + ch
            if centre_gone:
                break
            frac = area / max(1, vw * vh)
            out.append(Finding("advice", "TOUCH-22", w.name or "?",
                               f"{int(frac * 100)}% under the system navigation "
                               f"in `{s.panel.nav}` mode: a press at that "
                               f"part of it goes to the system"))
            break
    return out


def check_inert_clickable(s):
    """TOUCH.md rule 2: a container that does not act must not be clickable.

    lumilang.c strips CLICKABLE from every container and puts it back only for a
    node carrying an `on` and for a scrolling one, which LVGL scrolls only
    from a press it takes, so a document cannot produce one of these today.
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
        if b.realiser is not None:
            continue        # graded once against the template. @req UI-15
        if b.scroll:
            continue        # takes a press so a drag on its content scrolls it. @req UI-5
        if b.is_scrim or b.is_sheet:
            # A layer's scrim with no tap-outside dismissal: clickable so the
            # press stops there instead of reaching the app, and that is its
            # whole job. The layer's own way out is lumilangcheck's to insist on.
            # The sheet likewise: clickable so a press beside a key stays in
            # the sheet rather than dismissing it through the scrim.
            continue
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
        pts = _disc(*w.anchor(s.panel), r)
        wrong, miss = _spread_outcome(s, w, pts)
        n = len(pts)
        if wrong:
            out.append(_misfire_finding(w, wrong, n, finger_mm, misfire_frac))
        frac = miss / n
        reached = s.resolve(*w.anchor(s.panel)) is w
        if frac > miss_advice and not wrong and reached:
            out.append(Finding("advice", "TOUCH-1", w.name or "?",
                               f"{frac:.0%} of an {finger_mm:.0f} mm contact "
                               f"falls outside it; a mis-aim costs a repeat"))
    return out


def _spread_outcome(screen, widget, points):
    """What each aim in `points` reaches instead of `widget`: ({name: count} of the wrong targets, count of misses)."""
    wrong, miss = {}, 0
    for (point_x, point_y) in points:
        hit = screen.resolve(point_x, point_y)
        if hit is widget:
            continue
        if hit is not None and (hit.chrome or hit.overlay) != (widget.chrome or widget.overlay):
            # Across the layer boundary: the system's bar or a modal's
            # scrim in the spread of an app target, or the app showing
            # through beside a bar key. The bar covering an app target is
            # TOUCH-22's finding and a scrim covering one is the modal
            # doing its job; either counted here would put a second
            # finding, in the wrong words, on every screen in buttons
            # mode. Neither wrong nor a miss: not this check's.
            continue
        if hit is not None and hit.hands_drag_to(widget):
            # A tap-only node drawn over a drag node hands the drag it was aimed with to it (UI-57): the aim
            # is not a misfire, and check_overlap says the two share pixels.
            continue
        if hit is None or hit.is_ancestor_of(widget) or not hit.target:
            # Falling through to the container the target sits in — or to
            # the screen, which LVGL leaves clickable — is a miss and not a
            # wrong action. Counting those as misfires made every target on
            # every screen fail the first time these ran, which is exactly
            # how a required check gets switched off.
            miss += 1
        else:
            name = hit.name or hit.type
            wrong[name] = wrong.get(name, 0) + 1
    return wrong, miss


def _misfire_finding(widget, wrong, total, finger_millimetres, misfire_fraction):
    """The finding for an aim at the centre of `widget` that also reaches other targets."""
    worst = max(wrong.values()) / total
    who = ", ".join(f"{name} ({count * 100 // total}% of the spread)"
                    for name, count in sorted(wrong.items(), key=lambda item: -item[1]))
    message = (f"an {finger_millimetres:.0f} mm contact aimed at its centre also "
               f"reaches {who}: a mis-aim does the wrong thing, not nothing")
    level = "error" if worst >= misfire_fraction else "advice"
    if level == "error" and widget.scrolled_under() is not None:
        # A sliver at a fold depends on the scroll offset, not the document: said, never a gate.
        level = "advice"
        message += (" — a row straddling the fold: a sliver of a target "
                    "that is the right size when it is scrolled into view")
    if level == "error" and _excused(widget, "TOUCH-3"):
        level, message = "advice", message + f" — excused: {widget.note}"
    return Finding(level, "TOUCH-3", widget.name or "?", message)


def check_routes(s):
    """@req UI-37 - a side too short for the connectors meeting on it. The
    renderer spreads them evenly and touching there, which reads as one thick
    line; the fix is a wider element, fewer routes on that side, or a port
    on another side."""
    out = []
    for f in s.routes.get("short", []):
        out.append(Finding("advice", "UI-37/route", f.get("id", ""),
                           f"side {f.get('side')} is {f.get('shortfall_px')} px short for "
                           f"its {f.get('routes')} connectors - they touch there. "
                           f"Widen the element, move a route to another side, or "
                           f"lower `route-gap`"))
    return out


def check_separation(screen, gap_millimetres=None):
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
    gap_millimetres = float(TOUCH["min_gap_mm"]) if gap_millimetres is None else gap_millimetres
    out = []
    need = screen.panel.px(gap_millimetres)
    acts = screen.on_glass
    close = []
    for index, first in enumerate(acts):
        for second in acts[index + 1:]:
            if first.is_ancestor_of(second) or second.is_ancestor_of(first):
                continue
            if _shared(screen, first, second) > 0:
                continue                      # check_overlap owns this one
            distance = _distance(screen, first, second)
            if distance < need:
                close.append((distance, first, second))
    if not close:
        return out
    close.sort(key=lambda c: c[0])
    distance, first, second = close[0]
    excused = all(_excused(x, "TOUCH-3") for _, x, _ in close)
    out.append(Finding("advice" if excused else "error", "TOUCH-3", "",
                       f"{len(close)} pair(s) of targets are closer than "
                       f"{gap_millimetres} mm ({need} px); the tightest is "
                       f"{first.name or '?'}/{second.name or '?'} at {distance:.0f} px "
                       f"({screen.panel.mm(distance):.1f} mm)"))
    return out


def check_onscreen(s):
    """TOUCH.md rule 16: nothing clipped at an edge, at any tested size.

    Already paid for twice in this tree — a header that overflowed and a note
    that was clipped — and both were visible in a screenshot only if somebody
    looked at the right corner of it.
    """
    out = []
    for w in s.targets:
        if w.scrolled_under() is not None:
            continue                       # check_below_fold owns this one
        vx, vy, vw, vh = w.visible_rect(s.panel)
        if (vx, vy, vw, vh) == w.rect:
            continue
        lost = _lost(w, (vx, vy, vw, vh))
        if lost < 1:
            continue
        where = "the screen" if (w.x < 0 or w.y < 0 or w.x + w.w > s.panel.w
                                 or w.y + w.h > s.panel.h) else "an ancestor"
        out.append(Finding("error", "TOUCH-16", w.name or "?",
                           f"{w.w}x{w.h} at {w.x},{w.y} is clipped by {where} "
                           f"to {vw}x{vh} ({lost} px² lost)"))
    return out


def check_below_fold(s):
    """TOUCH.md rule 20: what a scrolling view hides is a third state. @req UI-5

    Before scrolling existed a target was on the glass or it was clipped, and
    clipped meant gone: with every container pinned, content past an edge was
    content the panel would never show. That is still the right verdict for a
    pinned layout — the calculator's bottom key row really is 2 px shorter
    than it asked to be, forever — and it is the wrong one for a list, where
    the same geometry means "further down".

    So: reachable, not visible. Advice, because a list that does not fit is
    what a list is for and a checker cannot know that the ninth app is one
    somebody needs to see immediately. What it can say is how much of the
    screen is not on the screen, which is the number a person deciding
    between scrolling and a second page actually wants.

    The way out is not this check's concern any more: since rule 18 made it
    the system's, nothing an app scrolls off the fold is the thing that gets
    a person home.
    """
    out = []
    folded = [w for w in s.targets if s.folded(w)]
    if not folded:
        return out
    by_box = {}
    for w in folded:
        by_box.setdefault(id(w.scrolled_under()), []).append(w)
    for ws in by_box.values():
        box = ws[0].scrolled_under()
        out.append(Finding("advice", "TOUCH-20", box.name or box.type,
                           f"{len(ws)} target(s) are below the fold of this "
                           f"scrolling view — reachable, not visible: "
                           f"{', '.join(w.name or '?' for w in ws)}"))
    return out


def _overflow_exempt(widget, parent):
    """Whether `widget`, in `parent`, is left out of the content-overflow grade."""
    if parent is None or parent.parent is None or widget.hidden or widget.chrome or widget.overlay:
        return True
    if widget.realiser is not None:
        return True        # graded once against the template. @req UI-15
    return bool(widget.target or parent.scroll or widget.w <= 0 or widget.h <= 0)


def _runs_past(widget, parent):
    """Whether `widget` reaches outside its `parent`'s box on either axis."""
    over_x = widget.x < parent.x or widget.x + widget.w > parent.x + parent.w
    over_y = widget.y < parent.y or widget.y + widget.h > parent.y + parent.h
    return over_x or over_y


def check_content_overflow(s):
    """SPEC.md section 3's percent rule, seen from the pixels.

    A row whose children are wider than it - two 50% keys and a gap, or a
    hug label longer than the panel - does one of two things in LVGL: the
    last child runs off the row's edge, or, with the default centre
    alignment, every sibling is centred in a track wider than the row and
    the whole column shifts sideways. The first is check_onscreen's when a
    target is what is lost. This is for the rest - the label, the spacer,
    the wrapper row - because a clipped caption is not a touch fault but it
    is the tell for the layout fault under it, and the pixels are right
    there in the dump.

    Advice: a container may be meant to overflow (a marquee, a scrolling
    view is skipped outright), and the checker cannot tell which.
    """
    out = []
    for w in s.widgets:
        a = w.parent
        if _overflow_exempt(w, a) or not _runs_past(w, a):
            continue
        # A clipped label is the usual tell; a container carrying targets
        # that are themselves fine is not worth a line of its own.
        if w.type != "label" and any(w.is_ancestor_of(t) for t in s.targets):
            continue
        out.append(Finding("advice", "TOUCH-16", w.name or f"{w.type}@{w.x},{w.y}",
                           f"{w.w}x{w.h} does not fit its {a.name or a.type} "
                           f"({a.w}x{a.h}): a percent-plus-gap or a hug label "
                           f"wider than the panel; siblings shift to make room "
                           f"for it"))
    return out


def check_scroll_affordance(s):
    """TOUCH.md rule 20: a view that scrolls has to look like one. @req UI-5

    There is no hover here to reveal a scrollbar (rule 5), no wheel, no
    momentum bounce at the end of the travel, and a mounted panel gives no
    other hint that a surface moves. A person who cannot see that content
    continues does not drag experimentally to find out; they conclude the
    ninth app is not installed. This is the classic wall-panel failure and it
    is an error rather than advice, because a hidden half of a screen is
    indistinguishable from a screen that does not have it.

    Two things count as saying so, and either is enough: a scrollbar, or a
    child straddling the fold — the next row half in view, which is the older
    and better of the two because it says *what* continues as well as that
    something does.
    """
    out = []
    for box in s.widgets:
        if not box.scroll:
            continue
        kids = [w for w in s.widgets if box.is_ancestor_of(w)]
        overflows = any(w.scrolled_under() is box for w in kids)
        if not overflows:
            continue                       # nothing hidden, nothing to hint at
        if box.scrollbar:
            continue
        straddles = False
        for w in kids:
            vx, vy, vw, vh = w.visible_rect(s.panel)
            if vw > 0 and vh > 0 and (vw, vh) != (w.w, w.h):
                straddles = True
                break
        if straddles:
            continue
        out.append(Finding("error", "TOUCH-20", box.name or box.type,
                           "scrolls with no scrollbar and nothing across the "
                           "fold, so with no hover or wheel nobody finds the "
                           "hidden content. Show a scrollbar or let a row cross the fold."))
    return out


def check_round(s):
    """TOUCH.md rule 13: on a round panel the corners are not there.

    Cheap, and it catches a class of bug that otherwise waits for hardware:
    a layout that fills a bounding box puts controls in pixels the glass does
    not have, and every emulator screenshot of it looks fine because the
    emulator's framebuffer is a rectangle.

    A row scrolled entirely out of a list is not this, and used to be reported
    as it: `visible_rect` clips it to nothing somewhere off the curve, all four
    of a zero-sized rectangle's corners are the same point, and the point is
    outside the circle - so a network picker on a round panel failed on its
    fourth row, which is not on the glass at all and is one drag from being
    both on it and the right size. That is the finding `check_below_fold`
    already makes in the words that fit, and `check_reachable` skips folded
    targets for the same reason.
    """
    out = []
    if s.panel.shape != "round":
        return out
    cx, cy = s.panel.w / 2.0, s.panel.h / 2.0
    rad = min(cx, cy)
    for w in s.targets:
        # A drag reads the finger wherever the glass lets it land (UI-57).
        if s.folded(w) or w.drag:
            continue
        vx, vy, vw, vh = w.visible_rect(s.panel)
        if vw <= 0 or vh <= 0:
            # Clipped to nothing by something that is not a fold. That is a
            # finding, and check_reachable's - "on screen in the tree, absent
            # from the glass" - not a statement about corners.
            continue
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
    band = s.panel.viewport_h - px
    for w in s.on_glass:
        if w.chrome or w.is_scrim:
            continue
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

# The verbs that are the system's. An app that emits one is drawing a home
# button, and the home button is not the app's to draw.
SYSTEM_VERBS = {"home", "exit", "quit"}
# Still the app's: leaving a sub-document, closing a sheet of its own.
EXIT_VERBS = {"back", "close"}


def check_exit(s, manifest=None):
    """TOUCH.md rule 18: the way out is the system's, and an app does not @req UI-6
    draw its own.

    This check used to say the opposite - every app screen had to carry a
    visible exit - and three plugins grew a home button apiece to satisfy
    it, each in a different corner, each 7 mm of every screen spent on a
    thing the runtime already provides. The gesture strips, the button bar
    and the edge pill are the way out now, on every screen, in the same
    place, drawn by the OS in its own layer (navbar.c); what an app owes
    rule 18 is not covering them, which check_gesture_strips and
    check_covered_by_chrome grade.

    So: an app document must not emit `home`, `exit` or `quit`. A second
    home button beside the system's is not redundancy, it is two buttons
    that mean the same thing and behave differently - the app's cannot pop
    the navigation stack, cannot reach a runtime that is wedged, and stops
    working the moment the app does. `back` and `close` stay the app's: they
    move within it, and the system's back pops the same stack first.

    An error, not a warning: the three buttons this rule was written
    against are gone, and nothing else in the tree emits these. Rule 17's
    note does not excuse it - there is no layout reason to own the exit.
    """
    m = manifest or {}
    if m.get("kind") not in (None, "app"):
        return []
    out = []
    for w in s.targets:
        if w.chrome or w.overlay:
            continue                           # the system's own, or a sheet's
        for verb in (w.emit, w.emit_hold):
            # Any dotted segment, not just the first: verbs here are
            # namespaced (`open.<id>`, `sys.close`), and `nav.home` would be
            # an app naming a document "home", which is not this. @req UI-3
            parts = verb.split(".")
            if parts[0] == "nav":
                continue
            if any(part in SYSTEM_VERBS for part in parts):
                out.append(Finding("error", "TOUCH-18", w.name or "?",
                                   f"emits `{verb}`, a second home button: the "
                                   f"system's exit is already on every screen. "
                                   f"Remove it."))
    return out


SWIPE_CLAIMABLE = {"left": "back", "right": "back", "up": "home"}


def check_swipes(s):
    """TOUCH.md rules 18 and 21: what a document's `on.swipe` takes from the
    system. @req UI-53

    A claimed direction is the app's verb instead of back or home, so the
    settings sheet's Home is then the way out: said as advice. `down` is the
    pull-down and never the app's, and a swipe verb is held to rule 18 like
    any other emit - both errors.
    """
    return [f for d, verb in sorted(s.panel.swipe.items())
            for f in _swipe_findings(d, str(verb))]


def _swipe_findings(d, verb):
    where = f"swipe.{d}"
    if d not in SWIPE_CLAIMABLE:
        return [Finding("error", "TOUCH-21", where,
                        f"claims the {d} swipe: only left, right and up may "
                        f"be claimed; the pull-down is the panel's")]
    found = [Finding("advice", "TOUCH-18", where,
                     f"takes the {d} swipe from system {SWIPE_CLAIMABLE[d]}; "
                     f"the settings sheet's Home is the way out")]
    if any(part in SYSTEM_VERBS for part in verb.split(".")):
        found.append(Finding("error", "TOUCH-18", where,
                             f"emits `{verb}`: the exit is the system's"))
    return found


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
    if isinstance(mn, str) and "x" in mn:
        # samsung-tv writes it "320x240"; the fixtures write [320, 240].
        # Both are a size, and a checker that crashed on one of them graded
        # nothing on that plugin at all.
        mn = [int(v) for v in mn.split("x", 1)]
    if mn and (s.panel.w < mn[0] or s.panel.h < mn[1]):
        out.append(Finding("advice", "TOUCH-14", "",
                           f"checked at {s.panel.w}x{s.panel.h}, below the "
                           f"declared minimum {mn[0]}x{mn[1]}"))
    return out


# Widgets whose whole interaction is a drag. A tap on any of these is fine
# anywhere - the strips do not consume taps - so it is only the draggable ones
# that a strip can take anything from.
DRAGGABLE = ("slider", "arc", "bar", "toggle", "chart")


def check_gesture_strips(s):
    """Rule 20: nothing draggable in the system gesture strips. @req UI-4

    A strip is a motion filter, not a touch surface: a press inside one goes
    to the app, and the stroke is claimed only after the finger has travelled
    inward past a threshold. So a *button* at the edge is fine and is
    deliberately not reported; a check that cries wolf gets switched off.

    What a strip takes is a drag: a slider or an arc with part of itself
    inside one works when grabbed in the middle and does nothing at the end.

    `"gesture": "exclude"` keeps the drag on every strip but the top (UI-57).
    gesture.c ignores an exclusion there, so a document claiming it states
    something untrue about the runtime: an error, though nothing unsafe happens.
    """
    if not s.panel.safe:
        return []
    strips = _gesture_strips(s.panel)
    findings = (_strip_finding(s.panel, widget, strips) for widget in s.widgets if not widget.hidden)
    return [finding for finding in findings if finding is not None]


CLAIMABLE_STRIPS = ("left", "right", "bottom")


def _gesture_strips(panel):
    inset = panel.safe
    return {
        "left":   (0, 0, inset, panel.h),
        "right":  (panel.w - inset, 0, inset, panel.h),
        "top":    (0, 0, panel.w, inset),
        "bottom": (0, panel.h - inset, panel.w, inset),
    }


def _strip_finding(panel, widget, strips):
    """The finding a widget's overlap of the strips earns, or None."""
    hit = [name for name, strip in strips.items()
           if _inter((widget.x, widget.y, widget.w, widget.h), strip) > 0]
    if not hit:
        return None

    if widget.gesture == "exclude":
        forbidden = [name for name in hit if name not in CLAIMABLE_STRIPS]
        if not forbidden:
            return None
        return Finding(
            "error", "TOUCH-21", widget.name or widget.type,
            f"claims the {'/'.join(sorted(forbidden))} gesture strip, "
            f"which the runtime ignores: the top carries settings. "
            f"Claim only left, right or bottom.")

    if widget.type in DRAGGABLE or widget.emit_change:
        level = "advice" if _excused(widget, "TOUCH-21") else "error"
        return Finding(
            level, "TOUCH-21", widget.name or widget.type,
            f"is dragged, and overlaps the {'/'.join(sorted(hit))} gesture "
            f"strip ({panel.safe} px, {panel.mm(panel.safe):.1f} mm), where the system "
            f"takes the drag. Move it inside, or claim a side strip.")
    return None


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
        a = w.parent if w.grip is None else None   # a grip is its drag's own, not a second target
        while a is not None:
            if a.target:
                out.append(Finding("advice", "TOUCH-2", w.name or "?",
                                   f"is a touch target inside touch target "
                                   f"{a.name or a.type}; where one ends and "
                                   f"the other begins is not visible"))
                break
            a = a.parent
    return out


# The set every plugin must pass, and the set a plugin may opt into: a required
# check that cries wolf gets disabled, and the checks that mattered go out with it.
# ------------------------------------------------------- rules about colour
#
# These two ask whether text can be read. APCA (Lc) rather than WCAG 2's ratio:
# WCAG 2 is generous to light text on a dark ground, so a pair that passes WCAG
# and fails APCA reads badly in a lit room. theme.py carries the maths,
# imported so a finding and `theme.py check` cannot drift.
# @req UI-11

try:
    sys.path.insert(0, str(Path(__file__).absolute().parent))
    import theme as _theme
except Exception:                                    # pragma: no cover
    _theme = None


def _rgb(s):
    s = (s or "").lstrip("#")
    if len(s) != 6:
        return None
    try:
        return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))
    except ValueError:
        return None


# APCA states a floor for body text and a lower one for large text, because a
# larger glyph carries the same information at less contrast. The six type
# roles are either side of that line by construction, so the floor is per role:
# caption, label and body are body text; a title is 22 px at weight 600 and a
# numeral is 44 px, both comfortably inside APCA's large band; the display face
# at 62 px is a mark you read across a room.
ROLE_FLOORS = {"caption": 75, "label": 75, "body": 75,
               "title": 60, "numeral": 60, "display": 45,
               "icon": 45, "icon-fill": 45}

# Four of the sixteen tokens exist to be read: `fg`, `muted`, `on-accent` and
# `on-accent-container`. The model states a floor for each against each ground,
# per mode (`muted/bg` is Lc 60 in daylight and 30 at night), so those pairs are
# graded by the model's own number: a checker arguing with the model it checks
# gets turned off. The other twelve are *marks* (Lc 45); set as a label's colour
# they get the role's APCA floor with no relief, which is how the calculator's
# operator keys turn out unreadable at night.  @req UI-11
TEXT_TOKENS = ("fg", "muted", "on-accent", "on-accent-container")

# What to do when the dump does not say. Box height in millimetres, which is
# the best a pre-roles dump offers; the boundary is where the body role's line
# box (20 px at 167 dpi, 3.0 mm) and the title's (27 px, 4.1 mm) fall either
# side.
TEXT_FLOORS = ((3.5, 75), (8.0, 60), (1e9, 45))


# Two ends find the worst of a ramp exactly, not approximately: a two-stop ramp
# interpolates each channel monotonically, so the ground's luminance is
# monotonic along it and APCA's Lc is monotonic in the ground's luminance. The
# exception is a sign change between the ends - the ground passing through the
# text's own luminance, where Lc reaches 0 whatever the ends grade - and that
# is reported as itself rather than as a number. @req UI-40
def _worst_ground(w, fg, bg):
    """The end of this node's ground that grades worst: (hex, signed Lc, crossed).

    A flat ground - every ground in a dump with no `bg2` - answers as before.
    """
    bg2 = _rgb(w.bg2)
    lc = _theme.apca(fg, bg)
    if not bg2 or w.bg2.lower() == w.bg.lower():
        return w.bg, lc, False
    lc2 = _theme.apca(fg, bg2)
    if lc == 0 or lc2 == 0 or (lc > 0) != (lc2 > 0):
        return w.bg, 0.0, True
    return (w.bg, lc, False) if abs(lc) <= abs(lc2) else (w.bg2, lc2, False)


def _contrast_msg(s, w, fg, ground, lc, crossed, floor, what):
    """What to tell the author, in the two shapes a ground can fail in."""
    if crossed:
        return (f"{w.fg} is drawn on a ramp from {w.bg} to {w.bg2}, which "
                f"passes through this text's own luminance: somewhere along it "
                f"the contrast is APCA Lc 0 and the text is invisible, whatever "
                f"the two ends grade. A ramp under text has to stay wholly "
                f"lighter or wholly darker than it.")
    msg = (f"{w.fg} on {ground} is APCA Lc {abs(lc):.1f}, below {floor} for "
           f"{what} (WCAG {_theme.wcag(fg, _rgb(ground)):.2f}). "
           f"{s.panel.theme or 'this theme'} has readable pairs for this; "
           f"the document has named the wrong one.")
    if ground.lower() != w.bg.lower():
        msg += (f" Graded at the worst of the ramp {w.bg} to {w.bg2} under this "
                f"node, not at one end of it.")
    return msg


def check_contrast(s):
    """Can the text on this screen be read, at the size it was drawn.

    Quiet on a dump that carries no colours: that is every dump written before
    the token model, and failing all of them would say nothing about any of
    them. Also quiet on a node with no text - a coloured rectangle is a
    decision, not a legibility problem.
    """
    out = []
    if _theme is None:
        return out
    names, floors = _theme_token_names(s.panel)
    for w in s.widgets:
        if w.hidden or not w.text.strip():
            continue
        if w.realiser is not None:
            continue        # graded once against the template. @req UI-15
        fg, bg = _rgb(w.fg), _rgb(w.bg)
        if not fg or not bg:
            continue
        ground, lc, crossed = _worst_ground(w, fg, bg)
        floor, what = _contrast_floor(s.panel, w, ground, names, floors)
        if not crossed and abs(lc) >= floor:
            continue
        where = w.name or (w.text[:18] if w.text else f"#{w.index}")
        msg = _contrast_msg(s, w, fg, ground, lc, crossed, floor, what)
        if _excused(w, "UI-11"):
            out.append(Finding("advice", "UI-11", where, msg + f" [{w.note}]"))
        else:
            out.append(Finding("error", "UI-11", where, msg))
    return out


def _theme_token_names(panel):
    """The theme's own answers, so a colour in the dump can be recognised as the token it came from.

    Two tokens can share a colour after quantisation; the first name wins, which is the order they are
    declared in. Returns ({colour: token name}, the theme's stated floors).
    """
    names, floors = {}, {}
    parts = (panel.theme or "").split("-")
    if parts and parts[0] in _theme.DATA["directions"]:
        try:
            mode = panel.mode or "dark"
            display = panel.display or "colour"
            tokens, meta = _theme.derive(parts[0], panel.seed, mode, display)
            for k in _theme.DATA["tokens"]:
                names.setdefault(_theme.hexs(tokens[k]), k)
            floors = _theme.floors_for(meta["mode"], display)
        except Exception:                            # pragma: no cover
            names, floors = {}, {}
    return names, floors


def _contrast_floor(panel, widget, ground, names, floors):
    """The Lc a text node has to reach, and the words for where that floor came from."""
    height_millimetres = panel.mm(widget.h)
    if widget.font in ROLE_FLOORS:
        floor, what = ROLE_FLOORS[widget.font], f"the {widget.font} role"
    else:
        floor = next(minimum for limit, minimum in TEXT_FLOORS if height_millimetres < limit)
        what = f"text {height_millimetres:.1f} mm tall"
    foreground_token, ground_token = names.get(widget.fg.lower()), names.get(ground.lower())
    if foreground_token in TEXT_TOKENS and ground_token:
        stated = floors.get(f"{foreground_token}/{ground_token}") or floors.get("*")
        if stated:
            floor = stated[0]
            what = f"{foreground_token} on {ground_token}, which {panel.theme} states at Lc {floor}"
    return floor, what


def check_theme(s):
    """The theme these pixels came out of, graded on its own terms.

    check_contrast asks whether the document picked readable tokens.
    This asks whether there were any: every text pair in the sixteen, the
    surface ladder after the panel's own quantisation, and the banding a
    gradient down that ladder would show. It is the same run as
    `python3 lumilang/theme.py check`, aimed at one theme instead of all of them,
    and it is here so that a screen and the palette it was drawn with are
    graded by one command.
    """
    out = []
    if _theme is None or not s.panel.theme:
        return out
    parts = s.panel.theme.split("-")
    direction = parts[0]
    if direction not in _theme.DATA["directions"]:
        return [Finding("advice", "UI-11", "",
                        f"dump names theme {s.panel.theme!r}, which this "
                        f"checker does not carry a derivation for")]
    try:
        g = _theme.graded(direction, s.panel.seed, s.panel.mode or "dark",
                          s.panel.display or "colour")
    except Exception as e:                           # pragma: no cover
        return [Finding("advice", "UI-11", "", f"cannot derive {s.panel.theme}: {e}")]
    for f in g["fails"]:
        if "pair" in f:
            out.append(Finding("error", "UI-11", "",
                               f"{s.panel.theme}: {f['pair']} is Lc {f['lc']} "
                               f"(floor {f['floor_lc']}), WCAG {f['wcag']} "
                               f"(floor {f['floor_wcag']})"))
        else:
            out.append(Finding("error", "UI-11", "",
                               f"{s.panel.theme}: surface ladder step "
                               f"{f['step']} is dL {f.get('dL')} after the "
                               f"panel's quantisation; nothing separates those "
                               f"two surfaces on this glass"))
    return out


def check_virtualised(s):
    """A virtualised container has to describe the list, not just the window.

    Every other check here grades the nodes it is given. On a virtualised
    screen the nodes it is given are the realised window, and a window that
    passes says nothing about the thirty-four items that were not built. What
    closes that gap is not another geometry rule; it is the dump saying enough
    about itself that a reader - and `run_extremes` below - can tell a short
    list from a long one that happens to be scrolled to the top.

    Five things, and each of them is a way a green run could mean nothing:

      the template is missing        the per-item rules had nothing to grade
      `items` is missing            six rows on the glass; six items, or six
                                    hundred? Nothing in the dump says
      `offset` is missing           the picture cannot be reproduced, so a
                                    byte-identical re-render is not a claim
                                    anybody can make about it
      the window is inconsistent    it names items the list does not have
      the window is not viewport-   realisation proportional to N is the
      sized                         thing this whole capability is for

    None of them is about a list that is simply empty. `items: 0` with no
    template is the network picker before the first scan answers, and it is
    a complete and correct dump of it: the count is stated, and there is no
    item 0 to lay out a template from. What the rules are for is a producer
    that did not say - which is why the test is whether the field is there,
    not whether it is positive.

    And one that is about recycling rather than about the dump: state must not
    travel with the object. A row that scrolls out and comes back must not
    still look pressed, and a row must not hand its focus to whatever occupies
    its object next. Neither is visible in a coordinate, which is why `state`
    is in the dump at all.  @req UI-15
    """
    out = []
    boxes = [w for w in s.widgets if w.virt]
    have = {t.of for t in s.templates}
    for t in s.templates:
        if t.of not in {b.name for b in boxes}:
            out.append(Finding("error", "UI-15/dump", t.of,
                               "a template for a container that is not in the "
                               "dump, or is not marked `virt`"))
    for box in boxes:
        label = box.name or f"{box.type}@{box.x},{box.y}"
        out.extend(_virtual_declaration(box, label, box.name in have))
        out.extend(_virtual_window(box, label))
        out.extend(_virtual_item_identities(s, box, label))
        out.extend(_check_recycling(s, box, label))
    return out


def _virtual_declaration(box, label, has_template):
    """What the dump says about the list itself: kind, template, count, offset.  @req UI-15"""
    out = []
    if box.virt not in ("scroll", "page"):
        out.append(Finding("error", "UI-15/dump", label,
                           f"`virt` is {box.virt!r}; it says what the "
                           f"viewport does, and it is `scroll` or `page`"))
    # No items means no item 0 to build a template from, and an unbound one grades as a false failure.
    if box.items > 0 and not has_template:
        out.append(Finding("error", "UI-15/dump", label,
                           "virtualised with no item template, so no "
                           "per-item rule can grade it. Dump the template "
                           "(lumilang/TREEDUMP.md)."))
    if not box.items_stated:
        out.append(Finding("error", "UI-15/dump", label,
                           "virtualised without an item count, so short, "
                           "long and empty lists read alike. Dump `items`, "
                           "0 included."))
    elif box.items < 0:
        out.append(Finding("error", "UI-15/dump", label,
                           f"says it has {box.items} items: a count is what "
                           f"the window is measured against, and this one "
                           f"cannot be"))
    if box.offset is None or box.offset_max is None:
        out.append(Finding("error", "UI-15/det", label,
                           "virtualised and does not report its offset: "
                           "which items are realised depends on it, so a "
                           "dump without it is a picture nobody can "
                           "reproduce. SPEC.md section 9"))
    return out


def _virtual_window(box, label):
    """The realised window names items the list has, and is viewport-sized, not N-sized.  @req UI-15"""
    out = []
    real_end = box.real_first + box.real_n
    if box.items > 0 and (box.real_first < 0 or real_end > box.items
                          or box.real_n < 0):
        out.append(Finding("error", "UI-15/window", label,
                           f"realises items [{box.real_first}, {real_end}) "
                           f"of {box.items}"))
    if box.view_n > 0 and (box.view_first < box.real_first
                           or box.view_first + box.view_n > real_end):
        out.append(Finding("error", "UI-15/window", label,
                           f"shows items [{box.view_first}, "
                           f"{box.view_first + box.view_n}) and realises only "
                           f"[{box.real_first}, {real_end}): "
                           f"the viewport is showing something that was "
                           f"never built"))
    ceiling = box.view_n + 2 * box.margin
    if box.view_n > 0 and box.real_n > ceiling:
        out.append(Finding("error", "UI-15/window", label,
                           f"realises {box.real_n} items for a viewport "
                           f"showing {box.view_n} with a margin of "
                           f"{box.margin}: at most {ceiling}. Widget count "
                           f"has to be proportional to the viewport, not "
                           f"to the {box.items} items"))
    return out


def _virtual_item_identities(screen, box, label):
    """Every realised item root says which item it is, by logical index, once.  @req UI-15"""
    # A duplicate index is the tell for a recycled object rebound without its old copy deleted.
    out = []
    seen_items = {}
    for child in screen.children(box):
        child_name = child.name or child.type
        if child.item is None:
            out.append(Finding("error", "UI-15/id", child_name,
                               f"a realised child of {label} that does not say "
                               f"which item it is: an @@FEV naming it "
                               f"cannot be tied to a list position"))
            continue
        if child.item < 0 or child.item >= box.items or not (
                box.real_first <= child.item < box.real_first + box.real_n):
            out.append(Finding("error", "UI-15/id", child_name,
                               f"item {child.item} is outside {label}'s {box.items} "
                               f"items or its window [{box.real_first}, "
                               f"{box.real_first + box.real_n}): a slot number, "
                               f"or a wrong window."))
        if child.item in seen_items:
            out.append(Finding("error", "UI-15/id", child_name,
                               f"item {child.item} realised twice in {label} "
                               f"({seen_items[child.item]} and "
                               f"{child_name}): a recycled object "
                               f"was not deleted before its replacement"))
        else:
            seen_items[child.item] = child_name
    return out


def _check_recycling(screen, box, label):
    """Identity must not travel with a recycled object.  @req UI-15"""
    out = []
    children = [child for child in screen.children(box) if child.item is not None]
    focused = [child for child in children if "focused" in child.state]
    if len(focused) > 1:
        out.append(Finding("error", "UI-15/identity", label,
                           f"{len(focused)} realised items are focused at once "
                           f"({', '.join(child.name or '?' for child in focused)}): a "
                           f"row has handed its focus to whatever occupied its "
                           f"object next"))
    shown = range(box.view_first, box.view_first + box.view_n)
    for child in children:
        if "pressed" in child.state and child.item not in shown:
            out.append(Finding("error", "UI-15/identity", child.name or "?",
                               f"item {child.item} is realised ahead of the "
                               f"viewport and reads as pressed; nobody has "
                               f"touched it. A recycled object is reset to the "
                               f"template before it is rebound"))
    return out


REQUIRED = [check_dump_fields, check_ids, check_reachable, check_covered_by_chrome, check_inert_clickable, check_hit_spread,
            check_overlap, check_onscreen, check_size_floor, check_clear_square, check_round,
            check_scroll_affordance, check_gesture_strips, check_swipes,
            check_contrast, check_theme, check_virtualised]
# Required too, but they need the manifest, so they take a second argument.
REQUIRED_APP = [check_exit, check_designed_for]
OPTIONAL = [check_routes, check_separation, check_bottom_edge, check_nested_actionable,
            check_below_fold, check_content_overflow]

ALL = {f.__name__: f for f in REQUIRED + REQUIRED_APP + OPTIONAL}


# The per-item rules: those whose answer belongs to the item template, not to
# where the item ended up. They are graded once against the template, not against
# each realised copy. Everything position-dependent (clipping, the safe inset,
# the system bar, a round panel's curve, the hit spread) is graded on the realised
# window at scroll 0 and at scroll max: a key at the end of a list can sit under
# the bottom bar, which template grading would never see.  @req UI-15
TEMPLATE = [check_size_floor, check_contrast, check_content_overflow,
            check_inert_clickable]


def run_templates(s, checks=None):
    """The per-item rules, once per virtualised container. @req UI-15"""
    out = []
    for t in s.templates:
        box = s.viewport_box(t.of)
        n = next((b.items for b in s.widgets if b.name == t.of), 0)
        ts = t.screen(s.panel, box)
        for c in (checks if checks is not None else TEMPLATE):
            for f in c(ts):
                where = f"{t.of}/{f.where}" if f.where else t.of
                out.append(Finding(
                    f.level, f.rule, where,
                    f.message + f" — in the item template of `{t.of}`, "
                    f"graded once for all {n} item(s)"))
    return out


def run(s, checks=None, manifest=None):
    """Every check, or a named subset. The app rules always run.

    `manifest` defaults to an empty one rather than to skipping those checks:
    a plugin that shipped without a manifest is exactly the plugin whose claims
    nobody can check, and answering that with silence would make the absence of
    a manifest the cheapest way to pass.

    On a screen with a virtualised container this is *one* of the three cheap
    checks — the template pass plus the window as dumped. It is not the whole
    grading, because one dump is one offset; `run_extremes` is.
    """
    out = []
    for c in (checks if checks is not None else REQUIRED + OPTIONAL):
        out.extend(c(s))
    if checks is None:
        out.extend(run_templates(s))
        m = manifest if manifest is not None else (s.manifest or {})
        for c in REQUIRED_APP:
            out.extend(c(s, m))
    return out


def run_extremes(screens, manifest=None):
    """Grade a virtualised screen properly: the template once, the window at
    each end.  @req UI-15

    This is the whole of the "template plus extremes" answer, and it is three
    cheap checks rather than N: the item template graded once for the per-item
    rules, and the realised window graded at scroll 0 and at scroll max for the
    ones that are about where an item is. Between them they cover what grading
    all N would, including the case that motivated it — a key at the end of the
    list sitting under the bottom bar, which is invisible at offset 0 and
    invisible to any amount of template grading.

    Two things it does that running `run()` twice does not.

    It **insists on both ends**. A caller who grades one offset and reports
    green has graded a window; that is exactly the regression this capability
    would otherwise introduce, so it is an error here rather than an omission
    nobody notices.

    And it **compares the template blocks across the dumps**, which is a
    determinism check for free. The template is laid out at its own origin, so
    it must be byte-identical at every offset; if it is not, something
    position-dependent has leaked into it and every per-item finding above is
    about a different item than the reader thinks.
    """
    if len(screens) < 2:
        return [Finding("error", "UI-15/extremes", "",
                        "a virtualised screen is graded at both ends of its "
                        "travel or not at all; one dump is one window")]
    out = _template_drift(screens) + _stated_policy_drift(screens) + _extremes_missing(screens)
    out.extend(run(screens[0], manifest=manifest))
    for screen in screens[1:]:
        for check in REQUIRED + OPTIONAL:
            out.extend(check(screen))
    return _dedupe(out)


def _template_drift(screens):
    """The item template is laid out at its own origin, so every offset's copy is byte-identical.  @req UI-15"""
    out = []
    for name, blocks in _templates_by_container(screens).items():
        first = json.dumps(blocks[0], sort_keys=True)
        for other in blocks[1:]:
            if json.dumps(other, sort_keys=True) != first:
                out.append(Finding(
                    "error", "UI-15/det", name,
                    "the item template changes with the scroll offset, so "
                    "items are not laid out alike. Lay it out at its own origin."))
                break
    return out


def _stated_policy_drift(screens):
    """`items` (the count after `each.max`), `margin` and `virt` are the list's own, not the offset's.  @req UI-15"""
    out = []
    facts = {}
    for screen in screens:
        for box in screen.widgets:
            if box.virt:
                facts.setdefault(box.name, set()).add(
                    (box.items, box.margin, box.virt))
    for name, seen in facts.items():
        if len(seen) > 1:
            out.append(Finding(
                "error", "UI-15/det", name,
                f"reports (items, margin, virt) as {sorted(seen)} across the "
                f"two offsets: none of the three can depend on where the "
                f"list is scrolled"))
    return out


def _extremes_missing(screens):
    """Offset 0 and the last offset must both have been dumped.  @req UI-15"""
    out = []
    ends = {}
    for screen in screens:
        for box in screen.widgets:
            if box.virt and box.offset is not None:
                ends.setdefault(box.name, set()).add(
                    (box.offset, box.offset_max))
    for name, seen in ends.items():
        offsets = {offset for offset, _ in seen}
        maxima = {maximum for _, maximum in seen if maximum is not None}
        if not (0 in offsets and maxima & offsets):
            out.append(Finding(
                "error", "UI-15/extremes", name,
                f"graded at offset(s) {sorted(offsets)} of "
                f"{sorted(maxima) or ['?']}, so one end goes unchecked. Grade "
                f"offset 0 and the last offset."))
    return out


def _templates_by_container(screens):
    by = {}
    for s in screens:
        for t in s.templates:
            by.setdefault(t.of, []).append({"item": t.item, "widgets": t.raw})
    return by


def _dedupe(findings):
    """The same finding from two offsets is one finding.

    Both ends of a list produce the same verdict about everything that did not
    move, so without this a virtualised screen reports every one of its faults
    twice and the report reads as if the second offset found new ones.
    """
    seen, out = set(), []
    for f in findings:
        k = (f.level, f.rule, f.where, f.message)
        if k in seen:
            continue
        seen.add(k)
        out.append(f)
    return out


def errors(findings):
    return [f for f in findings if f.level == "error"]


# ----------------------------------------------------------------------- cli


def main(argv):
    if len(argv) < 2:
        print(__doc__.strip().splitlines()[0])
        print("usage: uicheck.py [--manifest=plugin.json] <tree-dump.json> ..."
              "   (see lumilang/TREEDUMP.md)")
        print("       uicheck.py --extremes <at-0.json> <at-max.json>"
              "   (a virtualised document, both ends)")
        return 2
    paths = [argument for argument in argv[1:] if not argument.startswith("--")]
    manifest_paths = [argument.split("=", 1)[1] for argument in argv[1:] if argument.startswith("--manifest=")]
    manifest = json.loads(Path(manifest_paths[0]).read_text()) if manifest_paths else None
    # One screen at two offsets, rather than two screens: the dumps of a
    # virtualised document at each end of its travel are graded together,
    # because neither of them on its own is a statement about the list.
    if "--extremes" in argv[1:]:
        return _report_extremes(paths, manifest)
    return _report_screens(paths, manifest)


def _report_extremes(paths, manifest):
    screens = [load(path) for path in paths]
    found = run_extremes(screens, manifest=manifest)
    screen = screens[0]
    errs = errors(found)
    print(f"{screen.doc or 'extremes'}: {len(screens)} offset(s), "
          f"{len(screen.templates)} item template(s), "
          f"{len(errs)} error(s), {len(found) - len(errs)} advice")
    for finding in found:
        print("  " + str(finding))
    return 1 if errs else 0


def _report_screens(paths, manifest):
    bad = 0
    for path in paths:
        screen = load(path)
        found = run(screen, manifest=manifest)
        name = screen.doc or Path(path).name
        errs = errors(found)
        print(f"{name}: {screen.panel.w}x{screen.panel.h} @ {screen.panel.dpi} dpi "
              f"({screen.panel.shape}), {len(screen.targets)} touch target(s), "
              f"{len(errs)} error(s), {len(found) - len(errs)} advice")
        for finding in found:
            print("  " + str(finding))
        bad += len(errs)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
