"""The LED meter two examples share: one `vu_meter` component, one look.

Ten 4 dB cells from -40 dB in one `shapes` widget (UI-59): the level is a
named value computed once per frame, and each cell is lit while it is under
it, else `dim` in its zone's colour. `db` is the signal in dB, 22 dB under
the fader's own reading, so 0 dB fills the green cells and +10 reaches red;
noise steps every 100 ms and `seed` keeps two meters apart.
"""
from _values import calc, pick  # noqa: E402

CELLS, CELL_DB, HEADROOM = 10, 4, 22
ZONES = (("ok", 7), ("warn", 2), ("danger", 1))
PULSE = "8 * rand(floor(g.uptime / 100) + seed)"
LIT = f"clamp(floor((db + {PULSE} + {HEADROOM}) / {CELL_DB}), 0, {CELLS})"

# the meter's own styles: they travel with the component
CLASSES = {
    "cell": {"width": "100%", "height": "8%", "border-radius": "0.3mm"},
    "dim": {"background-opacity": 25},
}


def vu_meter():
    """One `shapes` widget: the level computed once per frame, and each cell lit while it is under it."""
    zones, base = [], 0
    for zone, n in ZONES:
        cell = {"type": "box", "class": ["cell", pick(calc(f"level > i + {base}"), "", "dim")],
                "style": {"background-color": zone},
                "at": {"x": 50, "y": calc(f"{100 - 100 // CELLS // 2} - (i + {base}) * {100 // CELLS}")}}
        zones.append({"type": "repeat", "count": n, "children": [cell]})
        base += n
    root = {"type": "shapes", "width": "3mm", "height": "fill", "binding": {"level": calc(LIT)}, "children": zones}
    return {"params": {"db": -60, "seed": 0}, "classes": CLASSES, "root": root}
