"""Dial materials for the braid watch: the disc under the readings and the hands, drawn once into the cached wall.

Each takes `kernel` (a chip that paints fill marks) and returns the nodes that replace the braided wire. The lamp is
LIGHT for every one of them, as it is for the hands' shadows.
"""

from _watch import LIGHT, UNIT, around, chip, disc, group, lobe, ring, stroke

DIAL_PX = 176  # the dial disc, as the braid's


def pool(centre, size, opacity, colour="fg"):
    """A soft glow where the lamp lands, in panel percent: a widget, which every chip draws."""
    return disc(
        centre, size, {"background-color": colour, "fill-glow": 100, "background-opacity": opacity}
    )


def engraved_metal(kernel):
    """Engraved rings out to the rim and a ray-turned medallion: machine-turned metal. The kernel cuts both in one node
    each; elsewhere a ramp with the same lines written out (coarser, more records)."""
    radius = DIAL_PX / 2 / UNIT
    medallion = 0.70 * radius
    edge = {
        "background-color": "surface-3",
        "gradient-to": "surface-2",
        "gradient-shape": "radial",
        "fill-dither": True,
    }
    middle = {
        "background-color": "surface-3",
        "gradient-to": "surface-2",
        "gradient-shape": "radial",
        "fill-dither": True,
    }
    nodes = []
    if kernel:
        nodes.append(
            disc(
                (50, 50),
                DIAL_PX,
                {
                    **edge,
                    "fill-pattern": "rings",
                    "fill-pitch": 4,
                    "fill-level": 38,
                    "fill-blur": 60,
                    "fill-alpha": 34,
                    "fill-color": "fg",
                },
            )
        )
        nodes.append(
            disc(
                (50, 50),
                2 * medallion * UNIT,
                {
                    **middle,
                    "fill-pattern": "spokes",
                    "fill-count": 120,
                    "fill-level": 40,
                    "fill-alpha": 26,
                    "fill-color": "fg",
                },
            )
        )
    else:
        nodes += [disc((50, 50), DIAL_PX, edge), disc((50, 50), 2 * medallion * UNIT, middle)]
        grooves = [
            chip(
                (50, 50),
                2 * groove * UNIT,
                2 * groove * UNIT,
                {
                    "border-width": 1,
                    "border-color": "fg",
                    "opacity": 14,
                    "border-radius": "60mm",
                    "background-opacity": 0,
                },
            )
            for groove in [
                medallion + 1.0 + 0.9 * index
                for index in range(int((radius - medallion - 1) / 0.9))
            ]
        ]
        rays = [
            stroke([around((50, 50), 6, angle), around((50, 50), medallion - 0.4, angle)], "ray")
            for angle in range(0, 360, 6)
        ]
        nodes.append(group([*grooves, *rays]))
    nodes.append(
        group(
            [
                ring(medallion - 0.5, medallion + 0.1, "outline"),
                *lobe(medallion - 0.5, medallion + 0.2, LIGHT, 110, "fg", 60),
            ]
        )
    )
    nodes.append(pool(around((50, 50), 0.45 * radius, LIGHT), 120, 16))
    return nodes


def sunray(kernel):
    """Satin sunray: a mid-grey ground with a fine grain and a gloss where the lamp lands. The kernel adds soft rays in the
    same node (a satin sunray); elsewhere wedges of light fanning from the middle, stacked so their edges soften."""
    radius = DIAL_PX / 2 / UNIT
    ground = {
        "background-color": "surface-2",
        "gradient-to": "surface-3",
        "gradient-shape": "radial",
        "fill-dither": True,
        "fill-grain": 5,
        "fill-seed": 11,
    }
    if kernel:
        ground = {
            **ground,
            "fill-pattern": "spokes",
            "fill-count": 72,
            "fill-level": 50,
            "fill-blur": 80,
            "fill-alpha": 30,
            "fill-color": "fg",
        }
    nodes = [disc((50, 50), DIAL_PX, ground)]
    if not kernel:
        nodes.append(group(wedge(radius - 0.4, LIGHT, 70, 26, 5)))
    nodes.append(pool(around((50, 50), 0.5 * radius, LIGHT), 130, 18))
    nodes.append(pool(around((50, 50), 0.5 * radius, LIGHT + 180), 90, 6))
    return nodes


def wedge(reach, centre, widest, peak, steps=4):
    """Light fanning from the dial's centre toward `centre`, fading out either side: nested wedges each adding a share."""
    each = round(100 * (1 - (1 - peak / 100) ** (1 / steps)))
    wedges = []
    for step in range(steps):
        span = widest * (steps - step) / steps
        arc = [
            around((50, 50), reach, centre - span / 2 + span * index / 14) for index in range(15)
        ]
        wedges.append(
            {
                "type": "polygon",
                "points": [[50, 50], *arc],
                "style": {"fill-color": "fg", "opacity": each},
            }
        )
    return wedges


BACKDROPS = {"guilloche": engraved_metal, "sunray": sunray}
