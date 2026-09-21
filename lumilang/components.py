#!/usr/bin/env python3
# @req UI-29
"""Composite widgets built from LumiLang's own primitives - author-time
composition, not a new renderer concept.

`research/lumilang-widget-expansion-design.md` §2 chose this shape over the two
alternatives it considered (a renderer-side compound `t` kind; adopting
LVGL's own XML component system, foreclosed by `SPEC.md`'s licence
statement): a component here is a plain Python function that returns a node
dict, called before a document is validated or sent. The device never sees
the function, only the flat node tree it built - byte-identical to, and
indistinguishable from, one a person typed by hand. `each` (SPEC.md §6) is
the precedent already in the renderer for structural reuse; this is the same
idea one layer up, at the document-authoring layer, where the analysis
argued it belongs (§2: "the device's job stays mechanical, the authoring
layer expressive").

No new runtime, no template language, no `$component` reference resolved at
parse time - a component call happens in the generator script that builds a
`.lumi.json` (`lumilang/examples/`'s own convention, `generate.py`), before
`lumilangcheck` or the renderer ever see it.

    from lumilang.components import axis
    axis(6, length="80%")   # -> a `row` node, six evenly spaced `line` ticks
"""


def axis(count, *, orientation="h", tick_len="4mm", length="fill",
         style=None):
    """A chart's axis / a gauge's tick marks: `count` evenly spaced `line`
    nodes in a row (`orientation="h"`, a bottom axis) or a column
    (`orientation="v"`, a side axis).

    Each tick is a `line` whose own box is `tick_len` along the axis and a
    hairline across it; `points` draws a straight stroke across that box
    (SPEC.md's "a line's shape is the node's, its stroke is the class's" -
    `style` names a class carrying `line_color`/`line_w` if the caller wants
    one, and the renderer's own default (`outline`, 2px) otherwise).
    `justify: between` is the layout half of the job: it spaces `count`
    fixed-size ticks evenly across whatever width/height the container gets,
    which is what makes this a *chart axis* - the spacing follows the box
    the device laid out, not a coordinate the document guessed at.

    `count` must be at least 2: one tick is not an axis, and `lumilangcheck`
    has nothing to say about a document that calls this with fewer, so the
    guard is here.
    """
    if count < 2:
        raise ValueError(f"axis: {count} tick(s) is not an axis; need >= 2")
    horizontal = orientation == "h"
    # 4px, not 1: `points` is centred at 50% of this box (below), and a box
    # too thin to hold the stroke's own width either side of that centre
    # clips most of it away - the renderer draws to the pixel it computes,
    # it does not grow the box to fit a style it has not read yet.
    cross = 4
    tick_w, tick_h = (cross, tick_len) if horizontal else (tick_len, cross)
    points = [[50, 0], [50, 100]] if horizontal else [[0, 50], [100, 50]]

    def tick():
        node = {"t": "line", "w": tick_w, "h": tick_h, "points": points}
        if style:
            node["s"] = style
        return node

    return {
        "t": "row" if horizontal else "col",
        "w": length if horizontal else "hug",
        "h": "hug" if horizontal else length,
        "align": "center", "justify": "between",
        "children": [tick() for _ in range(count)],
    }


def _tagged(node, id, style):
    """`dial()`'s and `hand()`'s shared tail: an `id` and/or a style class
    are both optional on a `line` node, and both functions build one."""
    if id:
        node["id"] = id
    if style:
        node["s"] = style
    return node


# @req UI-32
def dial(*, w, h, count, id=None, from_deg=270, to_deg=270, inner=70,
          outer=92, style=None):
    """A classical dial's tick ring: one `line` node carrying `ticks`
    (UI-32) - `count` independent radial marks, evenly spaced across
    `from_deg`..`to_deg` (`from_deg == to_deg`, the default, is a full
    circle with no seam; both default to 270 so the first mark sits at
    twelve o'clock, arc's own "degrees clockwise from three o'clock"
    convention).

    `w`/`h` must be given explicitly, in pixels or millimetres, matching
    the enclosing `box`'s own size: `ticks`' percentages are of THIS node's
    own resolved box, and a `box`'s children do not inherit `fill` the way
    a `row`/`col`'s do (a `box` has no flex flow for `fill` to be relative
    to - lumilang_build.inc's `w_is_main`/`h_is_main`), so the box's own
    concrete size has to be restated on every child that draws by
    percentage. `hand()` shares the same requirement, for the same reason.
    """
    return _tagged({"t": "line", "w": w, "h": h,
                    "ticks": {"count": count, "from": from_deg, "to": to_deg,
                              "inner": inner, "outer": outer}}, id, style)


# @req UI-30
def hand(*, w, h, value, length, id=None, from_deg=270, to_deg=270,
         style=None):
    """A classical dial's needle (UI-30): one `line` node carrying `needle`,
    bound to `value` and sweeping continuously between states (UI-28's
    animation bridge) rather than jumping.

    `w`/`h`: see `dial()`'s own docstring - the identical requirement, the
    identical reason (a `box`'s children do not inherit `fill`).
    """
    needle = {"value": value, "length": length, "from": from_deg,
              "to": to_deg}
    return _tagged({"t": "line", "w": w, "h": h, "needle": needle}, id, style)


# @req UI-43
def tank(*, value, w=None, h=None, capacity=1.0, points=8, amplitude=4,
         period_ms=3000, id=None, style=None, wave_style=None):
    """A liquid-fill tank gauge (issue #774; POC - espresso's Water card is
    this component's only real caller): one closed `points` line whose top
    edge ripples every frame off `tick`, filled with `poc_fill`, inside a
    `box` a border style can outline (issue #774 calls for a separate,
    ordinary stroked shape for the tank's own outline; a bordered container
    is the same idea for one fewer widget - `style` is that border's class).

    `value` names the STATE KEY the live level is read from directly (e.g.
    `"tank_l"`) - a bare identifier, not the `{"$":...}` binding object
    arc's/bar's own `value` takes, because lumilang_expr resolves a named
    identifier straight against the state with no `min`/`max` of its own;
    `capacity` is baked into the generated expression string instead, a
    document constant exactly like any other generate-time literal.

    Every point shares one `x` expression (`i/(total-1)*100`, PURELY
    `i`/`total` - evaluated once, case 3 of UI-43's three triggers) and one
    `y` expression (references both `tick` and `value` - case 1, the
    per-frame animation), demonstrating two of the three real triggers in
    one call; `w`/`h`: see `dial()`'s own docstring for why a `box`'s
    children need one.
    """
    if not 2 <= points <= 8:
        raise ValueError(f"tank: {points} point(s) - lumilang.schema.json "
                         f"caps `points` at 8")
    spread = 360 // max(points - 1, 1)
    x_expr = "i/(total-1)*100"
    y_expr = (f"96 - (({value}/{capacity})*80) - "
             f"{amplitude}*sin((tick%{period_ms})/{period_ms}*360 + i*{spread})")
    wave = {"t": "line", "poc_fill": True,
            "points": [[{"expr": x_expr}, {"expr": y_expr}]
                       for _ in range(points)]}
    if wave_style:
        wave["s"] = wave_style
    # A `box`'s children do not inherit `fill` the way a `row`/`col`'s do
    # (`dial()`'s own docstring, the identical requirement, the identical
    # reason) - `points`' own percentages are of the LINE's own resolved
    # box, so the size has to be restated on the wave itself, not only the
    # container standing in for the tank's outline.
    if w is not None:
        wave["w"] = w
    if h is not None:
        wave["h"] = h
    box = {"t": "box", "children": [wave]}
    if w is not None:
        box["w"] = w
    if h is not None:
        box["h"] = h
    if style:
        box["s"] = style
    if id:
        box["id"] = id
    return box
