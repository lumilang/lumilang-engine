#!/usr/bin/env python3
"""Generate garden.lumi.json - a garden whose beds are its irrigation zones and whose sky is its weather.

The sky, sun or moon, clouds by cover and rain from the rain sensor are _scenery.py's. Each bed's soil
is coloured by its moisture and its plants droop when it is dry; its sprinkler sprays in steps while
the valve is open, and the bed is the valve's control. The garden lamp lights the lawn at night.
A round panel keeps two beds, drawn closer, as targets; the lamp goes.
"""
import pathlib
import sys

sys.path.append(str(pathlib.Path(__file__).resolve().parent.parent))
import _common  # noqa: E402
import _room  # noqa: E402
import _scenery as sc  # noqa: E402
from _scenery import canvas, line, poly, rect, rep  # noqa: E402

SUN, CLOUD, RAIN, LAMP = "sun.up", "cloud", "rain", "lamp.on"
ZONES = ("z1", "z2", "z3")                     # node ids: the valve each bed stands for
ON = {z: f"{z}.on" for z in ZONES}              # 1 while the valve is open
MOIST = {z: f"{z}.moist" for z in ZONES}        # soil moisture, 0-100
BED_X = {"z1": 20, "z2": 50, "z3": 80}          # a bed's centre, percent of the garden box
NAME = {"z1": "Roses", "z2": "Herbs", "z3": "Veg"}
VERB = {"zone": "valve.toggle", LAMP: "light.toggle"}
FAR = [(0, 36), (12, 31), (24, 29), (36, 33), (50, 36), (63, 30), (78, 27), (90, 31), (100, 34)]
NEAR = [(0, 44), (14, 40), (30, 42), (46, 45), (60, 41), (76, 39), (92, 42), (100, 44)]
LAWN = 56                                        # the lawn's top, percent of the panel
FINGER = {"min-width": "7mm", "min-height": "7mm"}
ROUND_HIDES, COMPACT_HIDES = _room.hides("round"), _room.hides("compact")

CLASSES = {
    **sc.CLASSES,
    "hit": _room.HIT,
    "wall": {"background-color": "surface-2"},
    "roof": {"fill-color": "surface-3"},
    "door": {"background-color": "surface-3", "border-radius": "0.4mm"},
    "pane_day": {"background-color": "cool", "background-opacity": 50},
    "pane_lit": {"background-color": "light"},
    "fence": {"background-color": "muted", "border-radius": "0.6mm"},
    "fence_n": {"background-color": "surface-2", "border-radius": "0.6mm"},
    "rail": {"background-color": "muted"},
    "rail_n": {"background-color": "surface-2"},
    "bark": {"background-color": "surface-3"},
    "bark_n": {"background-color": "bg"},
    "bird": {"stroke-color": "surface-3", "stroke-width": "0.4mm", "when": {"round": {"stroke-width": "0.15mm"}}},
    "crown": {"background-color": "grass", "border-radius": 256},
    "crown_hi": {"background-color": "ok", "border-radius": 256},
    "crown_n": {"background-color": "surface-1", "border-radius": 256},
    "plank": {"background-color": "surface-3", "border-radius": "0.5mm"},
    "plank_n": {"background-color": "surface-2", "border-radius": "0.5mm"},
    "seam": {"stroke-color": "surface-2", "stroke-width": "0.4mm"},
    "wet": {"background-color": "surface-1", "border-radius": 256},
    "damp": {"background-color": "accent-container", "border-radius": 256},
    "dry": {"background-color": "heat", "background-opacity": 55, "border-radius": 256},
    "stem": {"background-color": "ok", "width": "0.5mm", "when": {"round": {"width": "0.25mm"}}},
    # no compact patch: a round panel is compact too, and in one class a compact patch outranks a round one
    "head": {"border-radius": 256, "width": "1.4mm", "height": "1.4mm",
             "when": {"wide": {"width": "2mm", "height": "2mm"}, "round": {"width": "0.6mm", "height": "0.6mm"}}},
    **{flower: {"background-color": token} for flower, token in (("rose", "danger"), ("herb", "shade"), ("veg", "heat"), ("wilted", "muted"))},
    "riser": {"background-color": "outline", "width": "0.6mm"},
    "spray": {"background-color": "water", "border-radius": 256, "width": "1mm", "height": "1mm",
              "when": {"wide": {"width": "1.4mm", "height": "1.4mm"}, "round": {"width": "0.5mm", "height": "0.5mm"}}},
    "post": {"stroke-color": "surface-3", "stroke-width": "0.8mm"},
    "lantern_on": {"background-color": "light", "border-radius": "0.4mm"},
    "lantern_off": {"background-color": "surface-3", "border-radius": "0.4mm"},
    "pool": {"background-color": "light", "background-opacity": 14, "border-radius": 256},
    "name": {"font": "caption", "color": "muted"},
    "reading": {"font": "caption", "color": "fg"},
}


def sky():
    """Sky bands, stars and clouds by cover over the whole panel; the sun or moon in its own group."""
    bird = line([(0, 0), (50, 70), (100, 0)], "bird", width="3%", height="2%", hidden={"expr": f"{SUN} == 0 ? 1 : {RAIN}"},
                at=[{"expr": "57 + i * 5"}, {"expr": "9 + i * 3"}])
    return [canvas([*sc.sky(SUN), sc.stars(SUN, 8), sc.clouds(CLOUD, RAIN, SUN, [(24, 12), (52, 7), (36, 22)]),
                    rep(2, bird)]),
            sc.sun_moon(SUN, (74, 20), f"100 - {CLOUD}", hide_sun=f"{RAIN} == 1")]


def land():
    """Hills, lawn, fence, a tree and the house's corner, each with its own night; night over the lawn."""
    # boxes, not polygons: a polygon holds its own points, and twelve of them cost kilobytes
    picket = rect(0, 48, 3, 58, sc.day(SUN, "fence", "fence_n"), at=[{"expr": "i * 6.25 + 3"}, 53])
    crown = sc.day(SUN, "crown", "crown_n")
    return canvas([
        sc.hill(FAR, 50, SUN, "hill_far"),
        sc.hill(NEAR, LAWN + 1, SUN, "hill_near"),
        *sc.lawn(LAWN),
        sc.veil(SUN, LAWN),
        rep(16, picket),
        *(rect(0, y, 100, y + 1, sc.day(SUN, "rail", "rail_n")) for y in (50, 54)),
        rect(41, 30, 43, 47, sc.day(SUN, "bark", "bark_n")), rect(36, 18, 48, 34, crown), rect(34, 26, 42, 37, crown),
        rect(40, 21, 45, 28, sc.day(SUN, "crown_hi", "crown_n")),
        rect(0, 20, 9, LAWN + 2, "wall"), poly([(0, 13), (12, 22), (0, 22)], "roof"),
        rect(3, 28, 7, 38, sc.day(SUN, "pane_day", "pane_lit")), rect(4, 44, 8, LAWN + 1, "door"),
    ])


def rain():
    """Rain from the sensor: short streaks from the lowest cloud's base down over the hills, every 250 ms."""
    streak = line([(100, 0), (0, 100)], "drop", width="2%", height="22%",
                  at=[{"expr": "i * 10 + 5"}, {"expr": "(i * 37 + ph * 11) % 100"}])
    return canvas([rep(10, streak)], at=(50, 37), h="20%", binding={"ph": sc.beat(f"{RAIN} == 1", 250)},
                  hidden={"$": RAIN, "eq": 0})


def of_bed(b, key):
    """The value of `key`'s bed `b` (an expression, 0-2): each bed's own state key."""
    return f"({b} == 0 ? {key['z1']} : {b} == 1 ? {key['z2']} : {key['z3']})"


def beds():
    """The three raised beds in one group, from 60% of the garden's height down: soil coloured by moisture,
    five plants each that droop when it is dry, the sprinklers' risers between two plants, the front planks."""
    x = "20 + i * 30"
    wet = {z: f"w{z[1]}" for z in ZONES}   # a bed's soil: 0 dry, 1 damp, 2 wet, one named value per bed
    soil = {"expr": f"{of_bed('i', wet)} == 0", "then": "dry",
            "else": {"expr": f"{of_bed('i', wet)} == 2", "then": "wet", "else": "damp"}}
    dry = f"{of_bed('floor(i / 5)', wet)} == 0"
    px = "i % 5 * 4 + floor(i / 5) * 30 + 12"
    stem = {"type": "box", "class": "stem", "at": [{"expr": px}, {"expr": f"{dry} ? 45 : 37.5"}],
            "height": {"expr": f"{dry} ? 10% : 25%"}}
    head = {"type": "box", "class": ["head", {"expr": dry, "then": "wilted", "else": {
                "expr": "i < 5", "then": "rose", "else": {"expr": "i < 10", "then": "herb", "else": "veg"}}}],
            "at": [{"expr": px}, {"expr": f"{dry} ? 40 : 25"}]}
    return canvas([rep(3, rect(0, 45, 22, 58, soil, at=[{"expr": x}, 51])), rep(15, stem, head),
                   rep(3, rect(0, 37, 1, 52, "riser", at=[{"expr": f"{x} + 2"}, 45])),
                   rep(3, rect(0, 52, 24, 80, sc.day(SUN, "plank", "plank_n"), at=[{"expr": x}, 66]))],
                  at=(50, 80), h="40%",
                  binding={wet[z]: {"expr": f"{MOIST[z]} < 30 ? 0 : {MOIST[z]} > 65 ? 2 : 1"} for z in ZONES})


def sprays():
    """Each open valve's sprinkler: five drops from its riser flowing along an arc, a slot every 200 ms."""
    b = "floor(i / 5)"
    # every other of ten slots, one slot on per beat: five drops over five fixed slots would only trade places
    t = "((ph + i % 5 * 2) % 10 + 0.5) / 10"
    drop = {"type": "box", "class": "spray", "hidden": {"expr": f"{of_bed(b, ON)} == 0"},
            "at": [{"expr": f"10 + {b} * 30 + 24 * {t}"}, {"expr": f"100 - 360 * {t} * (1 - {t})"}]}
    on = " + ".join(ON[z] for z in ZONES)
    return canvas([rep(15, drop)], at=(50, 66), h="18%", binding={"ph": sc.beat(f"{on} > 0", 200)},
                  hidden={"expr": f"{on} == 0"})


def zone(z):
    """A bed's target and its reading; a round panel keeps the drawing of the middle one but not its target."""
    target = {"type": "box", "id": z, "class": "hit", "at": [BED_X[z], 80], "width": "24%", "height": "22%",
              **FINGER, "checked": {"$": ON[z], "eq": 1}, "on": {"tap": VERB["zone"]}}
    reading = {"type": "row", "at": [BED_X[z], 96], "width": "hug", "height": "hug", "gap": "0.6mm", "when": COMPACT_HIDES,
               "children": [{"type": "label", "class": "name", "text": NAME[z]},
                            {"type": "label", "class": "reading", "text": {"$": MOIST[z], "min": 0, "max": 100, "step": 1}},
                            {"type": "label", "class": "name", "text": "%"}]}
    return [dict(target, when=ROUND_HIDES) if z == "z2" else target, reading]


def garden():
    """The beds, their sprays, targets and readings, in one box a round panel narrows onto its disc."""
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "style": {"padding": 0},
            "when": {"round": {"width": "80%", "height": "88%"}},
            "children": [beds(), sprays(), *(p for z in ZONES for p in zone(z))]}


def lamp():
    """The garden lamp behind the beds, its lantern lit and a pool of light round it while on; and its target."""
    off = {"$": LAMP, "eq": 0}
    body = canvas([
        rect(80, 30, 100, 60, "pool", hidden=off), rect(84, 70, 100, 80, "pool", hidden=off),
        line([(92, 42), (92, 76)], "post"),
        poly([(89, 36), (95, 36), (92, 33)], "roof"),
        rect(90, 36, 94, 43, {"$": LAMP, "eq": 1, "then": "lantern_on", "else": "lantern_off"}),
    ], when=ROUND_HIDES)
    hit = {"type": "box", "id": "lamp", "class": "hit", "at": [92, 57], "width": "7%", "height": "44%", **FINGER,
           "checked": {"$": LAMP, "eq": 1}, "on": {"tap": VERB[LAMP]}, "when": ROUND_HIDES}
    return [body, hit]


def build_doc():
    body, hit = lamp()   # the pool lies on the lawn under bed z3: draw it before the beds, its target after
    title = {"type": "label", "at": [13, 6], "text": "Garden", "when": ROUND_HIDES,
             "style": {"font": "caption", "color": "fg"}}
    root = {"type": "box", "width": "fill", "height": "fill", "style": {"background-color": "bg", "padding": 0},
            "children": [*sky(), land(), rain(), body, garden(), hit, title]}
    return _common.tidy({"lumilang": 1, "id": "garden", "classes": dict(CLASSES), "root": root})


def state(z=(1, 0, 0), moist=(70, 45, 20), sun=1, cloud=30, rain_=0, lamp_=0):
    return {**{ON[k]: v for k, v in zip(ZONES, z)}, **{MOIST[k]: v for k, v in zip(ZONES, moist)},
            SUN: sun, CLOUD: cloud, RAIN: rain_, LAMP: lamp_}


SCENES = {
    "morning": state(),
    "noon_dry": state(z=(0, 0, 0), moist=(25, 15, 10), cloud=0),
    "rain": state(z=(0, 0, 0), moist=(80, 75, 70), cloud=100, rain_=1),
    "night": state(z=(0, 1, 1), moist=(55, 40, 60), sun=0, cloud=40, lamp_=1),
}


if __name__ == "__main__":
    sys.exit(_common.main(__file__, build_doc, SCENES["morning"],
                          extra={f"garden-{k}.state.json": v for k, v in SCENES.items()}))
