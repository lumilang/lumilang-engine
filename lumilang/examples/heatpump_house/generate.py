#!/usr/bin/env python3
"""Generate heatpump_house.lumi.json - a heat pump in energy_house's house.

Two rooms with their radiators and the hot-water cylinder stand on the floor
under the shared roof, the outdoor unit outside the wall, each reading at the
thing it belongs to; a flow and a return pipe run under the floor, dots hopping
along whichever loop the pump drives. The house
fills the top three quarters of the stage, so its floor is a whole number of
the stage's own 0-100 units and the pipes below meet it. A round panel draws
the `face` instead: the same plant with one room.

State is what Home Assistant holds for a heat pump: per room a climate
entity's current temperature, its target and whether it calls for heat; a
water heater's temperature; the outlet, inlet and outdoor sensors; the
pump's binary sensor and the flow rate. A condition compares numbers, so
`action` and `mode` are the enumerations as numbers.
"""
import copy
import sys
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.append(str(HERE.parents[1]))
import _common  # noqa: E402
import _house as h  # noqa: E402

# action, what the unit is doing; mode, what it was asked to do.
IDLE, HEATING, HOT_WATER, DEFROST = range(4)
ACTIONS = ("Idle", "Heating", "Hot water", "Defrost")
MODES = ("Off", "Heat", "Auto")
TARGET = {"min": 16, "max": 26, "step": 0.5}
RATE = "flow_rate / 4"                              # a pipe's dots hop this often a second

# The house is drawn in a box this share of the stage's height; below it lies the cellar.
HOUSE_H = 75
FLOOR = h.FLOOR * HOUSE_H // 100                    # 72: where everything stands, in stage units
TOP = 30                                            # under the roof at every bay
OUT_Y, BACK_Y = 82, 91                              # the two pipes in the cellar
LIVING, BATH, CYLINDER, UNIT = 17, 37, 57, 81       # where each consumer stands
BAY = 15                                            # a bay's width: 7 mm on the smallest panel
SIDE = 2                                            # a consumer's two pipes, this far either side of it

# A pictogram's box per size class, millimetres: compact, regular, wide.
RADIATOR = ((6.6, 4.2), (10, 6.4), (17, 11))
TANK = ((5, 7.4), (7.5, 11), (12, 18))
OUTDOOR = ((10, 7.5), (13, 9.75), (22, 16.5))
# A line's weight where the base one reads wrong: heavier on the 7" panel, a finer pipe on a disc.
WEIGHTS = {"wide": {h.STROKE["stroke_width"]: "0.6mm", "0.5mm": "0.9mm"}, "round": {"0.5mm": "0.3mm"}}


def picture(parts, sizes, **place):
    """One `shapes` widget in a millimetre box that a larger panel states larger."""
    small, *larger = ({"width": f"{w}mm", "height": f"{t}mm"} for w, t in sizes)
    return {"type": "shapes", "children": parts, **small, **place,
            "when": dict(zip(("regular", "wide"), larger))}


def degrees(key, cls, lo, hi, step=0.1, **place):
    """A bound temperature and its sign in one voice; `lo`..`hi` reserve the widest reading."""
    number = {"$": key, "min": lo, "max": hi, "step": step}
    return {"type": "row", "gap": 0, "width": "hug", "height": "hug", **place,
            "children": [h.word(number, cls, text_align="end"), h.word("°", cls)]}


def words(key, names, cls):
    """One label per name, shown while `key` is its index: a pick chooses between two."""
    return [h.word(name, cls, hidden={"$": key, "ne": n}) for n, name in enumerate(names)]


def beside(word, key, lo, hi, step=0.1, **said):
    """A small reading after the word that says what it is."""
    return {"type": "row", "class": "pair",
            "children": [h.word(word, "note", **said), degrees(key, "note", lo, hi, step)]}


def bay(id_, x, width, text, pictogram, **touch):
    """A column standing on the floor at stage `x`: text from the top, the pictogram at the bottom."""
    return {"type": "col", "id": id_, "class": "bay", "at": [x, (TOP + FLOOR) // 2], "width": f"{width}%",
            "height": f"{FLOOR - TOP}%", "children": [*text, {"type": "spacer"}, pictogram], **touch}


def warms(key):
    return h.radiator({"$": f"{key}_heating", "eq": 1})


def setpoint(key):
    """A drag that moves a room's target by the finger's travel, reported once on release."""
    # relative: a room is touched anywhere, so the target never jumps to the finger
    turn = {"set": f"{key}_target", **TARGET, "direction": "to_top", "travel": "25mm"}
    return {"drag": {"mode": "relative", "y": turn}, "on": {"drag_end": f"{key}.set_temperature"}}


def room(key, name, x):
    text = [h.word(name, "note"), degrees(f"{key}_temp", "temp", 5, 35),
            # the word goes where a bay is only a finger wide
            beside("to", f"{key}_target", TARGET["min"], TARGET["max"], TARGET["step"],
                   when={"compact": {"hidden": True}})]
    return bay(key, x, BAY, text, picture(warms(key), RADIATOR), **setpoint(key))


BOOST = {"on": {"tap": {"set": {"dhw_boost": {"expr": "1 - dhw_boost"}}, "emit": "dhw.boost"}}}
CHARGING = {"expr": f"(action == {HOT_WATER}) + dhw_boost > 0"}


def hot_water():
    boosted = {"$": "dhw_boost", "eq": 1, "then": "Boost", "else": "Water"}
    text = [h.word(boosted, "note", reserve="Water"), degrees("dhw_temp", "temp", 5, 80, 1)]
    return bay("dhw", CYLINDER, BAY, text, picture(h.cylinder("dhw_temp", 20, 60, CHARGING), TANK), **BOOST)


def unit(sizes, **place):
    return picture(h.heat_pump(f"action != {IDLE}", {"$": "action", "ne": DEFROST}), sizes, **place)


def outdoors():
    text = [*words("action", ACTIONS, "state"), beside("outside", "outdoor_temp", -30, 45)]
    return bay("outdoors", UNIT, 30, text, unit(OUTDOOR))


def mode_key():
    step = {"mode": {"expr": f"(mode + 1) % {len(MODES)}"}}
    look = {"background_color": "surface_2", "color": "fg", "border_radius": "3.5mm",
            "width": "14mm", "height": "7mm", "justify": "center", "align": "center", "gap": "0.8mm",
            "when": {"wide": {"width": "26mm", "height": "11mm", "border_radius": "5.5mm"}},
            "while": [{"background_color": "surface_3", "state": "pressed"}]}
    return {"type": "row", "id": "mode", "at": [UNIT, 14], "style": look,
            "on": {"tap": {"set": step, "emit": "mode.set"}},
            # `muted` on a raised surface grades under a caption's floor: the word takes `fg` and the smaller face
            "children": [h.word("Mode", "key"), *words("mode", MODES, "state")]}


# an expression has no `and` or `or`: a product is both, a sum is either
NO_HEAT = {"expr": f"pump * ((action == {HEATING}) + (action == {DEFROST})) == 0"}
NO_CHARGE = {"expr": f"pump * (action == {HOT_WATER}) == 0"}


def thawing(then, other):
    return {"$": "action", "eq": DEFROST, "then": then, "else": other}


# a defrost takes its heat back out of the radiators: the water runs on the same way, the pipes swap colours
OUT, BACK = thawing("h_s_cool", "h_s_heat"), thawing("h_s_heat", "h_s_cool")


def pipe_ends():
    """The outlet and inlet temperatures where the two pipes meet the unit, each under a stub of its pipe."""
    # a heat or cool token is a mark, not a colour to read text in: the stub carries it, the number stays a note
    def end(word, ink, key):
        stub = {"type": "shapes", "width": "1.4mm", "height": "1mm",
                "children": [h.ln([[0, 50], [100, 50]], ["h_pipe", ink])]}
        # the word goes on the smallest panel, where the column is a number wide
        return [h.word(word, "note", when={"compact": {"hidden": True}}),
                {"type": "row", "class": "pair", "align": "center", "children": [stub, degrees(key, "note", 5, 80)]}]
    lines = end("flow", OUT, "outlet_temp") + end("return", BACK, "inlet_temp")
    return {"type": "col", "at": [92, (FLOOR + 100) // 2], "width": "hug", "height": "hug", "gap": 0,
            "align": "center", "children": lines}


def riser(x, y):
    """A pipe's rise from the cellar at height `y` to the floor at stage `x`."""
    return [[x, y], [x, FLOOR]]


def rest(points):
    return h.ln(points, "h_track")


def cellar():
    """Every pipe at rest and the walls between the bays: one widget."""
    drops = [rest(riser(x + side, y)) for x in (LIVING, BATH, CYLINDER)
             for side, y in ((-SIDE, BACK_Y), (SIDE, OUT_Y))]
    walls = [h.ln([[(a + b) // 2, TOP + 6], [(a + b) // 2, FLOOR]], "h_dim")
             for a, b in ((LIVING, BATH), (BATH, CYLINDER))]
    return {"type": "shapes", "width": "100%", "height": "100%", "children": [
        *walls, *drops,
        rest([[LIVING + SIDE, OUT_Y], *riser(UNIT - SIDE, OUT_Y)]),
        rest([[LIVING - SIDE, BACK_Y], *riser(UNIT + SIDE, BACK_Y)])]}


def circuit(x, still, out, back):
    """The unit's loop to the consumer at stage `x`: out along the upper pipe, back along the lower."""
    return [h.pipe(riser(UNIT - SIDE, OUT_Y)[::-1] + riser(x + SIDE, OUT_Y), out, RATE, still),
            h.pipe(riser(x - SIDE, BACK_Y)[::-1] + riser(UNIT + SIDE, BACK_Y), back, RATE, still)]


def stage():
    shell = {"type": "box", "width": "100%", "height": f"{HOUSE_H}%", "children": [h.house()]}
    parts = [shell, cellar(),
             *circuit(LIVING, NO_HEAT, OUT, BACK),
             # the second radiator's branch off the same two pipes, a dot each way
             h.pipe(riser(BATH + SIDE, OUT_Y), OUT, RATE, NO_HEAT, 1),
             h.pipe(riser(BATH - SIDE, BACK_Y)[::-1], BACK, RATE, NO_HEAT, 1),
             *circuit(CYLINDER, NO_CHARGE, "h_s_heat", "h_s_cool"),
             room("living", "Living", LIVING), room("bath", "Bath", BATH),
             hot_water(), outdoors(), mode_key(), pipe_ends()]
    return {"type": "box", "id": "stage", "height": "100%", "width": "100%", "children": parts,
            "when": {"round": {"hidden": True}}}


# ---- the round face: one room over the unit and the cylinder, in percent of the disc ----
R_ROOM, R_UNIT, R_TANK = (50, 28), (27, 70), (68, 70)
R_RADIATOR, R_CYLINDER = 27, 62     # where the two pictograms' centres fall on the disc


def plate(parts, at, width, height):
    """A pictogram on the page's ground, so a pipe listed before it ends under it."""
    return {**h.rect(at, f"{width}mm", f"{height}mm", background_color="bg"), "type": "shapes", "children": parts}


def face():
    ux, uy = R_UNIT
    to_room = [[[x, uy], [x, R_ROOM[1]]] for x in (R_RADIATOR + SIDE, R_RADIATOR - SIDE)]
    # these two run between the plates, not under them: a dot on so short a pipe would spend half its run hidden
    to_tank = [[[ux + 9, y], [R_CYLINDER - 4, y]] for y in (uy - SIDE, uy + SIDE)]
    flows = [h.pipe(to_room[0], OUT, RATE, NO_HEAT, 1),
             h.pipe(to_room[1][::-1], BACK, RATE, NO_HEAT, 1),
             h.pipe(to_tank[0], "h_s_heat", RATE, NO_CHARGE, 2),
             h.pipe(to_tank[1][::-1], "h_s_cool", RATE, NO_CHARGE, 2)]
    # both targets are boxes whose children sit by `at`, so a pictogram's centre is a known point of the disc
    living = {"type": "box", "id": "r_living", "class": "bay", "at": list(R_ROOM), "width": "72%", "height": "32%",
              **setpoint("living"), "children": [
                  plate(warms("living"), [18, 50], 4.4, 2.8),
                  {"type": "col", "at": [64, 50], "width": "hug", "height": "hug", "align": "center", "gap": 0,
                   "children": [degrees("living_temp", "r_temp", 5, 35),
                                degrees("living_target", "r_note", TARGET["min"], TARGET["max"], TARGET["step"])]}]}
    tank = {"type": "box", "id": "r_dhw", "class": "bay", "at": list(R_TANK), "width": "7mm", "height": "7mm",
            **BOOST, "children": [plate(h.cylinder("dhw_temp", 20, 60, CHARGING), [28, 50], 2.6, 4.2),
                                  degrees("dhw_temp", "r_note", 5, 80, 1, at=[72, 50])]}
    tracks = {"type": "shapes", "width": "100%", "height": "100%", "children": [rest(p) for p in to_room + to_tank]}
    outdoor = plate(h.heat_pump(f"action != {IDLE}", {"$": "action", "ne": DEFROST}), list(R_UNIT), 5.6, 4.2)
    return {"type": "box", "id": "face", "height": "100%", "width": "100%", "hidden": True,
            "when": {"round": {"hidden": False}},
            "children": [tracks, *flows, living, outdoor, tank,
                         {"type": "col", "at": [62, 50], "width": "hug", "height": "hug",
                          "children": words("action", ACTIONS, "state")}]}


def bolder(node):
    """Every line weight stated once gets its weight for the wide panel, and a pipe its weight on a disc."""
    if isinstance(node, list):
        for part in node:
            bolder(part)
    elif isinstance(node, dict):
        for key in ("stroke_width", "border_width"):
            for size, weights in WEIGHTS.items():
                if node.get(key) in weights:
                    node.setdefault("when", {}).setdefault(size, {})[key] = weights[node[key]]
        for key, part in node.items():
            if key != "when":
                bolder(part)
    return node


def build_doc():
    # a deep copy: bolder() writes into the class dicts, which _house's other users share
    classes = {
        **copy.deepcopy(h.CLASSES),
        "temp": {"color": "fg", "font": "body", "when": {"regular": {"font": "title"}}},
        "note": {"color": "muted", "font": "caption", "when": {"wide": {"font": "body"}}},
        "state": {"color": "fg", "font": "label", "when": {"wide": {"font": "title"}}},
        "key": {"color": "fg", "font": "caption", "when": {"wide": {"font": "body"}}},
        # a role is a pixel size and a disc is the densest glass: its two faces are a step larger
        "r_temp": {"color": "fg", "font": "title"}, "r_note": {"color": "muted", "font": "body"},
        "pair": {"gap": "0.6mm", "width": "hug", "height": "hug"},
        # border_width 0: a box with no fill is a hairline on a 1-bit panel
        "bay": {"align": "center", "gap": "0.2mm", "border_width": 0, "border_radius": "1.5mm",
                "while": [{"state": "pressed", "background_color": "surface_2"},
                          {"state": "dragging", "background_color": "surface_2"}]},
    }
    root = {"type": "box", "height": "fill", "width": "fill", "children": [stage(), face()],
            "style": {"padding": "0.6mm", "when": {"wide": {"padding": "3mm"}, "round": {"padding": 0}}}}
    return bolder(h.tidy({"lumilang": 1, "id": HERE.parent.name, "classes": classes, "root": root}))


def reading(action, **over):
    running = action != IDLE
    calls = int(action == HEATING)
    return {"mode": 1, "action": action, "pump": int(running), "flow_rate": 18 * running,
            "outdoor_temp": 3.5, "outlet_temp": 35.2, "inlet_temp": 30.1,
            "living_temp": 20.6, "living_target": 21.0, "living_heating": calls,
            "bath_temp": 22.4, "bath_target": 23.0, "bath_heating": calls,
            "dhw_temp": 47, "dhw_boost": 0, **over}


CASES = {   # heatpump_house-<case>.state.json
    "dhw": reading(HOT_WATER, outlet_temp=54.8, inlet_temp=48.9, dhw_temp=44, dhw_boost=1, flow_rate=24,
                   living_temp=21.0, bath_temp=22.9),
    "idle": reading(IDLE, outlet_temp=27.3, inlet_temp=26.8, living_temp=21.2, bath_temp=23.1, dhw_temp=50),
    "defrost": reading(DEFROST, outdoor_temp=-1.5, outlet_temp=18.4, inlet_temp=26.2, flow_rate=12),
}

if __name__ == "__main__":
    others = {f"{HERE.parent.name}-{case}.state.json": values for case, values in CASES.items()}
    raise SystemExit(_common.main(HERE, build_doc, reading(HEATING), extra=others))
