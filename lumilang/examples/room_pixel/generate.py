#!/usr/bin/env python3
"""Generate room_pixel.lumi.json - a living room as an isometric pixel-art scene you control.

The room is an art grid of W x H art pixels, each p x p device pixels: p is
whole and even on every board, and every part is placed as a fraction of the
grid, so an art pixel lands on whole device pixels and nothing is scaled.
Rows and columns stepping along the 2:1 lines are `repeat`s in `shapes`
groups, one widget drawing many rectangles; a rectangle costs memory and so
does each expression, so shapes nest where they can and every position is
the shortest sum of whole percents. Colours are theme tokens, but for the
sky seen through the window. Each control is a clear box over its
drawing, a finger wide; a round face keeps one, not smaller ones.
"""
import sys
from fractions import Fraction
from os.path import dirname, realpath

EXAMPLES = dirname(dirname(realpath(__file__)))
sys.path.append(EXAMPLES)
import _room as room  # noqa: E402
from _common import main  # noqa: E402
from _values import read  # noqa: E402
import _values as fv  # noqa: E402

W, H = 50, 36          # the art grid: 100 / 50 puts every column on a whole percent
X0 = 3                 # the room's left margin: it is drawn 44 wide, centred
FY = 15                # the floor's back corner row; the walls stand FY rows tall above it
# p, the art pixel in device pixels, per size class: even, so a centre never falls between two pixels.
ART_PX = {"compact": 6, "regular": 8, "wide": 12}
ROUND_PX = "0.18mm"    # doubled, and an expression rounds it up to whole pixels: 4 at 188 dpi, 8 at 461

ON = room.ON
LEVEL, POS, SUN = room.BRIGHTNESS, room.POSITION, room.DAYLIGHT
TV_ON = ON[room.TV]
FINGER = {"min-width": "7mm", "min-height": "7mm"}
NOT_ROUND = {"when": room.hides("round")}

# The palette: tokens, so a seed or a mode repaints the room.
INK = {
    "line": "outline", "wall": "surface-3", "wall_side": "surface-2", "floor": "accent-container",
    "wood": "muted", "shade": "accent", "lit": room.PAINT["lit"], "fabric": room.PAINT["fabric"],
    "slat": "surface-3", "cord": "muted", "glass": "bg", "screen": "water", "leaf": "grass",
    # the sky outside is a picture, not a role: light by day and dark at night on every display class
    "day": "#9ad4f5", "night": "#1b2350",
}
SOLO = ("wall_side", "floor")   # one node paints each: its own style, not a class (UI-52)


def paint(name):
    # border-width 0: a 1-bit panel would otherwise outline every surface-coloured pixel
    return {"background-color": INK[name], "border-width": 0}


CLASSES = {f"px_{k}": paint(k) for k in INK if k not in SOLO}
CLASSES["hit"] = dict(room.HIT, **{"border-radius": 0})


def px(name):
    return f"px_{name}"


def pick(key, then, other):
    """A class by a 0/1 state key: `then` while it is 1."""
    return fv.pick(fv.read(key, eq=1), px(then), px(other))


def off(key):
    return fv.read(key, eq=0)


class Lin:
    """Art pixels as a sum: a constant and multiples of names an expression reads (`i`, a binding)."""

    def __init__(self, c=0, terms=()):
        self.c, self.t = c, {k: a for k, a in dict(terms).items() if a}

    @staticmethod
    def plain(n):
        whole = int(n)
        return whole if whole == n else float(n)

    @staticmethod
    def of(v):
        return v if isinstance(v, Lin) else Lin(v)

    def __add__(self, o):
        o = Lin.of(o)
        return Lin(self.c + o.c, {k: self.t.get(k, 0) + o.t.get(k, 0) for k in {**self.t, **o.t}})

    def __mul__(self, n):
        return Lin(self.c * n, {k: a * n for k, a in self.t.items()})

    def __sub__(self, o):
        return self + Lin.of(o) * -1

    def __rsub__(self, o):
        return Lin.of(o) - self

    __radd__, __rmul__ = __add__, __mul__

    def text(self):
        """The sum as the shortest expression: positive parts first, no unary minus."""
        parts = ([(self.c, None)] if self.c else []) + [(a, k) for k, a in self.t.items()]
        out = ""
        for a, k in sorted(parts, key=lambda p: p[0] < 0):
            name = k if k is None or " " not in k or k.endswith(")") else f"({k})"
            one = str(Lin.plain(abs(a))) if k is None else name if abs(a) == 1 else f"{Lin.plain(abs(a))} * {name}"
            out = (f"{out} - {one}" if a < 0 else f"{out} + {one}") if out else one if a > 0 else f"0 - {one}"
        return out

    def value(self, unit=""):
        """A number or a percentage where nothing varies, else the expression."""
        if not self.t:
            c = Fraction(self.c)   # whole, or a quotient: the schema takes no decimal position or percentage
            if c.denominator > 1:
                return fv.calc(f"{c.numerator}{unit} / {c.denominator}")
            return f"{c.numerator}%" if unit else c.numerator
        return fv.calc(f"({self.text()}) * 1%" if unit else self.text())


I = Lin(0, {"i": 1})   # noqa: E741 - a repeat's index


class Grid:
    """A box of w x h art pixels: its children's positions and sizes as percentages of it, drawn `ox`, `oy` in."""

    def __init__(self, w, h, ox=0, oy=0):
        self.kx, self.ky, self.ox, self.oy = Fraction(100, w), Fraction(100, h), ox, oy

    def box(self, x, y, w, h, **node):
        """A child box over art pixels x..x+w, y..y+h, each a number or a Lin."""
        x, y, w, h = map(Lin.of, (x, y, w, h))
        cx, cy = (x + w * Fraction(1, 2) + self.ox) * self.kx, (y + h * Fraction(1, 2) + self.oy) * self.ky
        return {"type": "box", "at": [cx.value(), cy.value()], "width": (w * self.kx).value("%"),
                "height": (h * self.ky).value("%"), **node}

    def rect(self, x, y, w, h, ink, **kw):
        """Those art pixels painted `ink` (or a `pick` of two)."""
        look = {"style": paint(ink)} if ink in SOLO else {"class": ink if isinstance(ink, fv.Val) else px(ink)}
        return self.box(x, y, w, h, **look, **kw)


def rep(count, *parts, **kw):
    return {"type": "repeat", "count": count, "children": [*parts], **kw}


def shapes(parts, **kw):
    return {"type": "shapes", "width": "fill", "height": "fill", "children": parts, **kw}


SCENE = Grid(W, H, X0)


def canvas(x, y, size):
    """A box for a drawing of `size` at the room's x, y, and the grid to draw in: grown to 5, 10, 25 or 50 a side,
    which divide 100, so every pixel in it sits on a whole percent."""
    gw, gh = (next(n for n in (5, 10, 25, 50) if n >= v) for v in size)
    bx, by = min(max(x + X0, 0), W - gw), min(max(y, 0), H - gh)
    return Grid(W, H).box(bx, by, gw, gh), Grid(gw, gh, x + X0 - bx, y - by)


def picture(x, y, w, h, draw, **kw):
    """Art pixels drawn in their own grid over the room's x..x+w, y..y+h: one shapes widget in its box."""
    box, g = canvas(x, y, (w, h))
    return dict(box, children=[shapes(draw(g), **kw)])


def room_shell():
    """Two walls of ten 2-pixel columns meeting at the corner, each a row lower than the last: the 2:1 line, inked
    round the edge. Column k of one wall and of the other stand as high, so one rectangle inks both; the floor
    covers what a wider one paints below a narrower."""
    def draw(g):
        walls = rep(10, g.rect(2 + 2 * I, 9 - I, 40 - 4 * I, FY, "line"),
                    g.rect(2 + 2 * I, 10 - I, 19 - 2 * I, FY - 2, "wall"),
                    g.rect(23, 10 - I, 19 - 2 * I, FY - 2, "wall_side"))
        ends = [g.rect(x, 10, 1, FY - 2, "line") for x in (2, 41)]
        # a dithered shadow along the skirting: one pixel of every column, alternating
        dither = [rep(10, g.rect(x0 + 2 * I + Lin(0, {"i % 2": 1}), y, 1, 1, "line"))
                  for x0, y in ((2, 22 - I), (22, 13 + I))]
        return [walls, *ends, *dither, g.rect(21, 0, 1, 8, "cord")]
    return picture(0, 0, 44, 25, draw)


def floor():
    """A 40 x 20 diamond of ten rectangles about its centre, each wider and shorter than the last; the same ten a
    row lower in ink are the front edge. Three boards run 2:1."""
    def draw(g):
        return [rep(10, g.rect(20 - 2 * I, y + I, 4 + 4 * I, 20 - 2 * I, ink)) for y, ink in ((1, "line"), (0, "floor"))] \
            + [rep(10, g.rect(20 - 2 * t + 2 * I, t + I, 2, 1, "line")) for t in (3, 6, 9)]
    return picture(0, FY, 44, 21, draw)


def pool():
    """Where the ceiling light falls: a diamond 12 to 24 pixels wide, one size a quarter of the level, fringed by dots."""
    hh = Lin(0, {"hh": 1})
    rows_out = "floor(abs(i - 5.5))"       # a row's distance from the middle two
    hw = 2 * (hh - Lin(0, {rows_out: 1}))   # its half-width
    beyond = fv.calc(f"{rows_out} >= hh")

    def draw(g):
        return [rep(6, g.rect(14 - 2 * (hh - I), 5 - I, 4 * (hh - I), 2 + 2 * I, "lit", hidden=fv.calc("i >= hh"))),
                rep(12, g.rect(12 - hw, I, 1, 1, "lit", hidden=beyond), g.rect(15 + hw, I, 1, 1, "lit", hidden=beyond))]
    node = picture(8, 19, 28, 12, draw, binding={"hh": fv.calc(f"clamp(2 + ceil({LEVEL} / 25), 3, 6)")})
    return dict(node, hidden=off(ON[room.CEILING]))


def dusk():
    """After dark with no light on the room dims: every pixel keeps its edge, only darker."""
    lights = " + ".join((SUN, ON[room.CEILING], ON[room.LAMP]))
    return Grid(W, H).box(0, 0, W, H, style={"background-color": "bg", "background-opacity": 55, "border-width": 0},
                          hidden=fv.calc(f"{lights} > 0"))


def frame():
    """A small landscape on the right wall, stepping with it."""
    def draw(g):
        sky = pick(SUN, "day", "night")
        return [*(g.rect(2 * i, i, 2, 5, "line") for i in range(3)),
                g.rect(1, 1, 1, 3, sky), g.rect(2, 2, 2, 3, sky), g.rect(4, 3, 1, 3, sky),
                g.rect(1, 3, 1, 1, "leaf"), g.rect(2, 4, 2, 1, "leaf"), g.rect(4, 5, 1, 1, "leaf")]
    return picture(31, 3, 6, 7, draw)


def window():
    """The window in the left wall, five 2-pixel columns stepping with it; the blind is rows down from the top."""
    # the server's position glides; under a finger the drag lands at once (SPEC 9)
    rows = {"expr": f"round((100 - {POS}) * 8 / 100)", "ease": {"duration": 600}}
    down = Lin(0, {"round(b)": 1})

    def draw(g):
        return [rep(5, g.rect(2 * I, 4 - I, 2, 10, "line")),
                rep(5, g.rect(2 * I, 5 - I, 2, 8, pick(SUN, "day", "night"))),
                g.rect(5, 2, 2, 2, "lit", hidden=off(SUN)),
                *[g.rect(x, y, 1, 1, "lit", hidden=fv.read(SUN, eq=1)) for x, y in ((3, 4), (7, 1))],
                rep(5, g.rect(2 * I, 5 - I, 2, down, "fabric"),
                    *(g.rect(2 * I, y - I, 2, 1, "slat", hidden=fv.calc(f"round(b) <= {y - 4}")) for y in (7, 10)),
                    # hidden when open: it would sit on the frame's top, and the sun laps over that
                    g.rect(2 * I, 4 - I + down, 2, 1, "line", hidden=fv.calc("round(b) == 0"))),
                # the frame's two sides, over the panes and the blind
                g.rect(0, 5, 1, 8, "line"), g.rect(9, 1, 1, 8, "line")]
    return picture(4, 6, 10, 14, draw, binding={"b": rows})


def pendant():
    on = ON[room.CEILING]
    return picture(17, 7, 10, 6, lambda g: [
        g.rect(4, 0, 1, 1, "cord"), g.rect(3, 1, 4, 1, "shade"), g.rect(2, 2, 6, 1, "shade"),
        g.rect(1, 3, 8, 1, "line"), g.rect(4, 4, 2, 1, pick(on, "lit", "line")),
        *[g.rect(x, y, 1, 1, "lit", hidden=off(on)) for x, y in ((1, 4), (8, 4), (3, 5), (6, 5))]])


def lamp():
    on = ON[room.LAMP]
    shade = pick(on, "lit", "wood")
    return picture(1, 13, 8, 14, lambda g: [
        g.rect(2, 0, 4, 1, shade), g.rect(1, 1, 6, 2, shade),
        *[g.rect(x, y, 1, 1, "lit", hidden=off(on)) for x, y in ((0, 2), (7, 2), (2, 4), (5, 4))],
        g.rect(3, 3, 2, 9, "line"), g.rect(2, 12, 4, 1, "wood"), g.rect(2, 13, 4, 1, "line")])


def tv():
    """A set on a sideboard against the right wall, its face stepping with the wall; three pixels play on it."""
    # step-end holds a pixel lit or dark for a whole period: a pixel animation, not a fade
    def blink(ms):
        return [{"state": fv.read(TV_ON, eq=1), "opacity": {"from": 0, "to": 100}, "duration": ms, "timing-function": "step-end", "repeat": -1}]
    box, g = canvas(28, 10, (12, 19))
    dots = [dict(g.rect(x, y, 2, 1, ink), hidden=off(TV_ON), **{"while": blink(ms)})
            for x, y, ink, ms in ((2, 5, "lit", 400), (4, 7, "shade", 600), (6, 6, "fabric", 1000))]
    column = 1 + 2 * I
    art = shapes([
        rep(5, g.rect(column, 1 + I, 2, 7, "line")),
        rep(5, g.rect(column, 2 + I, 2, 5, pick(TV_ON, "screen", "glass"))),
        g.rect(1, 2, 1, 5, "line"), g.rect(10, 6, 1, 5, "line"), g.rect(5, 10, 2, 1, "line"),
        rep(5, g.rect(column, 10 + I, 2, 1, "wood"), g.rect(column, 11 + I, 2, 3, "wall"),
            g.rect(column, 14 + I, 2, 1, "line"))])
    return dict(box, children=[art, *dots])


def target(eid, x, y, w, h, **kw):
    """A clear control over art pixels x..x+w, y..y+h: a finger wide at least (TOUCH.md 1), its press drawn on top."""
    return SCENE.box(x, y, w, h, id=eid, **{"class": "hit"}, **FINGER, **kw)


def controls():
    """Each light and the set: a tap. The blind: a drag moves its edge, a hold toggles it (a relative drag
    reports nothing below its slop). A round face keeps the ceiling alone."""
    lit = lambda key: {"checked": read(ON[key], eq=1), "on": {"tap": room.VERB[key]}}  # noqa: E731
    return [target(room.BLIND, 4, 5, 9, 11, **NOT_ROUND,
                   drag={"mode": "relative", "y": {"set": POS, "min": 0, "max": 100, "step": 1, "direction": "to-top"}},
                   on={"drag-end": room.SET[POS], "hold": room.VERB[room.BLIND]}),
            target(room.CEILING, 18, 5, 8, 9, **lit(room.CEILING)),
            target(room.LAMP, 1, 19, 7, 8, **lit(room.LAMP), **NOT_ROUND),
            target(room.TV, 29, 10, 11, 16, **lit(room.TV), **NOT_ROUND)]


def sizers():
    """The room hugs whichever of these the board shows: a `when` patch takes no expression, so the round one is its own."""
    size = lambda p: {"width": p * W, "height": p * H}   # noqa: E731
    rect = {"type": "box", **size(ART_PX["compact"]), "when": {
        "regular": size(ART_PX["regular"]), "wide": size(ART_PX["wide"]), "round": {"hidden": True}}}
    round_ = {"type": "box", "width": fv.calc(f"{2 * W} * {ROUND_PX}"),
              "height": fv.calc(f"{2 * H} * {ROUND_PX}"), "hidden": True, "when": {"round": {"hidden": False}}}
    return [rect, round_]


def document():
    parts = [*sizers(), room_shell(), floor(), pool(), window(), frame(), tv(), lamp(), pendant(), dusk(), *controls()]
    root = {"type": "col", "width": "fill", "height": "fill", "align": "center", "justify": "center",
            "children": [{"type": "box", "id": "room", "width": "hug", "height": "hug", "children": parts}]}
    return dict(lumilang=1, id="room_pixel", classes=CLASSES, root=root)


__name__ == "__main__" and sys.exit(main(__file__, document, room.SCENES["night"], extra=room.extra("room_pixel")))
