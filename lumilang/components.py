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


# @req UI-32
def hand(*, w, h, value, length, id=None, from_deg=270, to_deg=270,
         style=None, nudge_ticks=None, nudge_within=15, nudge_shift=35):
    """A classical dial's needle (UI-30): one `line` node carrying `needle`,
    bound to `value` and sweeping continuously between states (UI-28's
    animation bridge) rather than jumping.

    `nudge_ticks`, given, names a sibling `dial()`'s own `id` - UI-32's
    proximity effect, "the ticks move a bit inward" as this hand sweeps
    past them, recomputed fresh every frame so nothing drifts. `w`/`h`: see
    `dial()`'s own docstring - the identical requirement, the identical
    reason (a `box`'s children do not inherit `fill`).
    """
    needle = {"value": value, "length": length, "from": from_deg,
              "to": to_deg}
    if nudge_ticks:
        needle["nudge"] = {"ticks": nudge_ticks, "within": nudge_within,
                            "shift": nudge_shift}
    return _tagged({"t": "line", "w": w, "h": h, "needle": needle}, id, style)
