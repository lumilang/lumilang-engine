#!/usr/bin/env python3
"""stargazer - tonight's sky on a bedside round panel (boards/esp32-2424s012.yml: 240 round, 188 dpi, ESP32-C3).

Domain: the Casio/Citizen moon-phase watch and the Sky Guide / Stellarium "tonight" view - a star field is the
picture these show, and a bedside panel that is looked at in the dark wants nothing brighter than a night sky.

What the rand() does: the field is seeded by `night` (the day of year), so every panel in the house shows the same
sky tonight, a rebuild shows the same sky, and tomorrow is a different sky. The seed is state, not a literal: the
document never says which night. Cloud cover is data on the same field: each star is hidden once its own hash
clears `cloud` % (`_recipes.hidden_above`, the star-field recipe), so 80 % cloud leaves one star in five, the
glanceable "is it worth going out" reading.

Techniques: nested repeat (11 x 11 = 121, under the 127 cap) with rand() in `at` (`_recipes.jittered_at`),
`width`/`height` (size), `class` (three brightness tokens) and `hidden` (cloud) - all the cheap at/size/class path,
never `points`; a level-1 radial lift (the esp32c3 draws ramps, no marks; BACKDROPS.md section 4, board class C);
an `arc` for the night's progress; label parts with `digits` for the time to sunrise. Night mode (hearth-night) is
the bedside theme.

Text sits within the inscribed square of the round panel (TOUCH.md 13). No control: a glance screen.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
import _recipes  # noqa: E402
from _surfaces import group as shapes, lift, repeat  # noqa: E402
from _scene import label, wall  # noqa: E402

NAME = "stargazer"
GRID = 11                               # 121 stars; the round mask trims the corners
SEED = "night * 7919"                   # one night, one sky, on every panel


def stars():
    kind = _recipes.cell_hash(SEED, 53, 61)
    star = {"type": "box",
            "class": {"expr": f"rand({kind}) < 0.12", "then": "star_bright",
                      "else": {"expr": f"rand({kind}) < 0.45", "then": "star_mid", "else": "star_faint"}},
            "width": {"expr": f"1.5 + 2 * rand({_recipes.cell_hash(SEED, 31, 7)})"},
            "height": {"expr": f"1.5 + 2 * rand({_recipes.cell_hash(SEED, 31, 7)})"},
            "hidden": _recipes.hidden_above(SEED, "cloud", 100),
            "at": _recipes.jittered_at(SEED)}
    return shapes([repeat(GRID, [repeat(GRID, [star])], "row")])


def words(key, bands_):
    """Exactly one word shows: each label hides outside its own band."""
    out = []
    for text, low, high in bands_:
        hidden = {"expr": f"{key} < {low} || {key} >= {high}"} if low is not None and high is not None else \
            {"expr": f"{key} >= {high}"} if low is None else {"expr": f"{key} < {low}"}
        out.append(label(text, [50, 71], cls="word", hidden=hidden))
    return out


def document():
    classes = {
        "star_bright": {"background-color": "fg", "border-radius": 256},
        "star_mid": {"background-color": "muted", "border-radius": 256},
        "star_faint": {"background-color": "muted", "opacity": 45, "border-radius": 256},
        "night_ring": {"arc-color": "accent", "track-color": "surface-3", "arc-width": "1mm", "from": 135, "to": 45,
                       "arc-knob": False},
        "cap": {"font": "caption", "color": "muted"},
        "word": {"font": "caption", "color": "fg"},
    }
    root = {"type": "box", "width": "fill", "height": "fill", "padding": 0, "style": {"background-color": "bg"},
            "children": [
                wall([stars()], lift("bg", "surface-1", "radial")),
                {"type": "arc", "class": "night_ring", "width": "94%", "height": "94%", "at": [50, 50],
                 "value": {"$": "night_pct", "min": 0, "max": 100}},
                {"type": "image", "src": "mdi:weather-night", "alt": "moon", "tint": "muted", "width": "6mm",
                 "height": "6mm", "at": [50, 23]},
                label([{"expr": "floor(dawn_min / 60)"}, ":", {"expr": "wrap(dawn_min, 60)", "digits": 2}], [50, 46],
                      font="numeral", color="fg"),
                label("to sunrise", [50, 59], cls="cap"),
                *words("cloud", (("clear", None, 25), ("some cloud", 25, 70), ("overcast", 70, None))),
                label([{"$": "moon_illum", "step": 1}, " % moon"], [50, 80], cls="cap"),
            ]}
    return _common.tidy({"lumilang": 1, "id": NAME,
            "_design": {"backdrop": "lift, inverted (bg overhead, surface-1 at the rim: the horizon glow), no grain under the stars",
                        "why": "board class C: a level-1 radial lift is the one material it draws; "
                               "the star field is a motif on it (at/size/class path, 2-38 B an instance), seeded by the night",
                        "press": "none: a glance screen", "focal": "time to sunrise; the sky is the mood and the cloud reading"},
            "classes": classes, "root": root})


STATES = {
    "clear": {"night": 299, "cloud": 10, "moon_illum": 28, "night_pct": 62, "dawn_min": 252},
    "cloudy": {"night": 299, "cloud": 80, "moon_illum": 28, "night_pct": 62, "dawn_min": 252},
    "overcast": {"night": 299, "cloud": 100, "moon_illum": 28, "night_pct": 90, "dawn_min": 41},
    "tomorrow": {"night": 300, "cloud": 10, "moon_illum": 38, "night_pct": 15, "dawn_min": 612},
}

if __name__ == "__main__":
    sys.exit(_common.main(__file__, document, STATES["clear"],
                           extra={f"{NAME}-{name}.state.json": state for name, state in STATES.items() if name != "clear"}))
