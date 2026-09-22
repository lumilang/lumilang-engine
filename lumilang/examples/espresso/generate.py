#!/usr/bin/env python3
"""Generate espresso.lumi.json - an espresso machine's screen.

Two things at once. It is the motion model's worked example (UI-35): the
document contains exactly two motion words - the `flow` on the pour and the
`transition` on the pill - and no duration. And it is the first example in
this directory to carry `when` (TOUCH.md rule 15), which is why the same file
composes on a 36 mm-tall bench panel, a 152 mm-wide one and a 23 mm disc.

Nothing that draws a value states a fixed size unless the renderer makes it:
the boiler arc and the shot trend are `fill`/`grow` and recompute from the box
they land in. The pressure dial and the tank graphic are the exceptions and
say why at `GAUGE`, which both now share.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from components import tank  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


# A `line` with `ticks`, `needle` or `points` refuses a relative size - it
# warns and is not drawn (#707; the tank's wave is a `points` line and hit
# this too) - so the dial and the tank graphic are each a length, varied by
# size class (TOUCH.md rule 15): 5 in a 9 mm card, 11 in 16, 22 in 26.
GAUGE = {"w": "5mm", "h": "5mm",
         "when": {"regular": {"w": "11mm", "h": "11mm"},
                  "wide": {"w": "22mm", "h": "22mm"}}}

# The screen is two columns and each column is one node, so a gauge and the
# card under it are siblings and cannot disagree about where the column
# starts. Two rows that each divide their own width can, and did: the shot
# card was 12 px out at 400x400 and 15 px at 480x320.
# `h` is not stated: a container stretches on its parent's cross axis
# already, and both forms render byte-identically at every geometry.
COLUMN = {"grow": 1}

# See NOTES.md for what this assumes.
TANK_CAPACITY_L = 2.0

# One constant, not two literal "2"s: `tankborder`'s own `radius` and
# `_tank_meter()`'s `tank(corner_mm=...)` call both name this, so the fill's
# corner chamfer can never drift from the border it is matching.
TANK_BORDER_RADIUS_MM = 2.0


def gone_on(*classes):
    """A `when` patch that takes this node off the glass in those size
    classes. Six nodes here need one, and a patch spelled out six times is
    six chances for them to drift apart."""
    return {c: {"hidden": True} for c in classes}


def caption(text, *gone):
    """A card's caption. First to go when the panel has no room for it: on a
    23 mm disc the reading has to win, and on the bench the gauge cards are
    9 mm tall, which is one line of text, not two."""
    node = {"t": "label", "s": "cap", "text": text}
    if gone:
        node["when"] = gone_on(*gone)
    return node


def _reading_block(cap, reading, gone, **layout):
    """The caption-over-reading pair inside a gauge's text block -
    `gauge_card()`'s row (graphic beside it) and `_tank_meter()`'s stack
    (graphic below it, south route needing the space above) build the same
    shape and differ only in the col's own layout (`**layout`) and which
    `when` classes hide the caption (`gone`)."""
    return {"t": "col", "gap": "0.4mm", **layout, "children": [
        caption(cap, *gone), {"t": "label", "s": "num", "text": reading}]}


def gauge_card(graphic, cap, reading, style="gaugecard", id=None, grow=None):
    """A gauge and its number side by side, filling the card.

    The version before this one put an 11 mm graphic alone in a card and
    centred it, so the card was mostly empty at every size and the number was
    somewhere else or nowhere. Reading and graphic in one row is what makes
    the card's width do work. `style` defaults to `gaugecard`, the fixed
    per-class height both remaining callers (boiler, pressure) share - the
    tank meter is bespoke now (`_tank_meter()`), not a `gauge_card()` call,
    because its layout stacks caption+reading over graphic rather than
    setting them side by side. `id` and `grow` are real parameters here
    rather than left for a caller to patch onto the returned dict."""
    node = {"t": "row", "s": ["card", style],
            "when": gone_on("round"), "children": [
                graphic,
                _reading_block(cap, reading, ("compact", "round"),
                               grow=1, justify="center")]}
    if id is not None:
        node["id"] = id
    if grow is not None:
        node["grow"] = grow
    return node


def _styles():
    return {
        # `pad` on round is the inscribed square: a round panel's usable
        # area is about 70% of its diameter (TOUCH.md rule 13), the
        # renderer does not inset it, so the document does. Both round
        # panels in rule 13 are ~23-26 mm across, so one number serves.
        "sheet": {"pad": "2mm", "gap": "1.5mm", "route_gap": "1.5mm",
                  "when": {"round": {"pad": "3.4mm"}}},
        "card": {"bg": "surface2", "radius": "2.5mm", "pad": "1.5mm",
                 "gap": "1mm"},
        # Boiler's and pressure's base height, written once - the tank
        # meter is bespoke now (`_tank_meter()`) and does not use this
        # style at all. Stated rather than left to grow: a grown row has
        # no content floor, and at 320x240/167 that clipped the dial.
        # `hidden` stays a node `when`, not a style key, so taking a card
        # off a disc is unaffected.
        "gaugecard": {"h": "9mm", "gap": "1.5mm", "align": "center",
                      "when": {"regular": {"h": "16mm"},
                               "wide": {"h": "26mm"}}},
        "hero": {"bg": "surface3"},
        # `fg`, not `muted`: the model states no floor for `muted/surface2`,
        # so uicheck grades that pair against the caption role's Lc 75 and
        # the version before this one sat at 60 - a caption nobody could
        # read, in the committed picture. The type role carries the
        # hierarchy instead of the colour.
        "cap": {"color": "fg", "font": "caption"},
        # A 36 mm-tall panel is not a small version of a 92 mm one: the
        # reading steps down a type role there rather than being clipped
        # by the card it no longer fits ("7.2 bar" was losing its r).
        "num": {"color": "fg", "font": "title",
                "when": {"compact": {"font": "label"}}},
        "read": {"color": "fg", "font": "numeral",
                 "when": {"compact": {"font": "title"}}},
        # `surface2`, not `surface3`: the card under it is `hero`, which is
        # `surface3`, so a surface3 chip was invisible whenever it was not
        # brewing - and `transition` eased it politely into nothing. uicheck
        # grades text against its ground, never a ground against a ground,
        # so nothing would have caught it.
        "pill": {"bg": "surface2", "color": "fg", "radius": "4mm",
                 "pad": "1.2mm", "font": "caption"},
        "pill_on": {"bg": "accent", "color": "on_accent"},
        # The stroke thickens with the panel because it is a physical
        # mark on physical glass, not because anything measured it.
        "boiler": {"arc_w": "1.6mm", "arc_color": "heat",
                   "arc_bg": "surface3", "arc_from": 135, "arc_to": 45,
                   "when": {"compact": {"arc_w": "1.2mm"},
                            "wide": {"arc_w": "2.4mm"}}},
        # The wave's own stroke and fill (UI-43), decoupled, now `water`/
        # `water` (UI-45) rather than the state token `cool` and the seeded
        # `accent` - see the PR for why. Sizing comes from `_tank_meter`'s
        # `wave_style=["tankwave", "gauge"]`, the same style-list composition
        # `dial`/`needle` already use for their own `gauge` sizing below,
        # rather than a second copy of `GAUGE`'s bytes inlined here.
        "tankwave": {"line_color": "water", "fill_color": "water"},
        # The tank's own rim - `border`/`border_w` on the outer `box`
        # `components.tank()` already wraps its wave in (its docstring: "a
        # bordered container is the same idea for one fewer widget" than a
        # second stroked shape), composed onto `_tank_meter`'s `style=
        # ["gauge", "tankborder"]` the same way `wave_style` already
        # composes two classes below it. Tank-specific, not folded into
        # `gauge` (Pressure's dial also uses `gauge`, for sizing only).
        # `outline` for the same reason `dial` reads it below: a structural
        # mark, not a state colour.
        "tankborder": {"border": "outline", "border_w": "0.3mm",
                       "radius": f"{TANK_BORDER_RADIUS_MM:g}mm"},
        # Millimetres, not the 1 px this was: a tick ring stated in device
        # pixels is a hairline at 133 dpi and a heavy mark at 461.
        "dial": {"line_color": "outline", "line_w": "0.3mm"},
        "needle": {"line_color": "fg", "line_w": "0.6mm"},
        "gauge": GAUGE,
        "pour": {"line_color": "cool", "line_w": "1.2mm"},
        "trace": {"line_color": "accent", "line_w": "0.5mm"},
        # The one gradient in this document, and the only place a ramp says
        # something a flat fill cannot: the fill's near stop is its own
        # `accent` and `bg_to` is where a finished shot lands, so the colour
        # carries how far through the pour this is as well as the length does.
        "shot": {"bg_to": "heat", "bg_axis": "h"},
        "brew": {"bg": "accent", "color": "on_accent", "radius": "2.5mm",
                 "font": "title", "w": "fill", "h": "10mm",
                 "when": {"round": {"h": "7mm"}}},
    }


def _boiler_card():
    return gauge_card(
        {"t": "arc", "id": "boiler", "s": "boiler", "w": "40%", "h": "fill",
         "value": {"$": "boiler_c", "min": 20, "max": 130}},
        "Boiler", {"$": "boiler_txt"})


def _pressure_card():
    return gauge_card(
        {"t": "box", "s": "gauge", "children": [
            {"t": "line", "s": ["dial", "gauge"],
             "ticks": {"count": 9, "from": 135, "to": 45,
                       "inner": 74, "outer": 96}},
            # Decibars, not bars. A bound magnitude is resolved as an integer,
            # so a needle bound to 0-12 can only ever point at a whole bar:
            # "7.2 bar" drew at 7.0, and the sequence's decay came out a
            # staircase while the number beside it moved every frame. The
            # units a document binds are its choice, and they set the
            # resolution it gets.
            {"t": "line", "id": "needle", "s": ["needle", "gauge"],
             "needle": {"value": {"$": "bar_dbar", "min": 0, "max": 120},
                        "from": 135, "to": 45, "length": 66}}]},
        "Pressure", {"$": "bar_txt"})


def _tank_meter():
    """The tank meter, bare on the sheet - no `gauge_card()` call, unlike
    its boiler/pressure neighbours, because the card was hiding where
    `_pour()`'s flow dots actually started (NOTES.md has the before/after).
    A `row` now, not a stacked `col`: the caption+reading block
    (`_reading_block()`, the same shape `gauge_card()`'s row uses for
    Boiler/Pressure) sits beside the graphic, not above it. `align: start`
    (a row's own cross-axis alignment, top rather than the vertical
    centring `gauge_card()`'s own row uses) is what fixes the meter
    sitting too low: the row is still `grow: 1` (the left column has no
    other grower), and without a `justify`/`align` pinning it to the top
    it centred in that grown space instead of sitting flush under the
    boiler card above it - and top-aligning the row also lines the
    reading block's own top ("Tank") up with the tank graphic's top edge.
    `tank()`'s own `id="tank_bar"` is what `_pour()`'s route names
    directly - the water level, not a card edge - from its SOUTH side; the
    reading now sits to the tank's EAST, out of that route's way, so
    `_pour()` needed no change here. `_reading_block()`'s own `align:
    start` carries over unchanged - SPEC.md section 3's default cross-axis
    align is `center`, which would otherwise centre "Tank" against the
    wider "1.4 L" below it rather than keeping both flush left."""
    return {"t": "row", "grow": 1, "align": "start",
            "pad": "1.5mm", "gap": "1.5mm", "children": [
                tank(value="tank_l", capacity=TANK_CAPACITY_L,
                    style=["gauge", "tankborder"],
                    wave_style=["tankwave", "gauge"], id="tank_bar",
                    corner_mm=TANK_BORDER_RADIUS_MM),
                _reading_block("Tank", {"$": "tank_txt"}, ("compact",),
                               align="start"),
            ]}


def _shot_card():
    return {"t": "col", "id": "shot", "s": ["card", "hero"],
            "grow": 1, "justify": "center", "children": [
                # This card is half the panel: on the bench that is 21 mm and
                # the pill and the reading do not both fit, so the reading
                # wins. The button below still says which way the machine is
                # pointing.
                {"t": "row", "w": "fill", "justify": "between",
                 "align": "center",
                 "when": {"compact": {"justify": "end"}}, "children": [
                     # The one `transition` in the file: the pill takes a
                     # second class while the machine is brewing, and the
                     # state role - not this document - owns how fast that
                     # lands. It says what the word "Shot" would have said
                     # and the phase as well, in the same space.
                     {"t": "label", "id": "state",
                      "s": ["pill", {"$": "brewing", "eq": 1,
                                     "then": "pill_on"}],
                      "when": gone_on("compact"),
                      "text": {"$": "phase"},
                      "transition": {"prop": "bg"}},
                     {"t": "label", "s": "read", "text": {"$": "shot_txt"}}]},
                {"t": "bar", "id": "shot_ml", "s": "shot",
                 "w": "fill", "h": "1.6mm",
                 "when": gone_on("compact"),
                 "value": {"$": "shot_ml", "min": 0, "max": 40}},
                # The third thing that moves and the third that says nothing
                # about time: the device keeps the last 16 readings of the
                # value the bar shows. `grow` rather than a height, so it is
                # a trace on a wide panel instead of the hairline a fixed
                # 5 mm gave, and it is what absorbs the difference between
                # one panel and the next.
                {"t": "line", "id": "shot_trace", "s": "trace",
                 "w": "fill", "grow": 1,
                 "when": gone_on("round"),
                 "trend": {"value": {"$": "shot_ml"}, "count": 16,
                           "min": 0, "max": 40}},
            ]}


def _pour():
    """A child of the root rather than of the row holding the two columns.

    The route has to be a child of an ancestor of both its ends and listed
    before them, so the row and the root are the only two candidates - and
    LVGL allots a flex gap to a route in either, even though it takes no
    width (#721). In the row that made the columns divide `W - 2g` and stop a
    gap short of the right margin the button reaches. Here it costs 1.5 mm of
    HEIGHT instead: the sheet's bottom margin measures 21 px against 12 px on
    the other three sides, at every geometry. That is not free, it is chosen -
    the bottom edge is the one a mounted panel shows worst and holds nothing
    critical (TOUCH.md rule 9), and a ragged right edge is the defect this
    change exists to remove. `justify` on the root does not reclaim it; the
    grown row takes the free space first."""
    return {"t": "line", "id": "pour", "s": "pour",
            "hidden": {"$": "brewing", "eq": 0},
            "when": gone_on("round"),
            "route": {"from": "tank_bar.s", "to": "shot.w"},
            "motion": {"kind": "flow", "count": 3,
                       "value": {"$": "pump_mlps", "min": 0, "max": 5}}}


def _middle():
    """The two columns. The pour is NOT a child of this row - see `_pour`,
    which is where it lives and why."""
    return {"t": "row", "w": "fill", "grow": 1, "gap": "1.5mm", "children": [
                # Left column: the boiler over the tank. Hidden whole on a
                # disc, where flex then hands the right column the width.
                {"t": "col", **COLUMN, "gap": "1.5mm",
                 "when": gone_on("round"), "align": "start", "children": [
                     _boiler_card(), _tank_meter()]},
                # Right column: the pressure gauge over the shot. These two
                # are the cards whose left edges have to agree, and being
                # siblings here is the whole of how they do.
                {"t": "col", **COLUMN, "gap": "1.5mm", "children": [
                    _pressure_card(), _shot_card()]},
            ]}


# The exemption both buttons share, carried by the one a round panel shows
# when nothing is brewing. Stated once because a `note` is kept verbatim in
# internal DRAM, and twice would say nothing the first does not.
ROUND_NOTE = ("7 mm on round: the inscribed square is 16 mm tall and the "
              "reading has to fit above the control")


def _action(verb, text, gone_when, note=None):
    """The control, in one of its two states. `gone_when` is the value of
    `brewing` that takes THIS button off the glass, so "Brew" carries 1 and
    "Stop" carries 0 - a state with no `brewing` at all reads as 0, which
    hides Stop and leaves the harmless one."""
    node = {"t": "button", "id": verb, "s": "brew", "text": text,
            "hidden": {"$": "brewing", "eq": gone_when},
            "on": {"tap": {"emit": verb}}}
    if note:
        node["note"] = note
    return node


def build_doc():
    # No title row. On a 3.5" panel a row holding the app's own name costs
    # 14% of the glass, and the name of the app is not something the app has
    # to draw (TOUCH.md rule 18). The phase moved onto the card it describes,
    # and the control below says Brew or Stop, so a panel too small for the
    # pill still has the machine's state on it.
    return {
        "lumilang": 1, "id": "espresso", "styles": _styles(),
        "root": {"t": "col", "s": "sheet", "w": "fill", "h": "fill",
                 "children": [
                     _pour(),
                     _middle(),
                     # Two buttons, not one with a bound label. One button
                     # whose text came from the state said "Stop" and emitted
                     # `brew`, so the verb and the word could disagree and
                     # the word could go stale on its own (TOUCH.md rule 7).
                     # Exactly one is ever on the glass, and a state with no
                     # `brewing` at all shows the harmless one.
                     _action("brew", "Brew", 1, ROUND_NOTE),
                     _action("stop", "Stop", 0),
                 ]},
    }


STATE = {"phase": "Brewing", "brewing": 1, "boiler_c": 93, "boiler_txt": "93°",
         "bar_dbar": 72, "bar_txt": "7.2 bar", "pump_mlps": 2,
         "tank_l": 1.4, "tank_txt": "1.4 L",
         "shot_ml": 36, "shot_txt": "36 ml"}


def _tank_reading(shot_ml):
    """The reservoir at this point in the shot - see NOTES.md for the
    numbers this assumes."""
    level = round(1.6 - shot_ml / 36 * 0.2, 2)
    return level, f"{level:.1f} L"


# A pour, as the device would receive it: one reading after another, ending at
# the state above. This is what renders the committed pictures, each reading
# applied in turn through the ordinary patch path - so the trace is one that
# actually happened rather than one reading repeated sixteen times. Sixteen
# readings for a sixteen-sample trend: a shorter run leaves the trace half
# empty, which reads as a rendering fault rather than as a shot that is
# still young.
_POUR = ((88, 0.0, 0), (90, 2.1, 0), (92, 4.3, 1), (93, 6.4, 2),
         (94, 8.2, 4), (94, 9.1, 6), (94, 9.0, 9), (93, 9.0, 12),
         (93, 8.9, 15), (93, 9.0, 18), (93, 8.8, 21), (92, 8.7, 24),
         (92, 8.4, 27), (93, 8.0, 30), (93, 7.6, 33), (93, 7.2, 36))
POUR = []
for _c, _b, _ml in _POUR:
    _tank_l, _tank_txt = _tank_reading(_ml)
    POUR.append(dict(STATE, boiler_c=_c, bar_dbar=round(_b * 10),
                      bar_txt=f"{_b:.1f} bar", shot_ml=_ml,
                      shot_txt=f"{_ml} ml", tank_l=_tank_l,
                      tank_txt=_tank_txt))


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, POUR))
