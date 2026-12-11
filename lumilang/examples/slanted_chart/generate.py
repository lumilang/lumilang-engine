#!/usr/bin/env python3
"""Generate slanted_chart.lumi.json - 24 hourly bars on a pitched floor, one camera group the panel projects, shades and presses (UI-104).

Each bar is a front, a side and a top face whose heights read the state keys kw0..kw23. The camera is orthographic, so a 2D
label placed from the same projection lands on its 3D point. slanted_chart-repeat.lumi.json draws the same chart from one fixed view, no camera.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import Val, calc, pick  # noqa: E402

HOURS = 24
ANGLE, PITCH = 30, 38                  # degrees: about z, and above the ground
SLOT, BAR = 1.0, 0.72                  # world units: a bar's slot along x, and its width and depth
FLOOR_HALF_DEPTH = 0.85
UNITS_PER_KW, KW_TOP = 2.4, 4          # a value past KW_TOP rises above the walls
LEFT = -HOURS * SLOT / 2
RIGHT = -LEFT
WALL_TOP = KW_TOP * UNITS_PER_KW
DESIGN_ASPECT = 1.3                    # width over height of the group the scale pair is fitted to; scale is % of each side, so another aspect stretches
WALL_BACK, WALL_SIDE = {"fill-color": "surface-1"}, {"fill-color": "surface-2"}
LIGHT = [-0.45, 0.4, 0.8]
LEVELS = [-0.1, 0.2, 0.45, 0.7]
RUN_BARS = 12                          # a repeat counts to 16: the repeat document paints the day as two runs of 12

COSINE, SINE = math.cos(math.radians(ANGLE)), math.sin(math.radians(ANGLE))
PITCH_SINE, PITCH_COSINE = math.sin(math.radians(PITCH)), math.cos(math.radians(PITCH))


def unit_projection(x, y, z):
    """(right, down) of a world point in the camera's scale units, before its scale and origin."""
    return x * COSINE + y * SINE, (y * COSINE - x * SINE) * PITCH_SINE - z * PITCH_COSINE


def fitted_camera():
    """The camera's scale pair and origin, in % of the group, that centre the whole chart in it with room for the labels."""
    corners = [unit_projection(x, y, z) for x in (LEFT, RIGHT) for y in (-FLOOR_HALF_DEPTH, FLOOR_HALF_DEPTH) for z in (0, WALL_TOP)]
    low_x, high_x = min(corner[0] for corner in corners), max(corner[0] for corner in corners)
    low_y, high_y = min(corner[1] for corner in corners), max(corner[1] for corner in corners)
    margin_side, margin_top, margin_bottom = 5, 13, 10
    scale_x = min((100 - 2 * margin_side) / (high_x - low_x), (100 - margin_top - margin_bottom) / (high_y - low_y) / DESIGN_ASPECT)
    scale_y = scale_x * DESIGN_ASPECT
    origin_x = margin_side + (100 - 2 * margin_side - (high_x - low_x) * scale_x) / 2 - low_x * scale_x
    origin_y = margin_top + (100 - margin_top - margin_bottom - (high_y - low_y) * scale_y) / 2 - low_y * scale_y
    return (scale_x, scale_y), (origin_x, origin_y)


SCALE, ORIGIN = fitted_camera()
RISE = UNITS_PER_KW * PITCH_COSINE * SCALE[1]   # % of the group one kW lifts a bar's top on screen


def on_group(x, y, z):
    """A world point as [x %, y %] of the group."""
    right, down = unit_projection(x, y, z)
    return ORIGIN[0] + right * SCALE[0], ORIGIN[1] + down * SCALE[1]


def number(value):
    return value if isinstance(value, str) else round(value, 2)   # the schema refuses more decimals than the panel draws


def slot_edges(hour):
    return LEFT + hour * SLOT, LEFT + (hour + 1) * SLOT


def slot_centre(hour):
    return LEFT + (hour + 0.5) * SLOT


def facing(points, outward):
    """`points` wound so Newell's normal, which the panel shades a loose face by, points along `outward`; a bound height counts as 1."""
    normal = [0.0, 0.0, 0.0]
    for index, here in enumerate(points):
        there = points[(index + 1) % len(points)]
        height_here, height_there = (1.0 if isinstance(end[2], str) else end[2] for end in (here, there))
        normal[0] += (here[1] - there[1]) * (height_here + height_there)
        normal[1] += (height_here - height_there) * (here[0] + there[0])
        normal[2] += (here[0] - there[0]) * (here[1] + there[1])
    return points if sum(part * wanted for part, wanted in zip(normal, outward)) > 0 else points[::-1]


def face(points, outward, paint=None, item_id=None, style=None):
    node = {"type": "face", "points": [[coordinate if isinstance(coordinate, (dict, Val)) else number(coordinate) for coordinate in point]
                                       for point in facing(points, outward)]}
    for key, value in (("class", paint), ("id", item_id), ("style", style)):
        if value:
            node[key] = value
    return node


def selected(hour):
    return pick(calc(f"sel == {hour}"), "hot", "bar")


def tile_paint(hour):
    return pick(calc(f"sel == {hour}"), "tile_hot", "tile_night" if hour < 6 or hour >= 21 else "tile_day")


def floor_corners(start, end):
    return [(start, -FLOOR_HALF_DEPTH, 0), (end, -FLOOR_HALF_DEPTH, 0), (end, FLOOR_HALF_DEPTH, 0), (start, FLOOR_HALF_DEPTH, 0)]


def wall_corners():
    back = [(LEFT, -FLOOR_HALF_DEPTH, 0), (RIGHT, -FLOOR_HALF_DEPTH, 0), (RIGHT, -FLOOR_HALF_DEPTH, WALL_TOP), (LEFT, -FLOOR_HALF_DEPTH, WALL_TOP)]
    side = [(RIGHT, -FLOOR_HALF_DEPTH, 0), (RIGHT, FLOOR_HALF_DEPTH, 0), (RIGHT, FLOOR_HALF_DEPTH, WALL_TOP), (RIGHT, -FLOOR_HALF_DEPTH, WALL_TOP)]
    return back, side


def grid_points():
    """One gridline per kW along the back wall and on across the side wall."""
    return [[(LEFT, -FLOOR_HALF_DEPTH, kw * UNITS_PER_KW), (RIGHT, -FLOOR_HALF_DEPTH, kw * UNITS_PER_KW), (RIGHT, FLOOR_HALF_DEPTH, kw * UNITS_PER_KW)]
            for kw in range(1, KW_TOP + 1)]


def bar_faces(hour):
    """Front (+y), left side (-x: the one this angle shows) and top, each ending at the bar's bound height."""
    x0, x1 = slot_centre(hour) - BAR / 2, slot_centre(hour) + BAR / 2
    y0, y1 = -BAR / 2, BAR / 2
    top = calc(f"kw{hour} * {UNITS_PER_KW}")
    return [
        face([[x0, y1, 0], [x1, y1, 0], [x1, y1, top], [x0, y1, top]], (0, 1, 0), selected(hour), f"front{hour}"),
        face([[x0, y0, 0], [x0, y1, 0], [x0, y1, top], [x0, y0, top]], (-1, 0, 0), selected(hour), f"side{hour}"),
        face([[x0, y0, top], [x1, y0, top], [x1, y1, top], [x0, y1, top]], (0, 0, 1), selected(hour), f"cap{hour}"),
    ]


def scene():
    """The camera group: walls and floor tiles, then the gridlines (polylines draw in document order), then the bars."""
    back, side = wall_corners()
    plate = [face([list(corner) for corner in back], (0, 1, 0), style=WALL_BACK), face([list(corner) for corner in side], (-1, 0, 0), style=WALL_SIDE)]
    tiles = [face([list(corner) for corner in floor_corners(*slot_edges(hour))], (0, 0, 1), tile_paint(hour), f"slot{hour}") for hour in range(HOURS)]
    grid = [{"type": "polyline", "class": "grid", "points": [list(corner) for corner in line]} for line in grid_points()]
    bars = [item for hour in range(HOURS) for item in bar_faces(hour)]
    camera = {"angle": ANGLE, "pitch": PITCH, "scale": [number(SCALE[0]), number(SCALE[1])], "at": [number(ORIGIN[0]), number(ORIGIN[1])],
              "light": LIGHT, "levels": LEVELS}
    return {"type": "shapes", "id": "chart", "width": "100%", "height": "100%", "camera": camera, "children": plate + tiles + grid + bars}


def axis_labels():
    """The kW numbers beside the back wall and every sixth hour under the floor's front edge."""
    labels = []
    for kw in range(KW_TOP + 1):
        x, y = on_group(LEFT, -FLOOR_HALF_DEPTH, kw * UNITS_PER_KW)
        labels.append({"type": "label", "class": "axis", "text": str(kw), "at": [number(x - 3), number(y)]})
    for hour in range(0, HOURS, 6):
        x, y = on_group(slot_centre(hour), FLOOR_HALF_DEPTH, 0)
        labels.append({"type": "label", "class": "axis", "text": f"{hour:02d}", "at": [number(x), number(y + 5)]})
    return labels


def tags():
    """The selected hour and its value above the bar's top: a pair of labels per hour, shown while `sel` is that hour."""
    labels = []
    for hour in range(HOURS):
        x, y = on_group(slot_centre(hour), 0, 0)
        hidden = calc(f"sel != {hour}")
        labels.append({"type": "label", "class": "tag", "text": {"$": f"kw{hour}", "min": 0, "max": 9.9, "step": 0.1}, "hidden": hidden,
                       "at": {"x": number(x), "y": calc(f"{number(y - 6.5)} - kw{hour} * {number(RISE)}")}})
        labels.append({"type": "label", "class": "axis", "text": f"{hour:02d}:00", "hidden": hidden,
                       "at": {"x": number(x), "y": calc(f"{number(y - 12.5)} - kw{hour} * {number(RISE)}")}})
    return labels


def targets():
    """One transparent box per hour over its own part of the chart: it takes a press where that hour's tile or bar shows."""
    boxes = []
    for hour in range(HOURS):
        corners = [on_group(x, y, z) for x in slot_edges(hour) for y in (-FLOOR_HALF_DEPTH, FLOOR_HALF_DEPTH) for z in (0, WALL_TOP)]
        left, right = min(corner[0] for corner in corners), max(corner[0] for corner in corners)
        top, bottom = min(corner[1] for corner in corners), max(corner[1] for corner in corners)
        boxes.append({"type": "box", "id": f"pick{hour}", "class": "pick", "at": [number((left + right) / 2), number((top + bottom) / 2)],
                      "width": f"{math.ceil(right - left)}%", "height": f"{math.ceil(bottom - top)}%",   # whole %: a bound fraction is refused
                      "hit-items": [f"slot{hour}", f"front{hour}", f"side{hour}", f"cap{hour}"], "on": {"tap": {"set": {"sel": hour}}}})
    return boxes


# ---------------------------------------------------------------- the same chart from one fixed view, no camera
def flat_polygon(corners, paint=None, style=None):
    node = {"type": "polygon", "points": [[number(percent) for percent in on_group(*corner)] for corner in corners]}
    for key, value in (("class", paint), ("style", style)):
        if value:
            node[key] = value
    return node


def repeated_bars(base, binding):
    """RUN_BARS bars as one repeat: instance `bar` stands in hour `base - bar`, so a later instance, nearer, paints over an earlier one."""
    def corner(x_offset, y, raised):
        right, down = unit_projection(slot_centre(base) + x_offset, y, 0)
        lift = f" - v * {number(RISE)}" if raised else ""
        return [calc(f"{number(ORIGIN[0] + right * SCALE[0])} - bar * {number(SLOT * COSINE * SCALE[0])}"),
                calc(f"{number(ORIGIN[1] + down * SCALE[1])} + bar * {number(SLOT * SINE * PITCH_SINE * SCALE[1])}{lift}")]
    half = BAR / 2
    shapes = {"front": [(-half, half, 0), (half, half, 0), (half, half, 1), (-half, half, 1)],
              "side": [(-half, -half, 0), (-half, half, 0), (-half, half, 1), (-half, -half, 1)],
              "top": [(-half, -half, 1), (half, -half, 1), (half, half, 1), (-half, half, 1)]}

    def paint(role):
        return pick(calc(f"sel == {base} - bar"), f"hot_{role}", f"bar_{role}")

    return {"type": "repeat", "count": RUN_BARS, "as": "bar", "binding": {"v": {"$": binding}}, "children": [
        {"type": "polygon", "class": paint(role), "points": [corner(x, y, raised) for x, y, raised in corners]} for role, corners in shapes.items()]}


def repeated_tags(base, binding):
    """The value label of tags() for RUN_BARS hours as a repeat, placed along the slots by `bar`."""
    x, y = on_group(slot_centre(base), 0, 0)
    return {"type": "repeat", "count": RUN_BARS, "as": "bar", "binding": {"v": {"$": binding}}, "children": [
        {"type": "label", "class": "tag", "text": {"$": "v", "min": 0, "max": 9.9, "step": 0.1}, "hidden": calc(f"sel != {base} - bar"),
         "at": {"x": calc(f"{number(x)} - bar * {number(SLOT * COSINE * SCALE[0])}"),
                "y": calc(f"{number(y - 6.5)} - bar * {number(-SLOT * SINE * PITCH_SINE * SCALE[1])} - v * {number(RISE)}")}}]}


def repeat_scene():
    back, side = wall_corners()
    plate = [flat_polygon(back, style=WALL_BACK), flat_polygon(side, style=WALL_SIDE)]
    tiles = [flat_polygon(floor_corners(*slot_edges(hour)), tile_paint(hour)) for hour in range(HOURS)]
    grid = [{"type": "line", "class": "grid", "points": [[number(percent) for percent in on_group(*corner)] for corner in line]} for line in grid_points()]
    runs = [(HOURS - 1, "kw_evening"), (HOURS // 2 - 1, "kw_morning")]
    return {"type": "shapes", "width": "100%", "height": "100%",
            "children": plate + tiles + grid + [repeated_bars(*run) for run in runs] + axis_labels() + [repeated_tags(*run) for run in runs]}


# ---------------------------------------------------------------- the page
def ramp(name, colours):
    return {f"{name}{step}": {"fill-color": colour} for step, colour in enumerate(colours)}   # hex: a ramp is art, and takes no theme token yet


def page(chart_children, classes):
    header = {"type": "row", "gap": "1mm", "align": "end", "justify": "start", "when": {"round": {"justify": "center", "padding": "3mm"}}, "children": [
        {"type": "label", "style": {"font": "title", "color": "fg"}, "text": {"$": "total", "min": 0, "max": 99.9, "step": 0.1}},
        {"type": "label", "style": {"font": "label", "color": "muted"}, "text": "kWh today"}]}
    chart = {"type": "box", "width": "fill", "height": "fill", "grow": 7, "children": chart_children}
    side_spacer = {"type": "spacer", "when": {"round": {"hidden": True}}}   # a wide board keeps the chart at the aspect it is fitted for
    return {"lumilang": 1, "id": "slanted_chart", "classes": {
        "tile_day": {"fill-color": "surface-3"}, "tile_night": {"fill-color": "surface-1"}, "tile_hot": {"fill-color": "outline"},
        "grid": {"stroke-color": "outline", "stroke-width": 1},
        "axis": {"font": "caption", "color": "muted"}, "tag": {"font": "label", "color": "fg"},
        **classes},
        "root": {"type": "col", "width": "fill", "height": "fill", "gap": "1mm", "align": "center",
                 "style": {"background-color": "bg", "padding": "2mm"}, "when": {"round": {"padding": "1.5mm"}}, "children": [
                     header, {"type": "row", "width": "fill", "height": "fill", "grow": 1, "gap": 0, "children": [side_spacer, chart, side_spacer]}]}}


def build_doc():
    labels = {"type": "shapes", "width": "100%", "height": "100%", "children": axis_labels() + tags()}
    pick_look = {"pick": {"background-opacity": 0, "while": [{"state": "pressed", "background-opacity": 0}]}}   # lumilangcheck asks for a pressed look
    return page([scene(), labels, *targets()],
                {**ramp("bar", ["#12394d", "#1b5a78", "#2a7fa3", "#4fa8c9", "#8fd3ea"]), **ramp("hot", ["#6b3a0a", "#a8590f", "#e07b14", "#ffa73d", "#ffd08a"]), **pick_look})


def build_repeat_doc():
    flat = {"bar_front": {"fill-color": "#1b5a78"}, "bar_side": {"fill-color": "#4fa8c9"}, "bar_top": {"fill-color": "#8fd3ea"},
            "hot_front": {"fill-color": "#a8590f"}, "hot_side": {"fill-color": "#ffa73d"}, "hot_top": {"fill-color": "#ffd08a"}}
    return page([repeat_scene()], flat)


WEEKDAY = [0.3, 0.3, 0.3, 0.3, 0.4, 0.7, 1.3, 1.9, 1.7, 1.1, 0.9, 0.9, 1.2, 1.0, 0.8, 0.9, 1.3, 2.1, 3.4, 3.7, 3.0, 2.2, 1.0, 0.5]
WEEKEND = [0.4, 0.3, 0.3, 0.3, 0.3, 0.3, 0.4, 0.6, 0.9, 1.4, 2.0, 2.6, 3.1, 2.4, 1.6, 1.2, 1.5, 2.2, 2.9, 2.5, 1.8, 1.3, 0.8, 0.5]


def state_of(usage, selected_hour):
    """The camera document reads kw0..kw23; the repeat document the two arrays, hours 23 to 12 and 11 to 0 (the order it paints in)."""
    return {**{f"kw{hour}": value for hour, value in enumerate(usage)}, "kw_evening": usage[:11:-1], "kw_morning": usage[11::-1],
            "total": round(sum(usage), 1), "sel": selected_hour}


if __name__ == "__main__":
    extra = {"slanted_chart-none.state.json": state_of(WEEKDAY, -1), "slanted_chart-weekend.state.json": state_of(WEEKEND, 12)}
    sys.exit(main(__file__, build_doc, state_of(WEEKDAY, 19), extra=extra, docs={"repeat": build_repeat_doc}))
