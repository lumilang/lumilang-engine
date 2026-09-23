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


# Points an `each` block generates per bottom corner's rounding arc when
# `corner_mm` > 0 - a quarter circle through this many points (endpoints
# included). 4, not more: 8 (default wave `points`) + 2*4 sits exactly at
# LUMILANG_POINTS_MAX_EXPANDED (16, lumilang_style.inc) - restated below too,
# since components.py has no import of the C or lumilangcheck constant.
_TANK_ARC_POINTS = 4


def _tank_corner(x_far, corner_mm):
    """One of `tank()`'s own two bottom corners. `corner_mm` <= 0 (the
    default): the square corner unchanged, one literal point - `x_far`: the
    box's own right edge (100%) if True, its left (0%) if False. Otherwise:
    an `each` block tracing a quarter-circle of that radius through
    `_TANK_ARC_POINTS`, matching the container's own `radius` style value -
    so the fill's corner shape actually traces the border's curve, not a
    single diagonal point cut across it (#802's original fix: a straight
    45-degree-ish bevel, a different shape than "rounded corners" promised;
    reverted once the owner looked at the render). One compiled expression per
    axis, shared across every point this arc generates (the wave's own RAM
    point, UI-43) - not `_TANK_ARC_POINTS` separately-literal points.

    `theta` sweeps 90..180 degrees for the left corner (its arc starts on
    the bottom edge, at the end of the flat strip between the two corners
    the closing segment draws, and finishes on the left edge, at the start
    of the wave's own left side) and 0..90 for the right (the mirror: the
    right edge down to the bottom edge). Each end has to land exactly ON
    the straight edge it meets or the join shows a kink - the same
    tangency a real rounded-rect corner has with its own straight sides.

    `mm` here is a points-expr unit suffix (UI-43's own mechanism - see
    `pt_expr_mm_value`, lumilang_style.inc), not a pixel conversion done in
    Python: it resolves against THIS coordinate's own axis, so one
    expression string serves the `x` and `y` mm terms alike without a
    separate width/height case.
    """
    if corner_mm <= 0:
        return [100, 100] if x_far else [0, 100]
    r = f"{corner_mm:g}mm"
    theta = "i/(total-1)*90" if x_far else "90 + i/(total-1)*90"
    x_expr = (f"100 - {r}*(1 - cos({theta}))" if x_far
             else f"{r}*(1 + cos({theta}))")
    y_expr = f"100 - {r}*(1 - sin({theta}))"
    return {"each": {"count": _TANK_ARC_POINTS,
                     "x": {"expr": x_expr}, "y": {"expr": y_expr}}}


def _tank_check_points(points, corner_mm):
    """`points` (the wave) plus 2 corners (1 point each if `corner_mm` <= 0,
    else `_TANK_ARC_POINTS`) must fit LUMILANG_POINTS_MAX_EXPANDED (16,
    lumilang_style.inc) - restated, since components.py has no import of the C
    or lumilangcheck constant."""
    corner_n = 1 if corner_mm <= 0 else _TANK_ARC_POINTS
    max_points = 16 - 2 * corner_n
    if not 1 <= points <= max_points:
        raise ValueError(f"tank: {points} generated point(s) - 2 "
                         f"{corner_n}-point corners plus the wave must fit "
                         f"the 16-point cap ({max_points} max here)")


# @req UI-43
def tank(*, value, w=None, h=None, capacity=1.0, points=8, amplitude=4,
         period_ms=3000, id=None, style=None, wave_style=None, corner_mm=0):
    """A liquid-fill tank gauge (issue #774; POC - espresso's Water card is
    this component's only real caller): one closed `points` line - two
    literal bottom corners plus an `each`-generated wave along the top
    (UI-43) - that ripples every frame off `tick`, filled by the resolved
    class's own `fill_color`, inside a `box` a border style can outline
    (issue #774 calls for a separate, ordinary stroked shape for the tank's
    own outline; a bordered container is the same idea for one fewer widget
    - `style` is that border's class).

    `corner_mm`: LVGL clips a custom draw to a box's own RECTANGULAR bounds,
    never to its `radius` (`LV_STYLE_CLIP_CORNER` exists but costs every
    `radius`'d box two transient layers PER INVALIDATION - real LVGL's
    `lv_refr.c`, not wired up here) - so the two literal bottom corners
    below sat on the box's square corners regardless of `style`'s own
    `radius` (#801 follow-up). Caller states the same mm number its
    border-radius style already does; `_tank_corner()` (its own docstring)
    turns each bottom corner into a small quarter-circle arc of that
    radius. 0 (default): unchanged.

    `value` names the STATE KEY the live level is read from directly (e.g.
    `"tank_l"`) - a bare identifier, not the `{"$":...}` binding object
    arc's/bar's own `value` takes, because lumilang_expr resolves a named
    identifier straight against the state with no `min`/`max` of its own;
    `capacity` is baked into the generated expression string instead, a
    document constant exactly like any other generate-time literal.

    The wave's `each.x`/`each.y` share ONE compiled expression across every
    generated point (UI-43's own RAM point - `points` many separately-
    compiled, byte-identical formulas becomes 2, one per axis) rather than
    UI-43's original per-point compile.

    `y` uses `period`/`progress` (UI-44) rather than the hand-derived
    `(tick%period_ms)/period_ms*360` UI-43's first version wrote - the
    caller states `period_ms` and reads `progress*360` back, never re-
    derives the reduction itself. Every literal in `y` carries its own
    `%` suffix at its own site (`100%`, `{value}*{100/capacity}%`,
    `{amplitude}%`) rather than one `vh` factored across the whole
    expression the way UI-43's first version did - each number is self-
    evidently a percentage of the box where it is written, not three
    lines away from the one identifier that said so. This measures MORE
    compiled nodes than the bare-number style per unit suffix, but FEWER
    than UI-43's own factored-`vh` formula overall (UI-44's own report has
    the real count: 22 vs. 24) - the old "three separate suffixes does not
    fit under LUMIEXPR_MAX_INSTR" constraint this docstring used to cite no
    longer holds once `progress` replaces the mod/divide/multiply chain
    `tick` needed. No bare-number-means-percent reliance regardless: a
    bare number inside `sin(...)` is plain dimensionless degrees, never
    implicit percent - only a `%`-suffixed literal carries that meaning.
    Reads both `progress` and `value` in the same expression (the real
    state-plus-reserved-identifier case requirements/UI-43.md's own
    `accepts` asks a host-tier test prove, demonstrated here on a real
    caller too). `w`/`h`: see `dial()`'s own docstring for why a `box`'s
    children need one.
    """
    _tank_check_points(points, corner_mm)
    spread = 360 // max(points - 1, 1)
    x_expr = "i/(total-1)*100"
    # `100/capacity`: the same conversion the old `(value/capacity)*100`
    # did, folded into one `%`-suffixed constant per UI-44's per-literal
    # style rather than a bare multiply after the fact.
    level_pct = 100 / capacity
    y_expr = (f"100% - {value}*{level_pct:g}% - "
             f"{amplitude}%*sin(progress*360 + i*{spread})")
    wave_points = [
        _tank_corner(False, corner_mm),
        {"each": {"count": points, "x": {"expr": x_expr}, "y": {"expr": y_expr},
                 "period": period_ms}},
        _tank_corner(True, corner_mm),
    ]
    wave = {"t": "line", "points": wave_points}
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
