#!/usr/bin/env python3
# @req UI-29
"""Composite widgets built from LumiLang's own primitives - author-time
composition, not a new renderer concept.

`research/lumilang-widget-expansion-design.md` §2 chose this shape over the two
alternatives it considered (a renderer-side compound `type` kind; adopting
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
import sys
from pathlib import Path
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[1])
sys.path.insert(0, str(ROOT / "tools"))
from lumilangvalues import calc  # noqa: E402


def axis(count, *, orientation="h", tick_len="4mm", length="fill",
         style=None):
    """A chart's axis / a gauge's tick marks: `count` evenly spaced `line`
    nodes in a row (`orientation="h"`, a bottom axis) or a column
    (`orientation="v"`, a side axis).

    Each tick is a `line` whose own box is `tick_len` along the axis and a
    hairline across it; `points` draws a straight stroke across that box
    (SPEC.md's "a line's shape is the node's, its stroke is the class's" -
    `style` names a class carrying `stroke-color`/`stroke-width` if the caller wants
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
        node = {"type": "line", "width": tick_w, "height": tick_h, "points": points}
        if style:
            node["class"] = style
        return node

    return {
        "type": "row" if horizontal else "col",
        "width": length if horizontal else "hug",
        "height": "hug" if horizontal else length,
        "align": "center", "justify": "space-between",
        "children": [tick() for _ in range(count)],
    }


def _tagged(node, id, style):
    """`dial()`'s and `hand()`'s shared tail: an `id` and/or a style class
    are both optional on a `line` node, and both functions build one."""
    if id:
        node["id"] = id
    if style:
        node["class"] = style
    return node


# @req UI-32
def dial(*, w, h, count, id=None, from_deg=270, to_deg=270, inner=35,
          outer=46, style=None):
    """A classical dial's tick ring: one `line` node carrying `ticks`
    (UI-32) - `count` independent radial marks, evenly spaced across
    `from_deg`..`to_deg` (`from_deg == to_deg`, the default, is a full
    circle with no seam; both default to 270 so the first mark sits at
    twelve o'clock, arc's own "degrees clockwise from three o'clock"
    convention).

    `width`/`height` must be given explicitly, in pixels or millimetres, matching
    the enclosing `box`'s own size: `ticks`' percentages are of THIS node's
    own resolved box, and a `box`'s children do not inherit `fill` the way
    a `row`/`col`'s do (a `box` has no flex flow for `fill` to be relative
    to - lumilang_build.inc's `w_is_main`/`h_is_main`), so the box's own
    concrete size has to be restated on every child that draws by
    percentage. `hand()` shares the same requirement, for the same reason.
    A sender writes both out before a panel reads them (libdoc.py).
    """
    return _tagged({"type": "line", "width": w, "height": h,
                    "ticks": {"count": count, "from": from_deg, "to": to_deg,
                              "inner": inner, "outer": outer}}, id, style)


# @req UI-30
def hand(*, w, h, value, length, id=None, from_deg=270, to_deg=270,
         style=None):
    """A classical dial's needle (UI-30): one `line` node carrying `needle`,
    bound to `value` and sweeping continuously between states (UI-28's
    animation bridge) rather than jumping.

    `width`/`height`: see `dial()`'s own docstring - the identical requirement, the
    identical reason (a `box`'s children do not inherit `fill`).
    """
    needle = {"value": value, "length": length, "from": from_deg,
              "to": to_deg}
    return _tagged({"type": "line", "width": w, "height": h, "needle": needle}, id, style)


# A shape's expanded point cap, LUMILANG_POINTS_MAX_EXPANDED (lumilang_line_geom.inc); test_line.py holds the two equal.
POINTS_MAX = 256


def _tank_check_points(points):
    """`points` (the wave) plus 2 literal bottom corners must fit POINTS_MAX."""
    max_points = POINTS_MAX - 2
    if not 1 <= points <= max_points:
        raise ValueError(f"tank: {points} generated point(s) - 2 literal "
                         f"corners plus the wave must fit the {POINTS_MAX}-point cap "
                         f"({max_points} max here)")


# @req UI-43
def tank(*, value, w=None, h=None, capacity=1.0, points=8, amplitude=4,
         period_ms=3000, id=None, style=None, wave_style=None):
    """A liquid-fill tank gauge (issue #774; POC - espresso's Water card is
    this component's only real caller): one `polygon` (UI-50) - two
    literal bottom corners plus an `each`-generated wave along the top
    (UI-43) - that ripples every frame off `tick`, filled by the resolved
    class's own `fill-color`, inside a `box` a border style can outline
    (issue #774 calls for a separate, ordinary stroked shape for the tank's
    own outline; a bordered container is the same idea for one fewer widget
    - `style` is that border's class).

    The fill's own corners are plain box corners - two literal points, no
    arc. A caller wanting the fill to respect a rounded `style.radius`
    (rather than spill past it, or show a hard bevel: #801/#802's own
    history) sets `clip: true` on that same style class instead of shaping
    the wave's own points (`lumilang.schema.json`'s `clip` description has the
    mechanism and its scope).

    `value` names the STATE KEY the live level is read from directly (e.g.
    `"tank_l"`) - a bare identifier, not the `{"$":...}` binding object
    arc's/bar's own `value` takes, because lumilang_expr resolves a named
    identifier straight against the state with no `min`/`max` of its own;
    `capacity` is baked into the generated expression string instead, a
    document constant exactly like any other generate-time literal.

    The wave's `repeat.x`/`repeat.y` share ONE compiled expression across every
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
    caller too). `width`/`height`: see `dial()`'s own docstring for why a `box`'s
    children need one.
    """
    _tank_check_points(points)
    spread = 360 // max(points - 1, 1)
    x_expr = "i/(total-1)*100"
    # `100/capacity`: the same conversion the old `(value/capacity)*100`
    # did, folded into one `%`-suffixed constant per UI-44's per-literal
    # style rather than a bare multiply after the fact.
    level_pct = 100 / capacity
    y_expr = (f"100% - {value}*{level_pct:g}% - "
             f"{amplitude}%*sin(progress*360 + i*{spread})")
    wave_points = [
        [0, 100],
        {"repeat": {"count": points, "x": calc(x_expr), "y": calc(y_expr),
                 "period": period_ms}},
        [100, 100],
    ]
    wave = {"type": "polygon", "points": wave_points}
    if wave_style:
        wave["class"] = wave_style
    # A `box`'s children do not inherit `fill` the way a `row`/`col`'s do
    # (`dial()`'s own docstring, the identical requirement, the identical
    # reason) - `points`' own percentages are of the LINE's own resolved
    # box, so the size has to be restated on the wave itself, not only the
    # container standing in for the tank's outline.
    if w is not None:
        wave["width"] = w
    if h is not None:
        wave["height"] = h
    box = {"type": "box", "children": [wave]}
    if w is not None:
        box["width"] = w
    if h is not None:
        box["height"] = h
    if style:
        box["class"] = style
    if id:
        box["id"] = id
    return box
