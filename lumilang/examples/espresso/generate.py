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
GAUGE = {"width": "5mm", "height": "5mm",
         "when": {"regular": {"width": "11mm", "height": "11mm"},
                  "wide": {"width": "22mm", "height": "22mm"}}}

# The screen is two columns and each column is one node, so a gauge and the
# card under it are siblings and cannot disagree about where the column
# starts. Two rows that each divide their own width can, and did: the shot
# card was 12 px out at 400x400 and 15 px at 480x320.
# `height` is not stated: a container stretches on its parent's cross axis
# already, and both forms render byte-identically at every geometry.
COLUMN = {"grow": 1}

# See NOTES.md for what this assumes.
TANK_CAPACITY_L = 2.0

# The tank rim's `radius`; `clip: true` holds the wave's fill inside it.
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
    node = {"type": "label", "class": "cap", "text": text}
    if gone:
        node["when"] = gone_on(*gone)
    return node


def _reading_block(cap, reading, gone, **layout):
    """The caption-over-reading pair inside a gauge's text block -
    `gauge_card()`'s row (graphic beside it) and `_tank_meter()`'s stack
    (graphic below it, south route needing the space above) build the same
    shape and differ only in the col's own layout (`**layout`) and which
    `when` classes hide the caption (`gone`)."""
    return {"type": "col", "gap": "0.4mm", **layout, "children": [
        caption(cap, *gone), {"type": "label", "class": "num", "text": reading}]}


def gauge_card(graphic, cap, reading, style="gaugecard", id=None, grow=None):
    """A gauge and its reading side by side, filling the card's width."""
    node = {"type": "row", "class": ["card", style],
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
        "card": {"background_color": "surface_2", "border_radius": "2.5mm", "padding": "1.5mm",
                 "gap": "1mm"},
        # Boiler's and pressure's base height, written once - the tank
        # meter is bespoke now (`_tank_meter()`) and does not use this
        # style at all. Stated rather than left to grow: a grown row has
        # no content floor, and at 320x240/167 that clipped the dial.
        # `hidden` stays a node `when`, not a style key, so taking a card
        # off a disc is unaffected.
        "gaugecard": {"height": "9mm", "gap": "1.5mm", "align": "center",
                      "when": {"regular": {"height": "16mm"},
                               "wide": {"height": "26mm"}}},
        # `fg`, not `muted`: the model states no floor for `muted/surface_2`,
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
        # `surface_2`, not `surface_3`: the shot card under it is `surface_3`, so
        # a surface_3 chip was invisible whenever it was not brewing - and
        # `transition` eased it politely into nothing. uicheck grades text
        # against its ground, never a ground against a ground, so nothing
        # would have caught it. Named, not inline: `pill_on` after it must win.
        "pill": {"background_color": "surface_2", "color": "fg", "border_radius": "4mm",
                 "padding": "1.2mm", "font": "caption"},
        "pill_on": {"background_color": "accent", "color": "on_accent"},
        "gauge": GAUGE,
        "brew": {"background_color": "accent", "color": "on_accent", "border_radius": "2.5mm",
                 "font": "title", "width": "fill", "height": "10mm",
                 "when": {"round": {"height": "7mm"}}},
    }


def _boiler_card():
    return gauge_card(
        # The stroke thickens with the panel because it is a physical
        # mark on physical glass, not because anything measured it.
        {"type": "arc", "id": "boiler", "width": "40%", "height": "fill",
         "style": {"arc_width": "1.6mm", "arc_color": "heat", "track_color": "surface_3",
                   "from": 135, "to": 45,
                   "when": {"compact": {"arc_width": "1.2mm"},
                            "wide": {"arc_width": "2.4mm"}}},
         "value": {"$": "boiler_c", "min": 20, "max": 130}},
        "Boiler", {"$": "boiler_txt"})


def _pressure_card():
    return gauge_card(
        {"type": "box", "class": "gauge", "children": [
            # Millimetres: a tick ring in device pixels is a hairline at 133 dpi, heavy at 461.
            {"type": "line", "class": "gauge",
             "style": {"stroke_color": "outline", "stroke_width": "0.3mm"},
             "ticks": {"count": 9, "from": 135, "to": 45,
                       "inner": 37, "outer": 48}},
            # Decibars, not bars. A bound magnitude is resolved as an integer,
            # so a needle bound to 0-12 can only ever point at a whole bar:
            # "7.2 bar" drew at 7.0, and the sequence's decay came out a
            # staircase while the number beside it moved every frame. The
            # units a document binds are its choice, and they set the
            # resolution it gets.
            {"type": "line", "id": "needle", "class": "gauge",
             "style": {"stroke_color": "fg", "stroke_width": "0.6mm"},
             "needle": {"value": {"$": "bar_dbar", "min": 0, "max": 120},
                        "from": 135, "to": 45, "length": 33}}]},
        "Pressure", {"$": "bar_txt"})


def _tank_meter():
    """The tank meter, bare on the sheet (no card background) so the pour's
    flow dots visibly start at the water, not at a card's edge. A row, not
    a stacked column: the caption+reading sits beside the graphic,
    top-aligned so it lines up with the graphic's own top edge."""
    meter = tank(value="tank_l", capacity=TANK_CAPACITY_L, style="gauge",
                 wave_style="gauge", id="tank_bar")
    meter["style"] = {"border_color": "outline", "border_width": "0.3mm",
                      "border_radius": f"{TANK_BORDER_RADIUS_MM:g}mm", "clip": True}
    meter["children"][0]["style"] = {"stroke_color": "water", "fill_color": "water"}
    return {"type": "row", "grow": 1, "align": "start",
            "padding": "1.5mm", "gap": "1.5mm", "children": [
                meter,
                _reading_block("Tank", {"$": "tank_txt"}, ("compact",),
                               align="start"),
            ]}


def _shot_card():
    return {"type": "col", "id": "shot", "class": "card", "style": {"background_color": "surface_3"},
            "grow": 1, "justify": "center", "children": [
                # This card is half the panel: on the bench that is 21 mm and
                # the pill and the reading do not both fit, so the reading
                # wins. The button below still says which way the machine is
                # pointing.
                {"type": "row", "width": "fill", "justify": "space_between",
                 "align": "center",
                 "when": {"compact": {"justify": "end"}}, "children": [
                     # The one `transition` in the file: the pill takes a
                     # second class while the machine is brewing, and the
                     # state role - not this document - owns how fast that
                     # lands. It says what the word "Shot" would have said
                     # and the phase as well, in the same space.
                     {"type": "label", "id": "state",
                      "class": ["pill", {"$": "brewing", "eq": 1,
                                     "then": "pill_on"}],
                      "when": gone_on("compact"),
                      "text": {"$": "phase"},
                      "transition_property": "background_color"},
                     {"type": "label", "text": {"$": "shot_txt"},
                      "style": {"color": "fg", "font": "numeral",
                                "when": {"compact": {"font": "title"}}}}]},
                # The one gradient in this document: the fill's near stop is
                # its own `accent` and `gradient_to` is where a finished shot lands,
                # so the colour carries how far through the pour this is.
                {"type": "bar", "id": "shot_ml",
                 "style": {"gradient_to": "heat", "gradient_direction": "to_right"},
                 "width": "fill", "height": "1.6mm",
                 "when": gone_on("compact"),
                 "value": {"$": "shot_ml", "min": 0, "max": 40}},
                # The third thing that moves and the third that says nothing
                # about time: the device keeps the last 16 readings of the
                # value the bar shows. `grow` rather than a height, so it is
                # a trace on a wide panel instead of the hairline a fixed
                # 5 mm gave, and it is what absorbs the difference between
                # one panel and the next.
                {"type": "line", "id": "shot_trace",
                 "style": {"stroke_color": "accent", "stroke_width": "0.5mm"},
                 "width": "fill", "grow": 1,
                 "when": gone_on("round"),
                 "poc_trend": {"value": {"$": "shot_ml"}, "count": 16,
                           "min": 0, "max": 40}},
            ]}


def _pour():
    """A child of the root, not of the row holding the two columns - a
    route needs a parent that is an ancestor of both its endpoints, and
    the root is the safer choice: putting it in the row instead costs
    width on the columns' own right edge, where the change is far more
    visible than the height it costs here on the sheet's bottom margin."""
    return {"type": "line", "id": "pour",
            "style": {"stroke_color": "cool", "stroke_width": "1.2mm"},
            "hidden": {"$": "brewing", "eq": 0},
            "when": gone_on("round"),
            "route": {"from": "tank_bar.s", "to": "shot.w"},
            "motion": {"kind": "flow", "count": 3,
                       "value": {"$": "pump_mlps", "min": 0, "max": 5}}}


def _middle():
    """The two columns. The pour is NOT a child of this row - see `_pour`,
    which is where it lives and why."""
    return {"type": "row", "width": "fill", "grow": 1, "gap": "1.5mm", "children": [
                # Left column: the boiler over the tank. Hidden whole on a
                # disc, where flex then hands the right column the width.
                {"type": "col", **COLUMN, "gap": "1.5mm",
                 "when": gone_on("round"), "align": "start", "children": [
                     _boiler_card(), _tank_meter()]},
                # Right column: the pressure gauge over the shot. These two
                # are the cards whose left edges have to agree, and being
                # siblings here is the whole of how they do.
                {"type": "col", **COLUMN, "gap": "1.5mm", "children": [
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
    node = {"type": "button", "id": verb, "class": "brew", "text": text,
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
        "lumilang": 1, "id": "espresso", "classes": _styles(),
        # Round `padding` is the inscribed square (TOUCH.md rule 13): the renderer does not inset it.
        "root": {"type": "col", "width": "fill", "height": "fill",
                 "style": {"padding": "2mm", "gap": "1.5mm", "route_gap": "1.5mm",
                           "when": {"round": {"padding": "3.4mm"}}},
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
