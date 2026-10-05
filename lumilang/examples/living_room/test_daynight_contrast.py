#!/usr/bin/env python3
"""living_room's time-of-day looks stay visible in every theme: for each of theme.json's directions in dark, light and night
(colour display), the colour each time-layer class paints, blended at its own opacity as LVGL blends it, is compared with the
surface it lies on. A translucent light (the sun through the window and the door, low in the evening) must reach APCA |Lc| 8
at its brightest edge against the rug and the door's mat in every theme, the floor
the room generators use too; and every look keeps an OKLab distance from its surface (0.04 for a translucent light, 0.08 for a
solid prop, a lit lamp or a sky against the day sky it replaces), since these marks differ in hue more than in lightness and
APCA reads a small lightness step as 0. The tokens come from the document's classes; lumilang/theme.py derives them
(lumilang-tools' lumilang-theme is generated from it, byte for byte).

    python3 lumilang/examples/living_room/test_daynight_contrast.py
"""
import sys
from pathlib import Path
import json

EXAMPLE = Path(__file__).resolve().parent
sys.path.insert(0, str(EXAMPLE.parents[1]))
from theme import DATA, apca, derive, lin_to_oklab, srgb_to_lin  # noqa: E402

LIGHT, SOLID, LC_TRANSLUCENT = 0.04, 0.08, 8
# (time-layer class, the surface token under it as living_room.gen.mjs paints it, the OKLab floor)
PAIRS = [("beam", "outline", LIGHT), ("beam_low", "outline", LIGHT),   # on the rug and the door's mat
         ("cup", "accent", SOLID), ("book", "accent", SOLID), ("hood_lit", "outline", SOLID),
         # the lit hood hangs in front of the window: against the evening and night sky behind it its own bg outline
         # separates it, so the fill needs only the translucent floor there
         ("hood_lit", "heat", LIGHT), ("hood_lit", "shade", LIGHT),
         ("glass_dusk", "cool", SOLID), ("glass_night", "cool", SOLID)]
THEMES = [(d, m) for d in DATA["directions"] for m in ("dark", "light", "night")]


def oklab_gap(a, b):
    """Euclidean distance of two sRGB colours in OKLab."""
    pa, pb = (lin_to_oklab(*(srgb_to_lin(v / 255) for v in c)) for c in (a, b))
    return sum((x - y) ** 2 for x, y in zip(pa, pb)) ** 0.5


def problems(name, cls, surface, floor):
    """Each theme in which class `cls`, laid at its opacity over `surface`, falls under a floor."""
    token = cls.get("background_color") or cls.get("fill_color")
    opa = cls.get("background_opacity", 100)
    for direction, mode in THEMES:
        tok, _ = derive(direction, mode=mode)
        under = tok[surface]
        shown = tuple(round(f * opa / 100 + u * (100 - opa) / 100) for f, u in zip(tok[token], under))
        where = f"{name} ({token} at {opa}%) on {surface}, {direction}-{mode}"
        if oklab_gap(shown, under) < floor:
            yield f"{where}: OKLab {oklab_gap(shown, under):.3f} < {floor}"
        if opa < 100 and abs(apca(shown, under)) < LC_TRANSLUCENT:
            yield f"{where}: |Lc| {abs(apca(shown, under)):.1f} < {LC_TRANSLUCENT}"


classes = json.loads((EXAMPLE / "living_room.lumi.json").read_text())["classes"]
classes["beam_low"] = {**classes["beam"], **classes["beam_low"]}   # a pick over the beam: it keeps the beam's opacity
found = [f"{n}: not a class of living_room.lumi.json" for n, _, _ in PAIRS if n not in classes]
found += [p for n, s, fl in PAIRS if n in classes for p in problems(n, classes[n], s, fl)]
for p in found:
    print(f"FAIL {p}")
print(f"test_daynight_contrast: {len(found)} failure(s)" if found else
      f"test_daynight_contrast: {len(PAIRS)} looks visible in all {len(THEMES)} themes")
sys.exit(1 if found else 0)
