#!/usr/bin/env python3
"""Generate physical_controls.lumi.json - push buttons, switches, knobs and instruments drawn as hardware.

Thirteen components (UI-58), every part of them a `shapes` child (UI-59) so a
control costs one or two widgets. Materials - black plastic, turned aluminium,
ivory meter faces, an amber lamp - are fixed colours and stay the same in light
and dark mode; only the faceplate and its printing are theme tokens. Light comes
from the upper left: every ramp is lighter at the top and every part casts a
soft shadow down and right. A press sinks the cap: a second drawing shown by a
`while pressed` opacity look (UI-66), no transform layer. `-amp` composes them
into an amplifier front panel.
"""
from pathlib import Path
import sys

EXAMPLES = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(EXAMPLES))
from _common import knob_drag, main  # noqa: E402

CIRCLE = 256
ROUND_HIDE = {"round": {"hidden": True}}
# Materials are fixed colours, not tokens (SPEC "Colour": a hex literal is a colour that is not a role):
# a black knob is black on any faceplate. Only the faceplate and its printing follow the theme.
# Every ramp runs light at the top: the light sits above and to the left, so shadows fall down and right.
def ramp(hi, lo):
    return {"background_color": hi, "gradient_to": lo, "gradient_direction": "to_bottom"}


ALU = ramp("#f3f2ee", "#a3a29d")        # turned aluminium
ALU_IN = ramp("#a3a29d", "#e6e5e0")     # the same, seen in a recess: lit from below
BLACK = ramp("#4d4c49", "#1c1b1a")      # black plastic
BLACK_IN = ramp("#1c1b1a", "#3a3936")
IVORY = ramp("#f5eedc", "#e0d3b2")      # a meter face
KEYCAP = ramp("#f0ede6", "#d8d4cb")     # light grey key plastic: its dark end still holds INK at Lc 75
KEYCAP_IN = ramp("#d8d4cb", "#ebe8e1")
RED = ramp("#de4a3f", "#8e211b")
RED_IN = ramp("#8e211b", "#c43a30")
AMBER = ramp("#ffd78a", "#ff9c1e")      # a lit lamp, the panel's one accent
LENS_OFF = ramp("#7b6a55", "#463a2d")
WELL, RIM, ALU_EDGE, INK, PRINT, SCARLET = "#141413", "#5f5e5a", "#7c7b76", "#2b2926", "#ece9e1", "#b3302a"
EDGE = {"border_width": 1, "border_color": RIM}
SHADOW = {"background_color": "#000000", "background_opacity": 26}


def box(w, h, at=(50, 50), **style):
    n = {"type": "box", "width": w, "height": h, "at": list(at) if isinstance(at, tuple) else at}
    if style:
        n["style"] = style
    return n


def disc(d, at=(50, 50), **style):
    return box(f"{d}%", f"{d}%", at, border_radius=CIRCLE, **style)


def poly(points, **kw):
    return {"type": "polygon", "points": points, **kw}


def group(children, **kw):
    return {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": children, **kw}


def layer(children, **style):
    """A plain box around drawings, so a look can hide them: a `shapes` node's own opacity is not drawn."""
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "children": children,
            **({"style": style} if style else {})}


def legend(text, color="fg", font="caption", at=(50, 50)):
    return {"type": "label", "text": text, "at": list(at), "style": {"font": font, "color": color}}


def pressed_pair(up, down):
    """At rest the up drawing; while the finger holds the control, the down one."""
    return [layer(up, **{"while": [{"state": "pressed", "opacity": 0, "duration": 0}]}),
            layer(down, opacity=0, **{"while": [{"state": "pressed", "opacity": 100, "duration": 0}]})]


def sizes(regular, compact, wide, rnd=None, h=None):
    """A root's own size per size class: LumiLang has no aspect ratio, so a round part states both sides."""
    hs = h or (regular, compact, wide, rnd)
    s = {"width": regular, "height": hs[0],
         "when": {"compact": {"width": compact, "height": hs[1]}, "wide": {"width": wide, "height": hs[2]}}}
    if rnd:
        s["when"]["round"] = {"width": rnd, "height": hs[3] or rnd}
    return s


def contact(radius=CIRCLE):
    """The finger's contact shadow: the control's own box darkens behind it while pressed (TOUCH.md 6)."""
    # rests on bg, not black: a legend inside is graded against the resting colour, whatever its opacity
    return {"background_color": "bg", "background_opacity": 0, "border_radius": radius,
            "while": [{"state": "pressed", "background_color": "#000000", "background_opacity": 30, "duration": 0}]}


def flip(key):
    return {"set": {key: {"expr": f"1 - {key}"}}, "emit": key}


BTN = sizes("9mm", "8mm", "14mm", "12mm")

# ---------------------------------------------------------------- controls


def push_dome():
    """A red dome in an aluminium collar. Pressed it sinks: smaller, lower, ramp reversed, so the dark well shows above it."""
    up = [group([disc(96, (53, 56), **SHADOW), disc(100, **ALU, border_width=1, border_color=ALU_EDGE), disc(84, background_color=WELL),
                 disc(74, (50, 46), **RED, border_width=1, border_color="#6e1813"),
                 box("28%", "11%", (42, 28), border_radius=CIRCLE, background_color="#ffffff", background_opacity=40)])]
    down = [group([disc(100, **ALU, border_width=1, border_color=ALU_EDGE), disc(84, background_color=WELL),
                   disc(66, (50, 55), **RED_IN, border_width=1, border_color="#6e1813")])]
    return {"root": {"type": "box", "padding": 0, "style": {**BTN, **contact()}, "on": {"tap": {"emit": "press"}},
                     "children": pressed_pair(up, down)}}


def lamp_key():
    """A jewel lamp in a chrome bezel: unlit a smoked amber lens with a glint, lit amber with a glow ring."""
    lit = {"$": "on", "eq": 1}
    g = group([disc(92, (53, 56), **SHADOW),
               {"type": "box", "width": "100%", "height": "100%", "class": {**lit, "then": "glow_on", "else": "clear"}},
               disc(88, **ALU, border_width=1, border_color=ALU_EDGE), disc(72, background_color=WELL),
               {"type": "box", "width": "62%", "height": "62%", "at": [50, 50], "class": {**lit, "then": "lens_on", "else": "lens_off"}},
               {"type": "box", "width": "22%", "height": "10%", "at": [42, 32], "class": {**lit, "then": "spec_on", "else": "spec_off"}}])
    classes = {
        "glow_on": {"border_radius": CIRCLE, "background_color": "#ffb23e", "background_opacity": 40},
        "clear": {"border_radius": CIRCLE, "background_opacity": 0},
        "lens_on": {"border_radius": CIRCLE, **AMBER, "border_width": 1, "border_color": "#d97a06"},
        "lens_off": {"border_radius": CIRCLE, **LENS_OFF, "border_width": 1, "border_color": "#2e261d"},
        "spec_on": {"border_radius": CIRCLE, "background_color": "#ffffff", "background_opacity": 70},
        "spec_off": {"border_radius": CIRCLE, "background_color": "#ffffff", "background_opacity": 25},
    }
    return {"classes": classes, "root": {"type": "box", "padding": 0, "style": {**BTN, **contact()},
                                         "on": {"tap": flip("on")}, "children": [g]}}


LEVER = {"t": {"expr": "on", "ease": {"duration": 120}}}


def bat_lever(base=50):
    """A chrome bat-handle lever through its pivot, read from the group's eased `t` (LEVER): up at 1, turned 180 degrees at 0."""
    turn = {"expr": "180 - t * 180"}
    ys = (f"{base + 32} - t * 64", f"{base + 38} - t * 64")
    return [{"type": "box", "width": "16%", "height": "10%", "style": {"border_radius": CIRCLE, **SHADOW, "background_opacity": 35},
             "at": {"x": 54, "y": {"expr": ys[1]}}},
            poly([[46, base], [54, base], [56, base - 30], [44, base - 30]], rotate=turn,
                 style={"fill_color": "#d9d8d3", "stroke_color": ALU_EDGE, "stroke_width": 1}),
            {"type": "box", "width": "18%", "height": "18%", "style": {"border_radius": CIRCLE, **ALU,
                                                                    "border_width": 1, "border_color": ALU_EDGE},
             "at": {"x": 50, "y": {"expr": ys[0]}}}]


def bat_toggle():
    nut = [{"radius": 34, "angle": a} for a in range(30, 390, 60)]
    g = group([disc(70, (53, 56), **SHADOW), poly(nut, style={"fill_color": "#9a9994", "stroke_color": RIM, "stroke_width": 1}),
               disc(48, **ALU, border_width=1, border_color=ALU_EDGE), disc(30, background_color=WELL)] + bat_lever(), binding=LEVER)
    return {"root": {"type": "box", "padding": 0, "style": {**BTN, **contact()}, "on": {"tap": flip("on")},
                     "children": [g, legend("I", at=(88, 14)), legend("O", at=(88, 86))]}}


def rocker_switch():
    """A black rocker in its bezel: the pressed-in half is flat and dark, the raised half carries the ramp and casts onto the crease."""
    on = {"$": "on", "eq": 1}
    g = group([box("74%", "100%", (52, 52), border_radius="1.2mm", **SHADOW),
               box("74%", "100%", border_radius="1.2mm", background_color=WELL, border_width=1, border_color=RIM),
               {"type": "box", "width": "60%", "height": "44%", "at": [50, 28], "class": {**on, "then": "sunk", "else": "raised"}},
               {"type": "box", "width": "60%", "height": "44%", "at": [50, 72], "class": {**on, "then": "raised", "else": "sunk"}},
               {"type": "box", "width": "60%", "height": "6%", "at": {"x": 50, "y": {"expr": "on ? 47 : 53"}},
                "style": {**SHADOW, "background_opacity": 55}},
               box("6%", "18%", (50, 28), background_color=PRINT, border_radius=CIRCLE),
               box("18%", "18%", (50, 72), border_radius=CIRCLE, background_opacity=0, border_width=2, border_color=PRINT)])
    classes = {"sunk": {"border_radius": "0.6mm", "background_color": "#242322"},
               "raised": {"border_radius": "0.6mm", **BLACK, **EDGE}}
    return {"classes": classes, "root": {"type": "box", "padding": 0, "style": {**sizes("9mm", "8mm", "14mm", h=("12mm", "11mm", "19mm", None)),
                                                                               **contact("1.2mm")},
                                         "on": {"tap": flip("on")}, "children": [g]}}


def guard_switch():
    """A toggle under a red flip cover. Closed, the whole face lifts the cover; open, the lever below flips and the raised cover closes."""
    hinge = box("84%", "8%", (50, 38), border_radius="0.5mm", **ALU, border_width=1, border_color=ALU_EDGE)
    sw = group([box("64%", "96%", border_radius="1mm", background_color=WELL, border_width=1, border_color=RIM),
                disc(40, **ALU)] + bat_lever(), height="62%", at=[50, 69], binding=LEVER)
    closed = group([box("84%", "62%", (52, 71), border_radius="1.2mm", **SHADOW),
                    box("84%", "62%", (50, 69), border_radius="1.2mm", background_color="#c4362c", background_opacity=60,
                        border_width=2, border_color="#8e211b"),
                    box("70%", "4%", (50, 46), border_radius=CIRCLE, background_color="#ffffff", background_opacity=35), hinge],
                   hidden={"$": "open", "eq": 1})
    opened = group([box("84%", "30%", (50, 18), border_radius="1.2mm", background_color="#c4362c", background_opacity=85,
                        border_width=2, border_color="#8e211b"), hinge], hidden={"$": "open", "ne": 1})
    pressed = contact("1.2mm")
    lift = {"type": "box", "id": "lift", "width": "100%", "height": "100%", "at": [50, 50], "style": pressed,
            "hidden": {"$": "open", "eq": 1}, "on": {"tap": {"set": {"open": 1}, "emit": "open"}}}
    shut = {"type": "box", "id": "shut", "width": "100%", "height": "38%", "at": [50, 19], "style": pressed,
            "hidden": {"$": "open", "ne": 1}, "on": {"tap": {"set": {"open": 0}, "emit": "open"}}}
    lever = {"type": "box", "id": "lever", "width": "100%", "height": "58%", "at": [50, 71], "style": pressed,
             "hidden": {"$": "open", "ne": 1}, "on": {"tap": flip("on")}}
    return {"root": {"type": "box", "padding": 0, "style": sizes("12mm", "10mm", "13mm", h=("19mm", "17mm", "20mm", None)),
                     "children": [sw, closed, opened, lift, shut, lever]}}


def keycap():
    """A grey plastic key in a black well. Pressed: the top drops into the well and its ramp turns."""
    ink = {"font": "label", "color": INK}
    def cap(d, at, look):
        return {"type": "box", "width": f"{d}%", "height": f"{d}%", "at": list(at), "padding": 0,
                "style": {"border_radius": CIRCLE, **look, "border_width": 1, "border_color": "#8f8a80", "color": INK},
                "children": [{"type": "label", "text": {"param": "text"}, "at": [50, 50], "style": ink}]}
    up = [group([disc(96, (53, 56), **SHADOW), disc(94, background_color=WELL)]), cap(80, (50, 47), KEYCAP)]
    down = [group([disc(94, background_color=WELL)]), cap(74, (50, 53), KEYCAP_IN)]
    return {"params": {"text": None},
            "root": {"type": "box", "padding": 0, "style": {**BTN, **contact()}, "on": {"tap": {"emit": "press"}},
                     "children": pressed_pair(up, down)}}


# A rotary's travel: 240 degrees centred on twelve o'clock, positions 0..3.
SEL_FROM, SEL_SPAN = 150, 80


def selector():
    """A black chicken-head pointer on an aluminium skirt over four detents; the legends stay put, the head turns."""
    turn = {"expr": "a"}
    marks = {"type": "repeat", "count": 4, "children": [
        box("6%", "6%", {"radius": 33, "angle": {"expr": f"{SEL_FROM} + i * {SEL_SPAN}"}}, border_radius=CIRCLE, background_color="muted")]}
    head = poly([[50, 22], [57, 36], [57, 64], [54, 76], [46, 76], [43, 64], [43, 36]], rotate=turn,
                style={"fill_color": "#2a2927", "stroke_color": "#62615c", "stroke_width": 1})
    index = poly([[49, 25], [51, 25], [51, 44], [49, 44]], rotate=turn, style={"fill_color": PRINT})
    g = group([marks, disc(54, (53, 56), **SHADOW), disc(50, **ALU, border_width=1, border_color=ALU_EDGE), head, index],
              binding={"a": {"expr": f"v * {SEL_SPAN} - 120", "ease": {"duration": 150}}})
    nums = [{"type": "label", "text": {"param": f"l{k}"}, "at": {"radius": 45, "angle": SEL_FROM + k * SEL_SPAN},
             "style": {"font": "caption", "color": "fg"}} for k in range(4)]
    return {"params": {"l0": "1", "l1": "2", "l2": "3", "l3": "4"},
            "root": {"type": "box", "padding": 0, "style": {**sizes("12mm", "10mm", "19mm", "14mm"), **contact()},
                     "drag": knob_drag("v", 0, 3, 1),
                     "on": {"drag_end": "v.set"}, "children": [g] + nums}}


def knob():
    """A black skirt under a turned aluminium cap whose index line turns, 0..100 over 300 degrees; the scale stays put.

    No knurl: 32 turning lines cost 5.5 KB of heap a knob, and a polygon stops at 16 points."""
    deg = "v * 3 - 150"
    g = group([disc(86, (53, 56), **SHADOW), disc(84, **BLACK, border_width=1, border_color="#6a6965"),
               disc(62, **ALU, border_width=1, border_color=RIM),
               {"type": "line", "points": [[50, 21], [50, 36]], "rotate": {"expr": deg},
                "style": {"stroke_color": INK, "stroke_width": "0.5mm"}}])
    scale = {"type": "line", "width": "100%", "height": "100%", "at": [50, 50], "style": {"stroke_color": "muted", "stroke_width": 1},
             "ticks": {"count": 11, "from": 120, "to": 60, "inner": 46, "outer": 50}}
    return {"root": {"type": "box", "padding": 0, "style": {**sizes("12mm", "10mm", "19mm", "15mm"), **contact()},
                     "drag": knob_drag("v", 0, 100, 1),
                     "on": {"drag_end": "v.set"}, "children": [scale, g]}}


def fader():
    """A black cap with a white line on a slot, 0..100; the padding is half the cap so its centre reaches both ends."""
    y = {"expr": "100 - f"}
    g = group([box("10%", "100%", border_radius=CIRCLE, background_color=WELL, border_width=1, border_color=RIM),
               box("70%", "6mm", {"x": 53, "y": {"expr": "min(100, 101.5 - f)"}}, border_radius="0.8mm", **SHADOW),
               box("70%", "6mm", {"x": 50, "y": y}, border_radius="0.8mm", **BLACK, **EDGE)]
              + [box("56%", 1, {"x": 50, "y": {"expr": f"100 - f + {dy}"}}, background_color="#121211") for dy in (-3, 3)]
              + [box("70%", "0.5mm", {"x": 50, "y": y}, background_color=PRINT)], binding={"f": {"expr": "v", "ease": {}}})
    marks = {"type": "scale", "width": "100%", "height": "100%", "at": [50, 50],
             "style": {"scale_color": "muted", "scale_width": 1, "scale_tick_length": "1mm"},
             "scale_mode": "vertical_left", "scale_labels": False, "scale_ticks": 11, "scale_major_every": 5}
    return {"root": {"type": "box", "padding": "3mm", "style": {"width": "12mm", "height": "fill", "when": {"wide": {"width": "16mm"}},
                                                                **contact("1mm")},
                     "drag": {"y": {"set": "v", "min": 0, "max": 100, "step": 1, "direction": "to_top"}},
                     "on": {"drag_end": "v.set"}, "children": [marks, g]}}


# ------------------------------------------------------------- instruments
# An instrument shows its `value` parameter, a number or a binding the instance passes in (`{"$": "vol.v"}`).
# Every needle is a 3-point polygon turned by an expression: one native triangle, and the range stays the component's.


def bezel(face):
    """A chrome bezel: lit ring, recessed ring, then the face."""
    return [disc(98, (52, 54), **SHADOW), disc(100, **ALU, border_width=1, border_color=ALU_EDGE), disc(89, **ALU_IN), disc(83, **face)]


def glare(colour):
    """A crescent of window light over the upper left of the glass, solid: a polygon's `opacity` is not drawn."""
    pts = [{"radius": 39, "angle": 200 + k * 12} for k in range(9)] + \
          [{"radius": 31, "angle": round(290 - k * 12.9, 2)} for k in range(7)]
    return poly(pts, style={"fill_color": colour})


GAUGE = sizes("18mm", "15mm", "32mm", "21mm")
FACE_GROUND = {"border_radius": CIRCLE}  # covered by the bezel; it is what the printing is graded against


def dial_gauge():
    """A 270 degree gauge, 0..100, a red band from 80: chrome bezel, ivory dial printed in dark ink, black needle."""
    scale = {"type": "scale", "width": "66%", "height": "66%", "at": [50, 50], "scale_mode": "round_inner",
             "min": 0, "max": 100, "scale_ticks": 21, "scale_major_every": 5, "scale_labels": True, "from": 135, "to": 45,
             "style": {"scale_color": INK, "scale_width": 1, "scale_tick_length": "0.8mm", "color": INK, "font": "caption"}}
    band = {"type": "arc", "width": "72%", "height": "72%", "at": [50, 50], "value": 100,
            "style": {"from": 9, "to": 45, "arc_color": SCARLET, "track_color": SCARLET, "arc_width": "0.6mm", "arc_knob": False}}
    unit = {"type": "label", "text": {"param": "unit"}, "at": [50, 80], "style": {"font": "caption", "color": INK}}
    top = group([poly([[49, 50], [51, 50], [50, 13]], rotate={"expr": "clamp(value, 0, 100) * 2.7 - 135", "ease": {}},
                      style={"fill_color": "#1d1c1b"}),
                 disc(12, **BLACK, **EDGE), glare("#fbf7ee")])
    return {"params": {"value": 0, "unit": ""},
            "root": {"type": "box", "padding": 0, "style": {**GAUGE, **FACE_GROUND, "background_color": IVORY["background_color"], "color": INK},
                     "children": [group(bezel(IVORY)), band, scale, unit, top]}}


VU = {"compact": (18, 10), "regular": (20, 11), "wide": (34, 19)}  # housing mm; the face is 1 mm inside it
VU_FROM, VU_SPAN, VU_REACH = 220, 100, 0.8  # the scale: 100 degrees about twelve o'clock, radius 0.8 x the face's height


def vu_meter():
    """A VU meter, -20..+3, ivory face in a black housing. The pivot sits on the face's bottom edge, under the black lip,
    and the scale's radius is 0.8 x the face's height, so the arc clears the top by a fifth and its ends clear the sides."""
    def dial(n):
        d = {c: f"{2 * VU_REACH * (h - 2):.1f}mm" for c, (w, h) in VU.items()}
        return {**n, "width": d["regular"], "height": d["regular"],
                "when": {c: {"width": d[c], "height": d[c]} for c in ("compact", "wide")}}
    red = VU_FROM + round(VU_SPAN * 20 / 23)
    face = {"type": "box", "width": "100%", "height": "100%", "padding": 0,
            "style": {**IVORY, "border_radius": "0.6mm", "clip": True, "color": INK}, "children": [
                dial({"type": "scale", "at": [50, 100], "scale_mode": "round_inner", "min": -20, "max": 3,
                      "scale_ticks": 24, "scale_major_every": 5, "scale_labels": False, "from": VU_FROM, "to": VU_FROM + VU_SPAN,
                      "style": {"scale_color": INK, "scale_width": 1, "scale_tick_length": "1.2mm"}}),
                dial({"type": "arc", "at": [50, 100], "value": 100,
                      "style": {"from": red, "to": VU_FROM + VU_SPAN, "arc_color": SCARLET, "track_color": SCARLET,
                                "arc_width": "1.2mm", "arc_knob": False}}),
                {"type": "label", "text": {"param": "label"}, "at": [50, 62], "style": {"font": "label", "color": INK}},
                dial(group(at=[50, 100], children=[poly([[49, 50], [51, 50], [50, 4]],
                                                        rotate={"expr": f"(clamp(value, -20, 3) + 20) * {VU_SPAN} / 23 - {VU_SPAN // 2}", "ease": {}},
                                                        style={"fill_color": "#1d1c1b"})])),
                group([box("100%", "16%", (50, 92), **BLACK), box("100%", "30%", (50, 15), background_color="#ffffff", background_opacity=14)])]}
    w, h = VU["regular"]
    return {"params": {"value": -20, "label": "VU"},
            "root": {"type": "box", "padding": "1mm",
                     "style": {**BLACK, "border_radius": "1.2mm", "border_width": 1, "border_color": "#6a6965",
                               "width": f"{w}mm", "height": f"{h}mm",
                               "when": {c: {"width": f"{VU[c][0]}mm", "height": f"{VU[c][1]}mm"} for c in ("compact", "wide")}},
                     "children": [face]}}


def compass_dial():
    """A black heading card that turns under a fixed lubber mark: 36 ticks in one group, the four points as labels."""
    card = group(bezel({"background_color": "#1c1b1a"}) + [
        *({"type": "repeat", "count": 12, "children": [
            {"type": "line", "points": [[50, 11], [50, 14 + 3 * (k == 0)]], "rotate": {"expr": f"i * 30 + {k * 10} - h"},
             "style": {"stroke_color": PRINT, "stroke_width": 1}}]} for k in range(3)),
        poly([[50, 18], [53, 25], [47, 25]], rotate={"expr": "-h"}, style={"fill_color": "#de4a3f"}),
        poly([[50, 9], [53, 15], [47, 15]], style={"fill_color": "#ffb23e"})],
        binding={"h": {"expr": "value", "ease": {}}})
    points = [{"type": "label", "text": t, "at": {"radius": 27, "angle": {"expr": f"{k * 90 - 90} - value", "ease": {}}},
               "style": {"font": "label", "color": PRINT}} for k, t in enumerate("NESW")]
    read = {"type": "label", "text": {"param": "value"}, "at": [50, 52], "style": {"font": "label", "color": PRINT}}
    return {"params": {"value": 0},
            "root": {"type": "box", "padding": 0, "style": {**GAUGE, **FACE_GROUND, "background_color": "#1c1b1a", "color": PRINT},
                     "children": [card] + points + [read, group([glare("#2a2927")])]}}


SEG = {  # a segment in a 10x18 cell, and an expression over its digit that is 0 when the segment is dark
    "a": ([[2, 1], [8, 1], [7, 2.5], [3, 2.5]], "(d - 1) * (d - 4)"),
    "b": ([[8.5, 1.5], [8.5, 8.5], [7.2, 8], [7.2, 3]], "(d - 5) * (d - 6)"),
    "c": ([[8.5, 9.5], [8.5, 16.5], [7.2, 15], [7.2, 10]], "d - 2"),
    "d": ([[2, 17], [8, 17], [7, 15.5], [3, 15.5]], "(d - 1) * (d - 4) * (d - 7)"),
    "e": ([[1.5, 9.5], [1.5, 16.5], [2.8, 15], [2.8, 10]], "d * (d - 2) * (d - 6) * (d - 8) == 0"),
    "f": ([[1.5, 1.5], [1.5, 8.5], [2.8, 8], [2.8, 3]], "(d - 1) * (d - 2) * (d - 3) * (d - 7)"),
    "g": ([[2, 9], [3, 8.2], [7, 8.2], [8, 9], [7, 9.8], [3, 9.8]], "d * (d - 1) * (d - 7)"),
}
DIGITS = 3


def seg_display():
    """Three amber seven-segment digits and a point behind black glass, 0.0..99.9: each digit computed once, each segment lit by a product over it."""
    cw = 100 / (DIGITS + 0.4)
    segs = [poly([[round((x * 0.9 + 0.5) * cw / 10 + k * cw + cw * 0.2, 2), round(y * 100 / 18 * 0.8 + 10, 2)] for x, y in pts],
                 **{"class": {"expr": lit.replace("d", f"d{k}"), "then": "seg_on", "else": "seg_off"}})
            for k in range(DIGITS) for pts, lit in SEG.values()]
    g = group([box("100%", "100%", border_radius="1mm", **BLACK, border_width=1, border_color="#6a6965"),
               box("94%", "86%", border_radius="0.6mm", background_color="#0f0e0d")]
              + segs + [box("3%", "5%", (round(cw * (DIGITS - 1) + cw * 0.18, 2), 84), border_radius=CIRCLE, background_color="#ffab2e"),
                        box("90%", "24%", (50, 22), border_radius="0.6mm", background_color="#ffffff", background_opacity=7)],
              binding={f"d{k}": {"expr": f"floor(clamp(value, 0, 99.9) * 10 / {10 ** (DIGITS - 1 - k)}) % 10"} for k in range(DIGITS)})
    classes = {"seg_on": {"fill_color": "#ffab2e"}, "seg_off": {"fill_color": "#2a1f16"}}
    return {"params": {"value": 0}, "classes": classes,
            "root": {"type": "box", "padding": 0, "style": sizes("20mm", "16mm", "34mm", h=("9mm", "8mm", "15mm", None)), "children": [g]}}


COMPONENTS = {"push_dome": push_dome, "lamp_key": lamp_key, "bat_toggle": bat_toggle, "rocker_switch": rocker_switch,
              "guard_switch": guard_switch, "keycap": keycap, "selector": selector, "knob": knob, "fader": fader,
              "dial_gauge": dial_gauge, "vu_meter": vu_meter, "compass_dial": compass_dial, "seg_display": seg_display}

CLASSES = {
    "tile": {"background_color": "surface_2", "border_radius": "1.5mm", "padding": "1mm", "gap": "0.5mm",
             "align": "center", "justify": "center", "width": "fill", "height": "fill",
             "when": {"round": {"background_opacity": 0, "padding": 0}}},
    "cap": {"font": "caption", "color": "fg", "text_align": "center", "width": "fill"},
}


def tile(inst, name, **kw):
    return {"type": "col", "class": "tile", "children": [inst, {"type": "label", "class": "cap", "text": name, "when": ROUND_HIDE}], **kw}


INSTRUMENTS = [tile({"type": "dial_gauge", "id": "g_psi", "value": {"$": "psi"}, "unit": "PSI"}, "Pressure"),
               tile({"type": "compass_dial", "id": "g_hdg", "value": {"$": "hdg", "min": 0, "max": 359}}, "Heading"),
               tile({"type": "vu_meter", "id": "g_vu", "value": {"$": "vu"}}, "Level"),
               tile({"type": "seg_display", "id": "g_t", "value": {"$": "t"}}, "Temperature")]


def build_doc():
    """Every component once, on a sheet: eight controls in a grid, the fader beside them, four instruments below on wide glass."""
    ctl = [tile({"type": "push_dome", "id": "push"}, "Push"), tile({"type": "lamp_key", "id": "lamp"}, "Lamp"),
           tile({"type": "bat_toggle", "id": "tog"}, "Toggle"), tile({"type": "rocker_switch", "id": "rock"}, "Rocker"),
           tile({"type": "guard_switch", "id": "arm"}, "Guarded"), tile({"type": "keycap", "id": "key", "text": "Esc"}, "Key"),
           tile({"type": "selector", "id": "sel"}, "Selector"), tile({"type": "knob", "id": "vol"}, "Knob")]
    for t in ctl:
        if t["children"][0]["id"] != "vol":
            t["when"] = ROUND_HIDE
    grid = {"type": "row", "width": "fill", "height": "fill", "columns": 4, "gap": "2mm", "children": ctl,
            "when": {"round": {"columns": 1}}}
    fad = tile({"type": "fader", "id": "fad"}, "Fader", width="hug", when=ROUND_HIDE)
    inst = {"type": "row", "width": "fill", "height": "hug", "gap": "2mm", "hidden": True, "children": [
        *INSTRUMENTS],
        "when": {"wide": {"hidden": False}}}
    root = {"type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "2mm",
            "when": {"round": {"padding": "3.5mm"}}, "children": [
                {"type": "row", "width": "fill", "height": "fill", "gap": "2mm", "children": [grid, fad]}, inst]}
    return dict(lumilang=1, id="physical_controls", classes=CLASSES, components={k: f() for k, f in COMPONENTS.items()}, root=root)


def build_instruments():
    """The four instruments on their own: two across, four on wide glass, the gauge alone on round."""
    tiles = [INSTRUMENTS[0]] + [dict(t, when=ROUND_HIDE) for t in INSTRUMENTS[1:]]
    comps = {k: COMPONENTS[k]() for k in ("dial_gauge", "compass_dial", "vu_meter", "seg_display")}
    root = {"type": "row", "width": "fill", "height": "fill", "columns": 2, "gap": "1.5mm", "padding": "1.5mm", "children": tiles,
            "when": {"wide": {"columns": 4}, "round": {"columns": 1, "padding": "3mm"}}}
    return dict(lumilang=1, id="physical_instruments", classes=CLASSES, components=comps, root=root)


def build_amp():
    """An amplifier front: two VU meters and the volume readout, input/volume/tone, then the switches. Round keeps the volume."""
    labelled = {"type": "label", "class": "cap"}
    meters = {"type": "row", "class": "tile", "height": "hug", "gap": "2mm", "padding": "1.2mm", "when": ROUND_HIDE,
              "children": [{"type": "vu_meter", "id": "vu_l", "label": "L", "value": {"$": "vu_l"}},
                           {"type": "col", "width": "hug", "gap": "0.5mm", "align": "center", "children": [
                               {"type": "seg_display", "id": "lcd", "value": {"$": "vol.v"}, "width": "16mm", "height": "8mm",
                                "when": {"wide": {"width": "34mm", "height": "15mm"}}}, {**labelled, "text": "VOLUME"}]},
                           {"type": "vu_meter", "id": "vu_r", "label": "R", "value": {"$": "vu_r"}}]}

    def ctl(inst, name, **kw):
        return {"type": "col", "width": "fill", "height": "fill", "gap": "0.3mm", "align": "center", "justify": "center",
                "children": [inst, {**labelled, "text": name}], **kw}
    knobs = {"type": "row", "class": "tile", "gap": "2mm", "children": [
        ctl({"type": "selector", "id": "in", "l0": "PH", "l1": "CD", "l2": "TU", "l3": "AX", "width": "10mm", "height": "10mm",
             "when": {"wide": {"width": "19mm", "height": "19mm"}}}, "INPUT", when=ROUND_HIDE),
        ctl({"type": "knob", "id": "vol", "width": "11mm", "height": "11mm",
             "when": {"wide": {"width": "26mm", "height": "26mm"}, "round": {"width": "14mm", "height": "14mm"}}}, "VOLUME", grow=2),
        ctl({"type": "knob", "id": "bass", "width": "9mm", "height": "9mm", "when": {"wide": {"width": "16mm", "height": "16mm"}}},
            "BASS", when=ROUND_HIDE),
        ctl({"type": "knob", "id": "treb", "width": "9mm", "height": "9mm", "when": {"wide": {"width": "16mm", "height": "16mm"}}},
            "TREBLE", when=ROUND_HIDE)]}
    switches = {"type": "row", "class": "tile", "height": "hug", "gap": "2mm", "when": ROUND_HIDE, "children": [
        ctl({"type": "lamp_key", "id": "pwr"}, "POWER"), ctl({"type": "bat_toggle", "id": "mute"}, "MUTE"),
        ctl({"type": "rocker_switch", "id": "loud", "width": "7mm", "height": "9mm",
             "when": {"wide": {"width": "11mm", "height": "15mm"}}}, "LOUDNESS"),
        ctl({"type": "keycap", "id": "spa", "text": "A"}, "SPK A"), ctl({"type": "keycap", "id": "spb", "text": "B"}, "SPK B")]}
    comps = {k: COMPONENTS[k]() for k in ("vu_meter", "seg_display", "selector", "knob", "lamp_key", "bat_toggle", "rocker_switch", "keycap")}
    root = {"type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
            "when": {"round": {"padding": "3.5mm"}}, "children": [meters, knobs, switches]}
    return dict(lumilang=1, id="physical_amp", classes=CLASSES, components=comps, root=root)


STATE = {"push.press": 0, "lamp.on": 1, "tog.on": 1, "rock.on": 1, "arm.open": 0, "arm.on": 0, "sel.v": 2, "vol.v": 62, "fad.v": 70,
         "psi": 64, "vu": -3, "hdg": 245, "t": 21.5}
AMP = {"vu_l": -4, "vu_r": -1, "vol.v": 62, "bass.v": 55, "treb.v": 45, "in.v": 1,
       "pwr.on": 1, "mute.on": 0, "loud.on": 1}

if __name__ == "__main__":
    # one state for all three documents: each is checked against every state file the example commits
    raise SystemExit(main(__file__, build_doc, {**STATE, **AMP}, docs={"amp": build_amp, "instruments": build_instruments}))
