#!/usr/bin/env python3
"""Generate audio_mixer.lumi.json - a four-channel mixing desk built from components.

`channel_strip` is defined once and used four times (UI-58): its knobs,
fader and meter are components of their own, and every key inside is scoped
by the instance's id, so `ch1.fader.v` and `ch2.fader.v` never meet. The
master fader is read through the global `/master.v`; the cross fader's `xf`
reaches each strip as its `xfade` parameter, an expression. The meter is
one component, `vu_meter`, so swapping how it draws touches one place.
"""
from pathlib import Path
import sys

EXAMPLES = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(EXAMPLES))
from _common import main  # noqa: E402

F_LO, F_HI = -60, 10
# Ten 4 dB cells from -40 dB; a signal 18 dB under the fader, so 0 dB reaches yellow and +10 red.
CELLS, CELL_DB, HEADROOM = 10, 4, 22
ZONES = (("ok", 7), ("warn", 2), ("danger", 1))
# Noise stepping every 100 ms; `seed` keeps channels apart.
PULSE = "8 * rand(floor(tick / 100) + seed)"
LIT = f"clamp(floor((db + {PULSE} + {HEADROOM}) / {CELL_DB}), 0, {CELLS})"
# `xf` runs -50 (A) to 50 (B). A: full up to the middle, fading out towards B; B the mirror.
XFADE = {"a": {"expr": "-0.8 * max(xf, 0)"}, "b": {"expr": "0.8 * min(xf, 0)"}}

COMPACT_HIDES = {"compact": {"hidden": True}}

CLASSES = {
    "strip": {"background_color": "surface_1", "border_radius": "1.5mm", "padding": "1mm"},
    "name": {"font": "label", "text_align": "center"},
    "cell": {"width": "100%", "height": "8%", "border_radius": "0.3mm"},
    "dim": {"background_opacity": 25},
    "cap": {"background_color": "surface_3", "gradient_to": "surface_1", "gradient_direction": "to_bottom",
            "border_width": 1, "border_color": "outline", "border_radius": "1mm",
            "states": {"dragging": {"border_color": "accent"}}},
}


def knob():
    """A 300-degree turn onto lo..hi, its value in the ring; `mode` symmetrical lights from the middle."""
    box = {"type": "box", "id": "k", "width": "12mm", "height": "12mm", "padding": 0,
           "drag": {"angle": {"set": "v", "min": {"param": "lo"}, "max": {"param": "hi"}, "step": 0.5,
                              "min_angle": 120, "max_angle": 60}},
           "on": {"drag_end": "v.set"},
           "children": [{"type": "arc", "id": "ring", "width": "fill", "height": "fill",
                         "value": {"$": "v", "min": {"param": "lo"}, "max": {"param": "hi"}},
                         "style": {"arc_width": "1.2mm", "from": 120, "to": 60, "arc_knob": False,
                                   "arc_mode": {"param": "mode"}, "states": {"dragging": {"arc_color": "warn"}}}}]}
    root = {"type": "col", "gap": "0.3mm", "align": "center",
            "children": [box, {"type": "label", "text": {"param": "label"},
                                       "style": {"font": "caption", "color": "muted", "text_align": "center"}}]}
    return {"params": {"label": None, "lo": -12, "hi": 12, "mode": "normal"}, "root": root}


def fader():
    """A cap placed on a slot by `at`, -60..+10 dB."""
    kids = [
        {"type": "scale", "id": "marks", "width": "2mm", "height": "100%", "at": [12, 50],
         "style": {"scale_color": "muted", "scale_width": 1, "scale_tick_length": "1.2mm"},
         "scale_mode": "vertical_left", "scale_labels": False, "min": F_LO, "max": F_HI,
         "scale_ticks": 15, "scale_major_every": 2},
        {"type": "box", "id": "slot", "width": "1.2mm", "height": "100%", "at": [60, 50],
         "style": {"background_color": "bg", "border_radius": "0.6mm", "border_width": 1, "border_color": "outline"}},
        {"type": "box", "id": "cap", "class": "cap", "width": "7mm", "height": "5mm",
         "at": {"x": 60, "y": {"expr": f"({F_HI} - v) * 100 / {F_HI - F_LO}", "ease": {}}}},
    ]
    # padding: half the cap, so its centre reaches both ends
    root = {"type": "box", "width": "fill", "max_width": "11mm", "height": "fill", "padding": "2.5mm",
            "drag": {"y": {"set": "v", "min": F_LO, "max": F_HI, "step": 0.5, "direction": "to_top"}},
            "on": {"drag_end": "v.set"}, "children": kids}
    return {"root": root}


def vu_meter():
    """One `shapes` widget: the level computed once per frame, and each cell lit while it is under it."""
    zones, base = [], 0
    for zone, n in ZONES:
        cell = {"type": "box", "class": ["cell", {"expr": f"level > i + {base}", "else": "dim"}],
                "style": {"background_color": zone},
                "at": {"x": 50, "y": {"expr": f"{100 - 100 // CELLS // 2} - (i + {base}) * {100 // CELLS}"}}}
        zones.append({"type": "repeat", "count": n, "children": [cell]})
        base += n
    root = {"type": "shapes", "width": "3mm", "height": "fill", "binding": {"level": {"expr": LIT}}, "children": zones}
    return {"params": {"db": -60, "seed": 0}, "root": root}


def channel_strip():
    level = {"expr": "fader.v + gain.v / 4 + xfade + /master.v"}
    root = {"type": "col", "class": "strip", "height": "fill", "gap": "1mm", "align": "center", "children": [
        {"type": "label", "class": "name", "width": "fill", "text": {"param": "label"}},
        # on a compact panel the knobs give their room to the fader and meter
        {"type": "knob", "id": "gain", "label": "GAIN", "when": COMPACT_HIDES},
        {"type": "knob", "id": "eq", "label": "EQ", "mode": "symmetrical", "when": COMPACT_HIDES},
        {"type": "row", "width": "fill", "height": "fill", "gap": "1mm", "justify": "center", "children": [
            {"type": "fader", "id": "fader"},
            {"type": "vu_meter", "id": "vu", "db": level, "seed": {"param": "seed"}}]}]}
    return {"params": {"label": None, "xfade": 0, "seed": 0}, "root": root}


def master():
    # the louder group, each through its side of the cross fade
    a, b = XFADE["a"]["expr"], XFADE["b"]["expr"]
    mix = {"expr": f"master.v + max(max(ch1.fader.v, ch2.fader.v) - {a[1:]}, max(ch3.fader.v, ch4.fader.v) + {b})"}
    return {"type": "col", "class": "strip", "height": "fill", "grow": 1, "gap": "1mm", "align": "center", "children": [
        {"type": "label", "class": "name", "width": "fill", "text": "MASTER"},
        {"type": "row", "height": "fill", "gap": "1mm", "justify": "center", "children": [
            {"type": "fader", "id": "master"},
            {"type": "vu_meter", "id": "mix", "db": mix, "seed": 7}]}]}


def crossfader():
    cap = {"type": "box", "id": "xf_cap", "class": "cap", "width": "6mm", "height": "7mm",
           "at": {"x": {"expr": "xf + 50", "ease": {}}, "y": 50}}
    track = {"type": "box", "id": "xf_track", "width": "100%", "height": "1.2mm", "at": [50, 50],
             "style": {"background_color": "bg", "border_radius": "0.6mm", "border_width": 1, "border_color": "outline"}}
    centre = {"type": "line", "id": "xf_centre", "width": "100%", "height": "100%", "at": [50, 50],
              "style": {"stroke_color": "muted", "stroke_width": 1}, "points": [[50, 10], [50, 90]]}
    box = {"type": "box", "id": "xfader", "width": "fill", "height": "9mm", "padding": "3mm",
           "drag": {"x": {"set": "xf", "min": -50, "max": 50, "step": 1}},
           "on": {"drag_end": "xf.set"}, "children": [track, centre, cap]}
    return {"type": "row", "height": "hug", "gap": "2mm", "align": "center", "children": [
        {"type": "label", "class": "name", "text": "A"}, box, {"type": "label", "class": "name", "text": "B"}]}


def build_doc():
    strips = [{"type": "channel_strip", "id": f"ch{n}", "label": f"CH {n}", "grow": 1, "seed": n * 11,
               "xfade": XFADE["a" if n <= 2 else "b"]} for n in range(1, 5)]
    desk = {"type": "row", "width": "fill", "height": "fill", "gap": "1.5mm", "children": [*strips, master()]}
    root = {"type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
            "children": [desk, crossfader()]}
    comps = {"knob": knob(), "fader": fader(), "vu_meter": vu_meter(), "channel_strip": channel_strip()}
    return dict(lumilang=1, id="audio_mixer", classes=CLASSES, components=comps, root=root)


STATE = {"xf": 0, "master.v": 0,
         **{f"ch{n}.{k}": v for n, vals in enumerate([(0, 3, 0), (-6, 0, 2.5), (4, -3, -4), (-12, 6, 0)], 1)
            for k, v in zip(("fader.v", "gain.v", "eq.v"), vals)}}

if __name__ == "__main__":
    raise SystemExit(main(__file__, build_doc, STATE))
