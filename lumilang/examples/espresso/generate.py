#!/usr/bin/env python3
"""Generate espresso.lumi.json - an espresso machine's screen.

Two things at once. It is the motion model's worked example (UI-35): the
document contains exactly two motion words - the `flow` on the pour and the
`transition` on the pill - and no duration. And it is the first example in
this directory to carry `when` (TOUCH.md rule 15), which is why the same file
composes on a 36 mm-tall bench panel, a 152 mm-wide one and a 23 mm disc.

Nothing that draws a value states a fixed size unless the renderer makes it:
the boiler arc and the shot trend are `fill`/`grow` and recompute from the box
they land in. The pressure dial is the exception and says why at `GAUGE`.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


# A `line` with `ticks` or `needle` refuses a relative size - it warns and is
# not drawn (#707) - so the dial alone is a length, varied by size class
# (TOUCH.md rule 15). Each size fits GAUGE_ROW below minus the card's
# 2 x 1.5 mm of padding; a box that does not fit is clipped, and what goes is
# the outer tick ring.
GAUGE = {"w": "5mm", "h": "5mm",
         "when": {"regular": {"w": "11mm", "h": "11mm"},
                  "wide": {"w": "22mm", "h": "22mm"}}}

# The band states its height rather than taking a `grow` share: flex gives a
# grown row no content floor, so at 320x240/167 it came out 8.4 mm and clipped
# the dial. Stated per class, GAUGE can be checked against it.
GAUGE_ROW = {"h": "9mm",
             "when": {"regular": {"h": "16mm"}, "wide": {"h": "26mm"},
                      "round": {"hidden": True}}}

# The two cards on the water path take a share of the row and `justify:
# between` hands the rest to the gap between them - which is the pour's
# whole length. Percentages rather than `grow` for exactly that reason: two
# growing cards leave the route the container's `gap` and nothing else,
# which is how the first version of this screen ended up with a 10 px pour.
TANK_W, SHOT_W = "24%", "46%"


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


def gauge_card(graphic, cap, reading):
    """A gauge and its number side by side, filling the card.

    The previous version put an 11 mm graphic alone in a card and centred it,
    so the card was mostly empty at every size and the number was somewhere
    else or nowhere. Reading and graphic in one row is what makes the card's
    width do work."""
    return {"t": "row", "s": "card", "grow": 1, "h": "fill", "align": "center",
            "gap": "1.5mm", "children": [
                graphic,
                {"t": "col", "grow": 1, "gap": "0.4mm",
                 "justify": "center", "children": [
                    caption(cap, "compact", "round"),
                    {"t": "label", "s": "num", "text": reading}]}]}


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


def _gauges():
    """Boiler and pressure. The arc is `fill` and grows with its card; the
    dial cannot, and `GAUGE` says why."""
    return {"t": "row", "w": "fill", "gap": "1.5mm", **GAUGE_ROW,
            "children": [
                gauge_card(
                    {"t": "arc", "id": "boiler", "s": "boiler",
                     "w": "40%", "h": "fill",
                     "value": {"$": "boiler_c", "min": 20, "max": 130}},
                    "Boiler", {"$": "boiler_txt"}),
                gauge_card(
                    {"t": "box", "s": "gauge", "children": [
                        {"t": "line", "s": ["dial", "gauge"],
                         "ticks": {"count": 9, "from": 135, "to": 45,
                                   "inner": 74, "outer": 96}},
                        # Decibars, not bars. A bound magnitude is resolved
                        # as an integer, so a needle bound to 0-12 can only
                        # ever point at a whole bar: "7.2 bar" drew at 7.0,
                        # and the sequence's decay came out a staircase while
                        # the number beside it moved every frame. The units a
                        # document binds are its choice, and they set the
                        # resolution it gets.
                        {"t": "line", "id": "needle", "s": ["needle", "gauge"],
                         "needle": {"value": {"$": "bar_dbar", "min": 0,
                                              "max": 120},
                                    "from": 135, "to": 45, "length": 66}}]},
                    "Pressure", {"$": "bar_txt"}),
            ]}


def _shot_card():
    return {"t": "col", "id": "shot", "s": ["card", "hero"],
            "w": SHOT_W, "h": "fill", "justify": "center",
            "when": {"round": {"w": "fill"}}, "children": [
                # On the bench panel this card is 17 mm wide: the pill and
                # the reading do not both fit, and the reading wins. The
                # button below still says which way the machine is pointing.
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


def _water_path():
    """The water path, and the only band a round panel keeps.

    `route` gives the pour its points on any geometry, `flow` is the second
    and last motion word, and it is off the screen entirely unless a shot is
    pulling."""
    return {"t": "row", "w": "fill", "grow": 4, "align": "center",
            "justify": "between", "children": [
                {"t": "line", "id": "pour", "s": "pour",
                 "hidden": {"$": "brewing", "eq": 0},
                 "when": gone_on("round"),
                 "route": {"from": "tank.e", "to": "shot.w"},
                 "motion": {"kind": "flow", "count": 3,
                            "value": {"$": "pump_mlps", "min": 0, "max": 5}}},
                {"t": "col", "id": "tank", "s": "card", "w": TANK_W,
                 "align": "center", "justify": "center", "h": "fill",
                 "when": gone_on("round"), "children": [
                     caption("Tank"),
                     {"t": "label", "s": "num", "text": {"$": "tank_txt"}}]},
                _shot_card(),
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
                     _gauges(),
                     _water_path(),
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
         "tank_txt": "1.4 L",
         "shot_ml": 36, "shot_txt": "36 ml"}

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
POUR = [dict(STATE, boiler_c=c, bar_dbar=round(b * 10),
             bar_txt=f"{b:.1f} bar", shot_ml=ml, shot_txt=f"{ml} ml")
        for c, b, ml in _POUR]


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, POUR))
