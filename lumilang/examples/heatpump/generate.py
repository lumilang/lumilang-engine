#!/usr/bin/env python3
"""Generate heatpump.lumi.json - a heat pump's screen.

Built from research/screens/heatpump.md and its three mockups (PR #732),
which are the approved design, not a sketch. One document, adapted with
`when` across 320x240, 480x320, 800x480 and a round panel - base values are
the smallest (compact) panel's, `when` patches up (TOUCH.md rule 15).

Two branches share the tree: `dashboard` (the card-based rect layout) and
`round_face` (the concentric-ring layout the round mockup uses), each
`hidden` unless the device is in (or is not) the `round` class - one tree,
only properties vary (SPEC.md section 4).

Everything a mode's colour touches - the headline, the round gauge's lit
arc, the flow/return numerals - reads one `mode` key through a shared,
nested `class` condition (`MODE`, `INK`, `ARC_INK` below), the same technique
espresso's pill uses for one flag instead of four.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

# mode: 1 heating, 2 defrost, 3 hot water, else standby/idle.


def mode_ref(defrost, heating, hotwater, idle):
    """A nested `then`/`else` nested condition picking a style by `mode` -
    the same shape a document already needs for one flag (espresso's pill);
    four states just means three `else` links, not a new mechanism."""
    return {"$": "mode", "eq": 2, "then": defrost,
            "else": {"$": "mode", "eq": 1, "then": heating,
                     "else": {"$": "mode", "eq": 3, "then": hotwater,
                              "else": idle}}}


INK = mode_ref("c_cool", "c_heat", "c_accent", "c_fg")
ARC_INK = mode_ref("a_cool", "a_heat", "a_accent", "a_muted")
# @req UI-11 - Temperature meaning travels with the reading, not the mode.
def temp_ink(key):
    return {"$": key, "eq": 1, "then": "c_heat", "else": "c_cool"}


FLOW_INK = temp_ink("flow_temp")
RETURN_INK = temp_ink("return_temp")


def gone_on(*classes):
    return {c: {"hidden": True} for c in classes}


def gone_below_wide():
    """Hidden at compact and regular, visible at wide - and `regular` and
    `wide` are not exclusive (an 800x480 panel is both, TOUCH.md section 4),
    so the wide case needs its own explicit override back to visible rather
    than inheriting `regular`'s hide as the last word."""
    return {"compact": {"hidden": True}, "regular": {"hidden": True},
            "wide": {"hidden": False}}


def cap(text, s="cap", gone=(), **extra):
    node = {"type": "label", "class": s, "text": text}
    if s is None:
        del node["class"]
    node.update(extra)
    if gone:
        node["when"] = gone_on(*gone)
    return node


def _styles():
    return {
        "card": {"background-color": "surface-2", "border-radius": "2mm", "padding": "0.5mm", "gap": "0.4mm",
                 "when": {"regular": {"padding": "0.8mm", "gap": "0.6mm"},
                          "wide": {"padding": "1.5mm", "gap": "0.8mm"}}},
        "cap": {"font": "caption", "color": "fg"},
        "title_lbl": {"font": "title", "color": "fg"},
        "c_cool": {"color": "cool"}, "c_heat": {"color": "heat"},
        "c_accent": {"color": "accent"}, "c_fg": {"color": "fg"},
        "a_cool": {"arc-color": "cool"}, "a_heat": {"arc-color": "heat"},
        "a_accent": {"arc-color": "accent"}, "a_muted": {"arc-color": "muted"},
        "headline": {"font": "title", "when": {"wide": {"font": "display"}}},
        "rowlabel": {"font": "label", "color": "fg", "width": "11mm"},
        "rowvalue": {"font": "label", "color": "fg", "width": "15mm",
                     "text-align": "end",
                     "when": {"regular": {"font": "title"}, "wide": {"font": "title"}}},
        "dashcol": {"gap": "1mm", "when": {"wide": {"gap": "1.5mm", "grow": 1, "height": "fill"}}},
        # A bar's fill (the part the value sweeps) is always the device's
        # accent as its near stop - not a document-settable property - so
        # this reads accent-to-heat, warming as the reading rises, rather
        # than a genuine cool-to-heat pair. NOTES.md says so plainly.
        "flowbar": {"width": "fill", "grow": 1, "height": "2.6mm", "gradient-to": "heat",
                    "gradient-direction": "to-right", "when": {"wide": {"height": "3mm"}}},
        "ctrl": {"height": "7mm", "border-radius": "2mm", "font": "label",
                 "when": {"regular": {"height": "8mm"}, "wide": {"height": "10mm"}}},
        "ctrl_primary": {"background-color": "accent", "color": "on-accent"},
        # Not `bg: warn`: it has no `on_warn` partner, and `on-accent` on it
        # measures below the button-text APCA floor in every direction/mode
        # (theme.py, as low as Lc 55.18 at night). @req UI-11
        "boosting": {"background-color": "accent-container", "color": "on-accent-container"},
    }


# --------------------------------------------------------------------- head

def _header():
    def stat(cap_txt, val_txt, reserve, val_s="cap", gone=()):
        # reserve: the widest reading, so the header does not re-centre as it changes
        node = {"type": "row", "height": "hug", "gap": "0.6mm", "align": "center",
                "children": [cap(cap_txt), cap(val_txt, s=val_s, reserve=reserve, **{"text-align": "end"})]}
        if gone:
            node["when"] = gone_on(*gone)
        return node

    return {"type": "row", "align": "center", "gap": "1.2mm", "children": [
        {"type": "label", "style": {"font": "icon", "color": "fg"}, "text": "\ue5c6"},
        {"type": "label", "class": "title_lbl", "text": "Heat pump"},
        stat("outside", {"$": "outside_txt"}, "-88.8°", "c_cool"),
        {**stat("inside", {"$": "inside_txt"}, "88.8°"),
         "when": gone_below_wide()},
        {"type": "spacer"},
        cap({"$": "time_txt"}),
    ]}


# ------------------------------------------------------------------- state

def _state_card():
    return {"type": "row", "class": "card", "children": [
        {"type": "col", "height": "hug", "gap": "0.3mm", "children": [
            cap("right now"),
            {"type": "label", "class": ["headline", INK], "text": {"$": "mode_txt"}},
            cap({"$": "elapsed_txt"}, gone=("compact",)),
        ]},
        {"type": "spacer"},
        {"type": "col", "height": "hug", "gap": "0.3mm", "align": "end", "children": [
            cap("drawing"),
            {"type": "row", "width": "hug", "gap": "0.6mm", "align": "center",
             "children": [
                {"type": "label", "class": "title_lbl",
                 "text": {"$": "kw_in_txt"}},
                cap("kW"),
            ]},
            {**cap({"$": "kw_out_txt"}), "when": gone_below_wide()},
        ]},
    ]}


# --------------------------------------------------------------- flow/ret.

def _bar_row(label_txt, key, value_s):
    return {"type": "row", "gap": "1.2mm", "align": "center", "children": [
        {"type": "label", "class": "rowlabel", "text": label_txt},
        {"type": "bar", "id": key, "class": "flowbar",
         "value": {"$": key, "min": 20, "max": 55}},
        {"type": "label", "class": ["rowvalue", value_s], "text": {"$": f"{key}_txt"}},
    ]}


def _flowreturn_card():
    return {"type": "col", "class": "card", "children": [
        {"type": "row", "children": [
            cap("radiator circuit"),
            {"type": "spacer"},
            {"type": "row", "gap": "0.6mm", "children": [
                cap("target"), cap({"$": "target_txt"}),
                cap("· dT"), cap({"$": "dt_txt"}),
            ], "when": gone_on("compact")},
        ]},
        _bar_row("Flow", "flow", FLOW_INK),
        _bar_row("Return", "return", RETURN_INK),
        {"type": "row", "height": "hug", "justify": "space-between", "when": gone_below_wide(),
         "children": [cap("20°"), cap("55°")]},
    ]}


# ------------------------------------------------------------------- curve

def _curve_card():
    return {"type": "col", "class": "card", "height": "fill", "hidden": True,
            "when": {"wide": {"hidden": False, "grow": 1}}, "children": [
                {"type": "row", "children": [
                    cap("weather curve"), {"type": "spacer"},
                    cap({"$": "curve_caption_txt"}),
                ]},
                {"type": "line", "width": "58mm", "height": "26mm",
                 "style": {"stroke-color": "accent", "stroke-width": "0.6mm"},
                 "points": [[0, 22], [19, 31], [38, 40], [57, 53],
                            [76, 66], [100, 79]]},
                {"type": "row", "justify": "space-between",
                 "children": [cap("-10° out"), cap("+16° out")]},
                {"type": "row", "justify": "space-between", "children": [
                    cap({"$": "wants_txt"}),
                    cap({"$": "running_txt"}, s="c_heat"),
                ]},
            ]}


def _cop_card():
    return {"type": "col", "class": "card", "when": {"compact": {"hidden": True}},
            "children": [
        # Wide gets its own header line (caption left, "today" right, as the
        # 800x480 mockup has it); every other class folds both captions into
        # the one row below instead - the 480x320 mockup's own shape, and
        # the row height a 320-tall panel can actually spare.
        {"type": "row", "hidden": True, "when": {"wide": {"hidden": False}},
         "children": [cap("heat out per kW in"), {"type": "spacer"},
                      cap({"$": "cop_today_txt"})]},
        {"type": "row", "gap": "1.4mm", "align": "center", "children": [
            cap("heat per kW in", gone=("wide",)),
            {"type": "label", "text": {"$": "cop_txt"},
             "style": {"font": "label", "color": "ok",
                       "when": {"wide": {"font": "display"}}}},
            {"type": "bar", "id": "cop", "width": "fill", "grow": 1, "height": "2.2mm",
             "when": {"wide": {"height": "2.6mm"}},
             "value": {"$": "cop", "min": 1, "max": 5}},
            cap({"$": "cop_today_txt"}, gone=("wide",)),
        ]},
        {"type": "row", "height": "hug", "justify": "space-between", "hidden": True,
         "when": {"wide": {"hidden": False}},
         "children": [cap("1"), cap("poor 2"), cap("good 4"), cap("5")]},
    ]}


def _daystrip_card():
    return {"type": "row", "class": "card", "hidden": True,
            "when": {"wide": {"hidden": False}}, "children": [
                cap("the last 24 hours"), {"type": "spacer"},
                cap({"$": "daysum_txt"}),
            ]}


# ---------------------------------------------------------------- controls

def _boost_buttons(id_prefix, extra):
    """Two buttons, not one whose label is bound - the same shape espresso's
    Brew/Stop uses: a bound label alone can go stale independently of what
    the button actually does, but two nodes each hidden on the opposite
    `boost_active` value can never disagree with the action they emit."""
    off = {"type": "button", "id": f"{id_prefix}_on", "class": ["ctrl", "ctrl_primary"],
           "text": "Boost water", "hidden": {"$": "boost_active", "eq": 1},
           "on": {"tap": {"emit": "boost.on"}}, **extra}
    on = {"type": "button", "id": f"{id_prefix}_off", "class": ["ctrl", "ctrl_primary", "boosting"],
          "text": "Cancel boost",
          "hidden": {"$": "boost_active", "eq": 0},
          "on": {"tap": {"emit": "boost.off"}}, **extra}
    return [off, on]


def _controls():
    return {"type": "row", "gap": "2mm", "height": "7mm",
            "when": {"regular": {"height": "8mm"}, "wide": {"height": "10mm"}},
            "children": [
        *_boost_buttons("boost", {"width": "fill", "grow": 1}),
        {"type": "button", "id": "curve_btn", "class": "ctrl", "width": "fill", "grow": 1,
         "text": "Curve", "hidden": True,
         "when": {"regular": {"hidden": False}, "wide": {"hidden": True}},
         "on": {"tap": {"emit": "curve"}}},
        {"type": "button", "id": "down", "class": "ctrl", "width": "9mm", "text": "-",
         "hidden": True,
         "when": {"regular": {"hidden": False}, "wide": {"hidden": False}},
         "on": {"tap": {"emit": "setpoint.down"}}},
        {"type": "button", "id": "setpoint", "class": "ctrl", "width": "18mm",
         "hidden": True,
         "when": {"regular": {"hidden": False}, "wide": {"hidden": False}},
         "text": {"$": "setpoint_txt"}, "on": {"tap": {"emit": "setpoint"}}},
        {"type": "button", "id": "up", "class": "ctrl", "width": "9mm", "text": "+",
         "hidden": True,
         "when": {"regular": {"hidden": False}, "wide": {"hidden": False}},
         "on": {"tap": {"emit": "setpoint.up"}}},
    ]}


# ---------------------------------------------------------------- dashboard

def _dashboard():
    # `grow` only means something once `columns` is the `row` `wide` makes it -
    # stacked (every other class), each column is simply as tall as its own
    # cards, which is what leaving `grow` off there gives for free.
    col_a = {"type": "col", "class": "dashcol",
             "children": [_state_card(), _flowreturn_card(), _controls()]}
    col_b = {"type": "col", "class": "dashcol",
             "children": [_curve_card(), _cop_card()]}
    # Stacked (every class but `wide`), `columns` just hugs its own content -
    # correct for a column of cards. Once `wide` makes it a `row`, it needs
    # a real height of its own before an `h: "fill"` child (col_b, and the
    # curve's box below that) has anything concrete to fill; `grow: 1` takes
    # what the header and day-strip leave.
    cols = {"type": "col", "gap": "1mm", "children": [col_a, col_b],
            "when": {"wide": {"type": "row", "grow": 1, "gap": "1.5mm"}}}
    return {"type": "col", "id": "dashboard", "width": "fill", "height": "fill",
            "gap": "1.5mm", "when": {"round": {"hidden": True}},
            "children": [_header(), cols, _daystrip_card()]}


# ---------------------------------------------------------------- round face

def _round_gauge():
    # A `line` carrying `ticks` or `needle` refuses a relative size (TOUCH.md
    # rule 15) - the round gauge box is the one graphic here stated in
    # millimetres for that reason.
    return {"type": "box", "style": {"width": "44mm", "height": "44mm"}, "children": [
        {"type": "arc", "id": "flow_ring", "class": ARC_INK,
         "style": {"track-color": "surface-3", "arc-width": "2.4mm", "from": 135,
                   "to": 45, "arc-knob": False},
         "width": "44mm", "height": "44mm",
         "value": {"$": "flow", "min": 20, "max": 55}, "children": [
             {"type": "arc", "id": "defrost_ring",
              "style": {"width": "84%", "height": "84%", "track-color": "surface-2",
                        "arc-color": "warn", "arc-width": "1.4mm", "from": 270,
                        "to": 270, "arc-knob": False},
              "value": {"$": "defrost_pct", "min": 0, "max": 100},
              "hidden": {"$": "mode", "ne": 2}},
         ]},
        {"type": "line", "id": "target_notch",
         "style": {"stroke-color": "fg", "stroke-width": "0.6mm"},
         "width": "44mm", "height": "44mm",
         "needle": {"value": {"$": "target", "min": 20, "max": 55},
                    "from": 135, "to": 45, "length": 48}},
    ]}


def _round_tri():
    def col(cap_txt, val_key, val_s="cap", **val):
        return {"type": "col", "align": "center", "width": "13mm", "height": "hug", "children": [
            cap(cap_txt), cap({"$": val_key}, s=val_s, **val)]}
    return {"type": "row", "gap": "0.8mm", "justify": "center", "children": [
        col("flow", "flow_txt", FLOW_INK),
        col("return", "return_txt", RETURN_INK),
        col("today", "today_txt", None, style={"color": "ok"}),
    ]}


def _round_face():
    face_text = {"type": "col", "width": "fill", "height": "fill", "align": "center",
                 "justify": "center", "gap": "0.6mm", "padding": "6mm", "children": [
                     cap("right now"),
                     {"type": "label", "class": ["headline", INK], "text": {"$": "mode_txt"}},
                     {"type": "label", "class": "cap", "max-lines": 2, "text-align": "center",
                      "text": {"$": "state_sub_txt"}},
                     {"type": "label", "style": {"font": "label", "color": "fg"},
                      "text": {"$": "state_time_txt"}},
                     cap({"$": "state_note_txt"}, hidden={"$": "mode", "ne": 2}),
                     _round_tri(),
                     *_boost_buttons("boost_round", {"width": "hug", "min-width": "26mm"}),
                 ]}
    gauge_wrap = {"type": "col", "width": "fill", "height": "fill", "align": "center",
                  "justify": "center", "children": [_round_gauge()]}
    return {"type": "box", "id": "round_face", "width": "fill", "height": "fill",
            "hidden": True, "when": {"round": {"hidden": False}},
            "children": [gauge_wrap, face_text]}


def build_doc():
    return {
        "lumilang": 1, "id": "heatpump", "classes": _styles(),
        "root": {"type": "col", "width": "fill", "height": "fill",
                 "style": {"padding": "1.3mm", "gap": "0.8mm",
                           "when": {"regular": {"padding": "1.6mm", "gap": "1mm"},
                                    "wide": {"padding": "2mm", "gap": "1.5mm"}}},
                 "children": [_dashboard(), _round_face()]},
    }


# Heating, matching heatpump-800x480.html / heatpump-480x320.html exactly.
STATE = {
    "mode": 1, "mode_txt": "Heating",
    "outside_txt": "-2.0°", "inside_txt": "20.8°",
    "time_txt": "14:22",
    "elapsed_txt": "42 min · 20.8 to 21.0°",
    "kw_in_txt": "0.94", "kw_out_txt": "3.2 kW of heat",
    "target_txt": "44.3°", "dt_txt": "5.3 K",
    "flow": 42, "flow_txt": "42.1°",
    "return": 37, "return_txt": "36.8°",
    "flow_temp": 1, "return_temp": 0,
    "target": 44,
    "cop": 3, "cop_txt": "3.4", "cop_today_txt": "today 3.1",
    "curve_caption_txt": "what -2.0° out asks for",
    "wants_txt": "wants 44.3°", "running_txt": "running 42.1°",
    "setpoint_txt": "21.0°",
    "daysum_txt": "3 defrosts · 11 starts",
    "defrost_pct": 0,
    "state_sub_txt": "keeping the radiators at temperature",
    "state_time_txt": "42 min this cycle",
    "state_note_txt": "",
    "today_txt": "3.1",
    "boost_active": 0,
}

# A second, defrost scenario - matching heatpump-round-400.html exactly.
# Not wired into renders.conf (one state file renders every geometry there);
# rendered separately, by hand, over the round geometry only.
DEFROST_STATE = dict(STATE, mode=2, mode_txt="Defrost",
                      flow=28, flow_txt="28.4°", flow_temp=0, return_temp=1,
                      defrost_pct=58,
                      state_sub_txt="melting ice off the unit outside",
                      state_time_txt="about 6 min left",
                      state_note_txt="the radiators warm up again after",
                      elapsed_txt="6 min · defrosting")
DEFROST_STATE["return"] = 31
DEFROST_STATE["return_txt"] = "31.0°"

# A third variant, proving the boost toggle actually shows both states -
# same scenario as STATE otherwise, boost_active flipped.
BOOST_STATE = dict(STATE, boost_active=1)


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE,
                  extra={"heatpump.defrost.state.json": DEFROST_STATE,
                         "heatpump.boost.state.json": BOOST_STATE}))
