#!/usr/bin/env python3
"""Generate sunburst-tri.lumi.json - sunburst/'s document with each petal ONE
3-point `polygon`, the shape LVGL's music demo draws its spectrum with
(lv_demo_music_main.c, spectrum_draw_event_cb): a wedge from the centre,
where the disc hides its tip, out to two polar points at the petal's reach,
turned into place by `rotate` (UI-50) from one `repeat` (UI-51). A 3-point
polygon draws as one native triangle where sunburst/'s quad fills row by
row. Everything else - dial, disc, fill, readings - is sunburst/'s own.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402
from sunburst import generate as sunburst  # noqa: E402

_HALF_DEG = 10  # of an 11.25-degree half-sector (360/16/2): the seam between petals


def _petal_points():
    """The tip at the centre, under the disc; two corners at the eased reach."""
    reach = {"expr": "29+value"}  # `value`: this petal's eased slot of `levels`
    return [[50, 50], {"radius": reach, "angle": -_HALF_DEG},
            {"radius": reach, "angle": _HALF_DEG}]


def build_doc():
    doc = sunburst.build_doc()
    doc["id"] = "sunburst_tri"
    ring = doc["root"]["children"][0]["children"][0]
    ring["children"] = [dict(ring["children"][0], points=_petal_points())]
    return doc


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, sunburst.STATE, sunburst.SEQUENCE))
