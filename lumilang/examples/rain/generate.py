#!/usr/bin/env python3
"""rain - a precipitation now-cast on a 7" wall panel (boards/waveshare-p4-7b.yml: 1024x600, 168 dpi, ESP32-P4).

Domain: Buienradar / RainViewer / the DWD "Regenradar": rain right now and the next two hours in ten-minute steps;
Netatmo's rain gauge for the last hour; wind from the same station. The hall panel answers "coat or not".

What the rand() does: rain is drawn as rain, not as a bar. A field of 121 candidate drops is placed by rand(); each
shows only while its own hash, scaled to 8 mm/h, is under the current rate (`_recipes.hidden_below`, the rain-streak
recipe) - so the density of the field IS the reading (drizzle is a dozen drops, a downpour is all of them), the
lengths vary by rand() so it reads as weather not as a stencil, and every drop leans with the wind
(`_recipes.rotate_by`, one bound expression, never per-drop noise). The seed is `frame`, the radar frame's own
number, so one frame draws the same rain on every panel and every refresh of the same frame is pixel-identical; the
next frame moves the drops.

Techniques: nested repeat with rand() in `at` (`_recipes.jittered_at`), `height`, `class` (near/mid/far opacity) and
`hidden` - all the cheap at/size/class path, never `points`; a bound `rotate`; a level-1 linear lift with grain for
the sky inside a cached wall; a `repeat` with a `binding` array for the twelve now-cast bars (`level()`); label
parts with `step` for the readings; eight hidden labels for the wind sector (there is no string function).

Target: one 10 mm button (the forecast page); the rest is read.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
import _recipes  # noqa: E402
from _surfaces import group as shapes, level, repeat  # noqa: E402
from _scene import BUTTON, label  # noqa: E402

NAME = "rain"
GRID = 11
SEED = "frame * 7919"


SECTORS = (("N", 337.5, 22.5), ("NE", 22.5, 67.5), ("E", 67.5, 112.5), ("SE", 112.5, 157.5),
           ("S", 157.5, 202.5), ("SW", 202.5, 247.5), ("W", 247.5, 292.5), ("NW", 292.5, 337.5))


def drops():
    depth = _recipes.cell_hash(SEED, 17, 89)
    drop = {"type": "line", "points": [[50, 0], [50, 100]], "width": "1mm",
            "height": {"expr": f"(3 + 4 * rand({_recipes.cell_hash(SEED, 53, 61)})) * 1mm"},
            "class": {"expr": f"rand({depth}) < 0.3", "then": "drop_near",
                      "else": {"expr": f"rand({depth}) < 0.65", "then": "drop_mid", "else": "drop_far"}},
            "hidden": _recipes.hidden_below(SEED, "rate", 8),
            "rotate": _recipes.rotate_by("wind_direction", "wind_kmh"),   # from the west: the top leans left, the drop lands east
            "at": _recipes.jittered_at(SEED)}
    return shapes([repeat(GRID, [repeat(GRID, [drop])], "row")], at=[50, 31], height="62%")


def rain_words():
    bands_ = (("dry", None, 0.1), ("drizzle", 0.1, 1), ("rain", 1, 6), ("heavy rain", 6, None))
    out = []
    for text, low, high in bands_:
        hidden = {"expr": f"rate >= {high}"} if low is None else {"expr": f"rate < {low}"} if high is None else \
            {"expr": f"rate < {low} || rate >= {high}"}
        out.append(label(text, cls="word", hidden=hidden))
    return out


def wind():
    sector = []
    for text, low, high in SECTORS:
        hidden = {"expr": f"wind_direction >= {high} && wind_direction < {low}"} if low > high else \
            {"expr": f"wind_direction < {low} || wind_direction >= {high}"}
        sector.append(label(text, cls="body", hidden=hidden))
    arrow = {"type": "polygon", "points": [[50, 0], [80, 100], [50, 75], [20, 100]], "width": "4mm", "height": "4mm",
             "style": {"fill-color": "muted"}, "rotate": {"expr": "wind_direction + 180"}}   # a wind from the north blows the arrow south
    arrow_box = {"type": "box", "width": "5mm", "height": "5mm", "padding": 0, "children": [shapes([arrow])]}
    return {"type": "row", "gap": "2mm", "align": "center", "children": [
        arrow_box, *sector, label([{"$": "wind_kmh", "step": 1}, " km/h"], cls="body")]}


def nowcast():
    bar = {"type": "box", "width": "3.2mm", "height": "fill", "padding": 0, "children": [level("v", "bar", "bar_fill")]}
    bars = {"type": "row", "gap": "1.2mm", "height": "22mm", "align": "end", "children": [repeat(12, [bar], None)]}
    bars["children"][0]["binding"] = {"v": {"$": "nowcast"}}
    bars["children"][0]["children"][0]["children"][0]["children"][0]["height"] = {"expr": "clamp(v, 0, 8) * 12.5%"}
    axis = {"type": "row", "width": "fill", "justify": "space-between", "children": [
        label("now", cls="cap"), label("+1 h", cls="cap"), label("+2 h", cls="cap")]}
    return {"type": "col", "gap": "1mm", "align": "start", "children": [label("next 2 h, mm/h", cls="cap"), bars, axis]}


def document():
    classes = {
        "drop_near": {"stroke-color": "water", "stroke-width": "0.4mm", "opacity": 85},
        "drop_mid": {"stroke-color": "water", "stroke-width": "0.3mm", "opacity": 55},
        "drop_far": {"stroke-color": "water", "stroke-width": "0.25mm", "opacity": 30},
        "cap": {"font": "caption", "color": "muted"},
        "body": {"font": "body", "color": "fg"},
        "word": {"font": "body", "color": "muted"},
        "btn": BUTTON,
        "trough": {"background-color": "surface-2", "border-radius": "1mm"},
        "bar_fill": {"background-color": "water", "gradient-to": "outline", "fill-dither": True, "gradient-direction": "to-bottom",
                     "gradient-via": "water", "gradient-via-at": 70},
    }
    sky = {"type": "box", "at": [50, 31], "width": "100%", "height": "62%", "padding": 0,
           "style": {"background-color": "surface-2", "gradient-to": "bg", "gradient-direction": "to-bottom",
                     "fill-dither": True, "fill-grain": 2, "fill-seed": 3}}
    the_wall = {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
                "style": {"background-color": "surface-1"}, "children": [sky]}
    hero = {"type": "col", "align": "start", "gap": "0mm", "children": [
        {"type": "row", "align": "end", "gap": "2mm", "children": [
            label([{"$": "rate", "step": 0.1}], font="display", color="fg", reserve="00.0"), label("mm/h", cls="body")]},
        {"type": "row", "gap": "3mm", "align": "center", "children": [*rain_words(), label("·", cls="word"),
                                                                        label([{"$": "last_hour", "step": 0.1}, " mm last hour"], cls="word")]}]}
    readings = {"type": "row", "at": [50, 81], "width": "100%", "height": "38%", "padding": "6mm",
                "gap": "6mm", "align": "center", "justify": "space-between",
                "children": [{"type": "col", "gap": "3mm", "align": "start", "children": [hero, wind()]},
                             nowcast(),
                             {"type": "button", "id": "forecast", "text": "Forecast", "class": "btn", "width": "28mm",
                              "height": "10mm", "on": {"tap": {"emit": "forecast.show"}}}]}
    root = {"type": "box", "width": "fill", "height": "fill", "padding": 0, "style": {"background-color": "bg"},
            "children": [the_wall, drops(), readings]}
    return _common.tidy({"lumilang": 1, "id": NAME,
            "_design": {"backdrop": "lift (linear, grain) as the sky, cached; the ground is flat surface-1",
                        "why": "a drop field is a motif (121 lines, at/size/rotate path) over a ramp; its density is the rate",
                        "press": "the one button dims to surface-3 with an fg rim", "focal": "the rate numeral; the field is the same reading as weather"},
            "classes": classes, "root": root})


def state(rate, last_hour, wind_direction, wind_kmh, nowcast_, frame=4821):  # namecheck: ok kmh is the unit km/h, no single English word for it
    return {"frame": frame, "rate": rate, "last_hour": last_hour, "wind_direction": wind_direction, "wind_kmh": wind_kmh, "nowcast": nowcast_}


STATES = {
    "dry": state(0, 0, 40, 6, [0, 0, 0, 0, 0, 0, 0.2, 0.4, 0.3, 0, 0, 0]),
    "drizzle": state(0.6, 0.4, 250, 11, [0.6, 0.8, 0.5, 0.3, 0.2, 0, 0, 0, 0, 0, 0, 0]),
    "rain": state(3.2, 1.8, 270, 14, [3.2, 3.8, 4.1, 2.6, 1.9, 1.2, 0.8, 0.4, 0, 0, 0, 0]),
    "downpour": state(9.5, 6.4, 225, 32, [9.5, 8, 7.2, 6, 4.4, 3.1, 2, 1.2, 0.6, 0.2, 0, 0]),
    "nextframe": state(3.2, 1.8, 270, 14, [3.2, 3.8, 4.1, 2.6, 1.9, 1.2, 0.8, 0.4, 0, 0, 0, 0], frame=4822),
}

if __name__ == "__main__":
    sys.exit(_common.main(__file__, document, STATES["rain"],
                           extra={f"{NAME}-{name}.state.json": state for name, state in STATES.items() if name != "rain"}))
