"""Backdrops and surfaces a scene lays under its controls, one function per recipe. @req UI-131

A recipe returns a `Recipe`: the wall (one box marked `cache`, so a board with PSRAM draws it once), the classes and
the components it needs. Colours are theme tokens, never hex, so one document serves dark, light and e-paper themes.
Geometry is percent of the box: rings and dots turn into ellipses on a wide panel, so lay them under a round or
square one. `document()` puts a wall under a foreground; `lumilang/BACKDROPS.md` says what each costs.
"""
import base64
import math
import struct
from collections import namedtuple

Recipe = namedtuple("Recipe", "wall classes components", defaults=({}, {}))

CIRCLE = "60mm"   # a radius past half any panel: the box is a circle
HASH = "wrap(sin(({n}) * 78.233) * 43758.5453, 1)"   # a fixed 0..1 value per index: deterministic, no state


def round_to(value, places=2):
    return round(value, places) if isinstance(value, (int, float)) else value


def percent(value):
    """A whole percent as a string; a fraction through an expression, as the schema takes no fraction there."""
    if isinstance(value, (str, dict)):
        return value
    return f"{int(round(value))}%" if abs(value - round(value)) < 1e-6 else {"expr": f"{round_to(value)} * 1%"}


def ramp(top, bottom, direction="to_bottom"):
    return {"background_color": top, "gradient_to": bottom, "gradient_direction": direction}


def shape_box(centre_x, centre_y, width, height, style=None, **more):
    """A box in a `shapes` group, or a placed box, by centre and size in percent; an expression stays one."""
    at = {"x": round_to(centre_x), "y": round_to(centre_y)} if isinstance(centre_x, dict) or isinstance(centre_y, dict) \
        else [round_to(centre_x), round_to(centre_y)]
    node = {"type": "box", "at": at, "width": percent(width), "height": percent(height)}
    if style:
        node["style"] = style
    node.update(more)
    return node


def repeat(count, children, name=None):
    node = {"type": "repeat", "count": count, "children": children}
    if name:
        node["as"] = name
    return node


def group(children, **more):
    return {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": children, **more}


def wall(children, top="bg", bottom=None, direction="to_bottom"):
    """The one cached container of a backdrop: static things only, drawn once into a copy where PSRAM allows."""
    style = ramp(top, bottom, direction) if bottom else {"background_color": top}
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
            "style": style, "children": children}


# ---------------------------------------------------------------- images ----------------------------------------

def image_header(color_format, width, height, stride):
    return struct.pack("<BBHHHHH", 0x19, color_format, 0, width, height, stride, 0)


def glow_mask(size=64, radius=0.22, blur=0.07):
    """A disc blurred offline as an A8 mask (erfc profile): the panel stretches it and never blurs anything."""
    inner, sigma = radius * size, blur * size
    pixels = bytearray()
    for row in range(size):
        for column in range(size):
            distance = math.hypot(column + 0.5 - size / 2, row + 0.5 - size / 2)
            pixels.append(round(255 * 0.5 * math.erfc((distance - inner) / (sigma * math.sqrt(2)))))
    return base64.b64encode(image_header(0x0E, size, size, size) + bytes(pixels)).decode()


# ---------------------------------------------------------------- foreground -------------------------------------

def reading_card(centre_x, centre_y, width, height, caption, key, opacity=85, frosted=False):
    """Text on a translucent `surface_1` card: the reading stays legible over any backdrop (contrast is the card's)."""
    style = {**ramp("surface_1", "bg"), "background_opacity": opacity, "border_width": 1, "border_color": "outline",
             "border_radius": "3mm"}
    shapes = []
    if frosted:   # a 1 px top highlight and a diagonal specular streak
        highlight = shape_box(50, 3, 88, 0, {"background_color": "fg", "opacity": 35})
        highlight["height"] = 1   # pixels: a percent of the card is a fraction of one
        shapes = [group([highlight,
                         {"type": "polygon", "points": [[14, 0], [34, 0], [20, 100], [0, 100]],
                          "style": {"fill_color": "fg", "opacity": 7}}])]
    return shape_box(centre_x, centre_y, width, height, style, padding=0, children=[
        *shapes,
        {"type": "label", "text": caption, "at": [50, 34], "style": {"color": "muted"}},
        {"type": "label", "text": {"$": key}, "at": [50, 68], "style": {"color": "fg"}}])


def document(name, recipe, *foreground):
    """A page: the recipe's wall, then what sits on it. A blank page is a recipe whose wall is empty."""
    root = {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0},
            "children": [*([recipe.wall] if recipe.wall else []), *foreground]}
    doc = {"lumilang": 1, "id": f"backdrop_{name}", "root": root}
    if recipe.classes:
        doc["classes"] = dict(recipe.classes)
    if recipe.components:
        doc["components"] = dict(recipe.components)
    return doc


# ---------------------------------------------------------------- recipes ----------------------------------------

def blank():
    """No backdrop: the page colour. The cheapest and often the right one; text needs nothing under it."""
    return Recipe(None)


def glass_wall(tints=("accent", "shade", "water")):
    """The Glass look: three tinted, pre-blurred discs stretched over a ramp, drawn once; no blur runs on the panel."""
    components = {"glow": {"params": {"tint": "accent", "level": 100}, "root": {
        "type": "image", "src": {"data": glow_mask()}, "alt": "glow", "tint": {"param": "tint"}, "fit": "fill",
        "style": {"opacity": {"param": "level"}}}}}
    places = ((18, 20, 95), (85, 35, 85), (45, 95, 100))   # centre x, y and diameter in percent of the wall
    glows = [{"type": "glow", "id": f"glow_{index}", "tint": tint, "level": 100, "at": [x, y],
              "width": percent(size), "height": percent(size)} for index, (tint, (x, y, size)) in enumerate(zip(tints, places))]
    return Recipe(wall(glows, "accent_container", "bg"), {}, components)


def guilloche(rings=((56, 16, 22, 0), (34, 30, 16, 0), (56, 16, 22, 11.25))):  # namecheck: ok engraving technique, no English word
    """An engine-turned rosette: rings of 16 hairline circles whose centres orbit the middle, as (diameter, orbit, opacity, phase)."""
    def orbit(diameter, radius, opacity, phase):
        def centre(wave):
            return {"expr": f"50 + {radius} * {wave}(k * 22.5 + {phase:g})"}
        return repeat(16, [shape_box(centre("cos"), centre("sin"), diameter, diameter,
                                     {"border_color": "on_accent_container", "border_width": 1, "border_radius": CIRCLE,
                                      "background_opacity": 0, "opacity": opacity})], "k")
    return Recipe(wall([group([orbit(*one) for one in rings])], "accent_container", "bg"))


def cotes(count=32):  # namecheck: ok engraving technique, no English word
    """Concentric ripples (cotes circulaires): rings alternating light and dark at a few percent; `count` is a multiple of 16."""
    size = {"expr": f"(100 - (k * 16 + i) * {96 / count:g}) * 1%"}
    one = shape_box(50, 50, size, size, {"border_width": "0.35mm", "border_radius": CIRCLE, "background_opacity": 0},
                    **{"class": [{"expr": "i % 2", "then": "light", "else": "dark"}]})
    classes = {"light": {"border_color": "fg", "opacity": 7}, "dark": {"border_color": "bg", "opacity": 9}}
    return Recipe(wall([group([repeat(count // 16, [repeat(16, [one])], "k")])], "surface_3", "surface_1"), classes)


def dot_grid(kind="perforation", cells=16):
    """A grid of `cells` x `cells` templated boxes: a speaker grille, a checker or a halftone screen."""
    column = f"(i + 0.5 + (row % 2) * 0.5) * 100 / {cells}" if kind != "checker" else f"(i + 0.5) * 100 / {cells}"
    line = f"(row + 0.5) * 100 / {cells}"
    if kind == "perforation":
        dot = shape_box({"expr": column}, {"expr": line}, 3.6, 3.6,
                        {"background_color": "bg", "border_radius": CIRCLE, "border_width": 1, "border_color": "outline"})
        top, bottom = "surface_3", "surface_2"
    elif kind == "checker":
        dot = shape_box({"expr": column}, {"expr": line}, 100 / cells, 100 / cells,
                        {"background_color": "surface_3"}, hidden={"expr": "(row + i) % 2"})
        top, bottom = "surface_1", None
    elif kind == "halftone":   # dot size steps down the rows: a grey made of ink
        size = {"expr": f"(1 + ({cells - 1} - row) * 0.3) * 1%"}
        dot = shape_box({"expr": column}, {"expr": line}, size, size, {"background_color": "fg", "border_radius": CIRCLE})
        top, bottom = "bg", None
    else:
        raise ValueError(f"dot_grid kind {kind!r}: perforation, checker or halftone")
    return Recipe(wall([group([repeat(cells, [repeat(cells, [dot])], "row")])], top, bottom))


def vignette(steps=10, step_millimetres=0.9):  # namecheck: ok photographic term, no English word
    """A stepped darkening toward the rim: rings of growing border width in the page colour, each at 10 %."""
    rings = [shape_box(50, 50, 100, 100, {"border_color": "bg", "border_width": f"{round_to(step_millimetres * (step + 1))}mm",
                                          "border_radius": CIRCLE, "background_opacity": 0, "opacity": 10})
             for step in range(steps)]
    return Recipe(wall([group(rings)], "accent_container", "surface_1"))


def machined_bezel():
    """A watch bezel: two opposed steel ramps, a groove, a dial, and a 121-tick knurl on the `scale` ring."""
    def steel(size, top, bottom):
        return shape_box(50, 50, size, size, {**ramp(top, bottom), "border_radius": CIRCLE})
    edge_ticks = {"type": "scale", "width": "100%", "height": "100%", "at": [50, 50], "scale_mode": "round_inner",
                  "min": 0, "max": 120, "scale_ticks": 121, "scale_major_every": 1, "scale_labels": False,
                  "from": 270, "to": 270,
                  "style": {"scale_color": "bg", "scale_width": 1, "scale_tick_length": "0.6mm", "opacity": 55}}
    rings = [steel(100, "muted", "outline"), steel(92, "outline", "muted"),
             shape_box(50, 50, 88, 88, {"background_color": "bg", "border_radius": CIRCLE}),
             steel(87, "surface_2", "bg")]
    return Recipe(wall([group(rings), edge_ticks], "bg"))


def sunray(wedges=120, glow_steps=12):
    """A sunray dial: a stepped radial glow of translucent discs under hairline wedges from the centre.
    Each wedge is a polygon reading the repeat index, so it costs ~220 B of heap: PSRAM boards, round panels only."""
    rows, per_row = wedges // 15, 15
    wedge = {"type": "polygon", "class": [{"expr": f"{HASH.format(n='k * 15 + i')} < 0.5", "then": "light", "else": "dark"}],
             "points": [[50, 50], {"radius": 50, "angle": -0.75}, {"radius": 50, "angle": 0.75}],
             "rotate": {"expr": f"(k * 15 + i) * {360 / wedges:g}"}}
    discs = [shape_box(50, 50, 100 - step * 7, 100 - step * 7,
                       {"background_color": "accent_container", "border_radius": CIRCLE, "opacity": 14})
             for step in range(glow_steps)]
    classes = {"light": {"fill_color": "fg", "opacity": 9}, "dark": {"fill_color": "bg", "opacity": 12}}
    return Recipe(wall([group(discs), group([repeat(rows, [repeat(per_row, [wedge])], "k")])], "bg"), classes)


def hatch(lines=32):
    """Diagonal hatching in ink at 45 degrees (`lines` even), clipped to the box by min/max in the points: survives a 1-bit panel."""
    def stroke(first):
        pitch = 200 / lines
        at = f"({first} + k) * {pitch:g}"
        return {"type": "line", "width": "100%", "height": "100%", "style": {"stroke_color": "fg", "stroke_width": 1},
                "points": [[{"expr": f"max(0, {at} - 100)"}, {"expr": f"max(0, 100 - {at})"}],
                           [{"expr": f"min(100, {at})"}, {"expr": f"min(100, 200 - {at})"}]]}
    return Recipe(wall([group([repeat(lines // 2, [stroke(first)], "k") for first in (0, lines // 2)])], "bg"))
