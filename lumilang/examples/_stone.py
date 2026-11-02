"""Stone backdrops: parameterised recipes in which light and shadow play across a stone surface. @req UI-131

Every recipe is lit from one stated direction (`Light`), and every bevel, shadow and lit face it draws is computed from
that direction, so a block's lip, a pit's crescent and a cast shadow agree. Bulk placement is LumiLang's seeded `rand()`
inside a `repeat` of boxes (a seed gives the same stone on every panel, and the document stores no pixels); the few
irregular shapes (a face, a vein) are written out by the generator from the same seed, because a polygon whose points are
expressions costs ten times a box in heap. Colours are theme tokens only. `mode` says which end of the ladder the stone is
cut from, because no document can ask the theme whether it is dark: shade is `bg` on a dark theme and `fg` on a light one.
A recipe returns a `Recipe(wall, classes, over)`: `wall` is one cached box, `classes` what its shapes name, `over` the shapes that read
a state key and so move, which belong beside the cache and never in it (a change inside a cache repaints the whole cache).
"""
import math
import random
import re
from collections import namedtuple

Recipe = namedtuple("Recipe", "wall classes over", defaults=((),))   # `over`: what moves, a sibling of the cached wall, never inside it
Panel = namedtuple("Panel", "width_millimetres height_millimetres")   # the glass the document is made for: boxes are placed in percent, so a millimetre needs it

CIRCLE = "60mm"
DEFAULT_PANEL = Panel(74, 49)   # 480 x 320 at 150 dpi


class Light:
    """A light by its bearing on the glass and its height. `from_degrees` is where the light sits: 0 the right edge, 90 the
    bottom, 180 the left, 270 the top (clockwise from three o'clock, as `at` takes an angle). `height` is its elevation,
    10 (raking: long shadows) to 80 (overhead: short ones); a relief `r` mm high casts a shadow `r / tan(height)` long."""

    def __init__(self, from_degrees=225, height=30):
        self.from_degrees = from_degrees % 360
        self.height = height
        toward = math.radians(self.from_degrees)
        self.toward_x, self.toward_y = math.cos(toward), math.sin(toward)   # the unit vector pointing at the light, screen y down
        self.sun = math.sin(math.radians(height))

    def shadow(self, relief_millimetres):
        """The cast shadow's offset in millimetres, away from the light."""
        length = relief_millimetres / math.tan(math.radians(self.height))
        return -self.toward_x * length, -self.toward_y * length

    def brightness(self, normal):
        """How brightly a surface with this unit normal (x, y, z; z toward the viewer) takes the light, 0 to 1."""
        horizontal = math.cos(math.radians(self.height))
        return max(0.0, normal[0] * self.toward_x * horizontal + normal[1] * self.toward_y * horizontal + normal[2] * self.sun)


def tones(mode):
    """(shade, lit): the tokens that darken and lighten a stone cut for this theme mode."""
    return ("bg", "fg") if mode == "dark" else ("fg", "bg")


def ladder(mode):
    """The neutral tokens from the darkest to the lightest this mode draws: the tonal ladder reads the other way round on a
    light theme, so a stone picks its tones by rank, not by name."""
    return (["bg", "surface-1", "surface-2", "surface-3", "outline", "muted", "fg"] if mode == "dark"
            else ["fg", "muted", "outline", "surface-3", "surface-2", "bg", "surface-1"])


def number(value):
    if isinstance(value, str):
        return value
    text = f"{value:.2f}".rstrip("0").rstrip(".")
    return text if text not in ("", "-0") else "0"


def group(children, **more):
    return {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": [child for child in children if child], **more}


def repeat(count, children, name="k"):
    return {"type": "repeat", "count": count, "as": name, "children": children}


def expression(text):
    return {"expr": text}


def wall(children, ground):
    """The cached box a backdrop is drawn into once: `ground` is the stone's own fill (kernel keys), `children` what lies on it."""
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
            **({"style": ground} if ground else {}), "children": children}


def pool(at, size, centre, ground, grain=0, seed=7):
    """A pool of light on a flat ground: a disc whose dithered radial ramp runs from `centre` to the ground's own token, so it
    has no rim and no band. (`fill-glow` fades its alpha in a few coarse steps and shows rings below about 30 %.)"""
    style = {"background-color": centre, "gradient-to": ground, "gradient-shape": "radial", "fill-dither": True,
             "border-radius": CIRCLE}
    if grain:
        style.update(**{"fill-grain": grain}, **{"fill-seed": seed})
    return {"type": "box", "at": [round(at[0], 1), round(at[1], 1)], "width": size, "height": size, "padding": 0, "style": style, "_pool": True}


def percent_of(panel):
    """(x, y): millimetres to percent of the group on this panel, for the nudges `at` cannot take in millimetres."""
    return (lambda millimetres: millimetres / panel.width_millimetres * 100, lambda millimetres: millimetres / panel.height_millimetres * 100)


def clip_to_box(polygon):
    """A polygon (list of (x, y) percents) clipped to the 0-100 box: a literal point may not leave it."""
    def keep(points, inside, cross):
        out = []
        for index, current in enumerate(points):
            previous = points[index - 1]
            if inside(current):
                if not inside(previous):
                    out.append(cross(previous, current))
                out.append(current)
            elif inside(previous):
                out.append(cross(previous, current))
        return out

    def at_x(edge):
        return lambda from_point, to_point: (edge, from_point[1] + (to_point[1] - from_point[1]) * (edge - from_point[0]) / (to_point[0] - from_point[0]))

    def at_y(edge):
        return lambda from_point, to_point: (from_point[0] + (to_point[0] - from_point[0]) * (edge - from_point[1]) / (to_point[1] - from_point[1]), edge)
    for inside, cross in ((lambda spot: spot[0] >= 0, at_x(0)), (lambda spot: spot[0] <= 100, at_x(100)),
                          (lambda spot: spot[1] >= 0, at_y(0)), (lambda spot: spot[1] <= 100, at_y(100))):
        polygon = keep(polygon, inside, cross) if polygon else polygon
    return [[round(x, 1), round(y, 1)] for x, y in polygon]


def polygon(points, name):
    """A polygon clipped to the box, or None when nothing of it is left inside."""
    clipped = clip_to_box(points)
    return {"type": "polygon", "class": name, "width": "100%", "height": "100%", "points": clipped} if len(clipped) >= 3 else None


def stroke(points, name):
    return {"type": "line", "class": name, "width": "100%", "height": "100%",
            "points": [[round(min(100, max(0, x)), 1), round(min(100, max(0, y)), 1)] for x, y in points]}


def size_of(value):
    """A size: a literal such as `0.6mm` stays one, any other string is an expression."""
    return expression(value) if isinstance(value, str) and not re.fullmatch(r"[0-9.]+(mm|%)?", value) else value


def strip(centre_x, centre_y, width, height, name, **more):
    """A box of the shapes group by centre (percent expressions) and size (millimetres or percent expressions)."""
    return {"type": "box", "class": name, "at": {"x": expression(centre_x) if isinstance(centre_x, str) else centre_x,
                                               "y": expression(centre_y) if isinstance(centre_y, str) else centre_y},
            "width": size_of(width), "height": size_of(height), **more}


def class_names(reference):
    """Every class name a `class` value can pick: a name, a list, or a condition's branches."""
    if isinstance(reference, str):
        return {reference}
    if isinstance(reference, list):
        return set().union(*(class_names(part) for part in reference)) if reference else set()
    if isinstance(reference, dict):
        return class_names(reference.get("then", [])) | class_names(reference.get("else", []))
    return set()


def inked(recipe, ground):
    """The e-paper twin of a recipe. A 1-bit panel has two inks and blends are thresholds, so a translucent shadow is either a solid
    mark or nothing: each class names the opacity it keeps there in `_ink` (100 a solid ink mark; absent, the class is dropped), and
    the shapes that named only dropped classes go with them. `ground` is the paper and its speckle. What is left is a line drawing."""
    kept = ink_classes(recipe.classes)

    def restrict(reference):
        if isinstance(reference, str):
            return reference if reference in kept else "none"
        if isinstance(reference, dict) and "expr" in reference:
            return {**reference, "then": restrict(reference["then"]), "else": restrict(reference["else"])}
        return reference

    def keep(node):
        if node.pop("_pool", False):
            return False   # a pool of light is a ramp between two papers on a panel with one
        if node.get("type") in ("repeat", "shapes"):
            node["children"] = [child for child in node["children"] if keep(child)]
            return bool(node["children"])
        if "class" in node:
            if not class_names(node["class"]) & set(kept):
                return False
            node["class"] = restrict(node["class"])
        return True

    node = recipe.wall
    node["children"] = [child for child in node["children"] if keep(child)]
    node["style"] = ground
    node.pop("class", None)
    over = [child for child in recipe.over if keep(child)]
    if "none" in set(_used(node)) | set(_used(over)):
        kept["none"] = {"opacity": 0}
    return Recipe(node, kept, over)


def _used(node):
    if isinstance(node, dict):
        for key, value in node.items():
            if key == "class":
                yield from class_names(value)
            else:
                yield from _used(value)
    elif isinstance(node, list):
        for item in node:
            yield from _used(item)


def finish(recipe, ink, ground):
    """The colour recipe as it is, or its e-paper twin on `ground` (paper and speckle) when `ink`."""
    if ink:
        return inked(recipe, ground)
    for child in recipe.wall["children"]:
        child.pop("_pool", None)
    return Recipe(recipe.wall, plain(recipe.classes), recipe.over)


def ink_classes(classes):
    """Only the classes that name an ink level in `_ink`, solid or at that opacity: what a two-ink panel can draw."""
    kept = {}
    for name, body in classes.items():
        level = body.get("_ink", 0)
        if level:
            kept[name] = {key: value for key, value in body.items() if key not in ("_ink", "opacity")}
            if level < 100:
                kept[name]["opacity"] = level
    return kept


def plain(classes):
    """The classes without the `_ink` notes, for a colour document."""
    return {name: {key: value for key, value in body.items() if key != "_ink"} for name, body in classes.items()}


# ---------------------------------------------------------------- courses of blocks: the shared bond -------------

class Courses:
    """The expressions of a masonry bond: `rows` courses of about `blocks` blocks, each a flat run of `k` in one `repeat`. A block's
    edges are rand() of `k` and the course, so the next block's left edge is the same expression one step on and two blocks
    never overlap or leave a gap. One course more than the wall holds, and one block more than a course, so the half-block
    stagger and the wander reach every edge of the wall."""

    def __init__(self, rows, blocks, seed, irregular):
        self.count = blocks + 1
        self.total = rows * self.count + self.count
        width, height = 100 / blocks, 100 / rows
        column, course = f"wrap(k,{self.count})", f"floor(k/{self.count})"
        offset = f"(wrap({course},2)*0.5-0.5)"
        wide, tall = number(irregular), number(irregular * 0.5)
        self.left = lambda step: f"({column}+{step}+{offset}+(rand((k+{step + 5})*37+{seed})-0.5)*{wide})*{number(width)}"
        self.top = lambda step: f"({course}+{step}-0.5+(rand(({course}+{step})*53+{seed})-0.5)*{tall})*{number(height)}"
        self.centre_x = f"({column}+0.5+{offset}+(rand((k+5)*37+{seed})+rand((k+6)*37+{seed})-1)*{number(irregular / 2)})*{number(width)}"
        self.centre_y = f"({course}+(rand({course}*53+{seed})+rand(({course}+1)*53+{seed})-1)*{number(irregular * 0.25)})*{number(height)}"
        self.width = f"{number(width)}*(1+{number(irregular)}*(rand((k+6)*37+{seed})-rand((k+5)*37+{seed})))*1%"
        self.height = f"{number(height)}*(1+{number(irregular * 0.5)}*(rand(({course}+1)*53+{seed})-rand({course}*53+{seed})))*1%"

    def tinted(self, name):
        return strip(self.centre_x, self.centre_y, self.width, self.height, name)

    def joints(self, joint_millimetres, name="joint"):
        """The dark joint along each block's bottom and right edge: two strips centred on the edge, so each joint is one strip wide."""
        thickness = f"{number(joint_millimetres)}mm"
        return [strip(self.centre_x, self.top(1), self.width, thickness, name), strip(self.left(1), self.centre_y, thickness, self.height, name)]


def dimple_field(count, seed, light, panel, tone_classes=("pit_lit", "pit_dark"), toward=None):
    """Seeded dents: a lit disc, and over it a darker one nudged toward the light, which leaves a lit lip on the far side. `toward`
    is (x, y) expressions in place of the light's own unit vector, for a light that comes from a state value."""
    radius = f"(0.5+1.1*rand(k*71+{seed}))"
    spot_x, spot_y = f"3+94*rand(k*59+{seed})", f"3+94*rand(k*65+{seed})"
    lean_x, lean_y = toward if toward else (number(light.toward_x), number(light.toward_y))
    return repeat(count, [
        {"type": "box", "class": tone_classes[0], "at": {"x": expression(spot_x), "y": expression(spot_y)}, "width": expression(f"{radius}*2mm"), "height": expression(f"{radius}*2mm")},
        {"type": "box", "class": tone_classes[1],
         "at": {"x": expression(f"{spot_x}+{radius}*{lean_x}*{number(0.4 * 100 / panel.width_millimetres)}"), "y": expression(f"{spot_y}+{radius}*{lean_y}*{number(0.4 * 100 / panel.height_millimetres)}")},
         "width": expression(f"{radius}*1.6mm"), "height": expression(f"{radius}*1.6mm")}])


def voronoi_cells(chance, columns, rows, scatter, gap):
    """`columns * rows` cells of a scattered grid in percent of a 100 x 100 box, each the box cut by the bisector with every other seed
    and then pulled `gap` percent in from each bisector, so neighbours leave a gap and no two touch."""
    seeds = [((column + 0.5 + (chance.random() - 0.5) * scatter) * 100 / columns, (row + 0.5 + (chance.random() - 0.5) * scatter) * 100 / rows)
             for row in range(rows) for column in range(columns)]

    def cut(polygon, normal, offset):   # keep the side where normal . p <= offset
        out = []
        for index, current in enumerate(polygon):
            previous = polygon[index - 1]
            inside_now = normal[0] * current[0] + normal[1] * current[1] <= offset
            inside_before = normal[0] * previous[0] + normal[1] * previous[1] <= offset
            if inside_now != inside_before:
                span = (normal[0] * (current[0] - previous[0]) + normal[1] * (current[1] - previous[1])) or 1e-9
                share = (offset - normal[0] * previous[0] - normal[1] * previous[1]) / span
                out.append((previous[0] + (current[0] - previous[0]) * share, previous[1] + (current[1] - previous[1]) * share))
            if inside_now:
                out.append(current)
        return out
    cells = []
    for index, centre in enumerate(seeds):
        polygon = [(-20, -20), (120, -20), (120, 120), (-20, 120)]
        for other_index, other in enumerate(seeds):
            if other_index == index:
                continue
            normal = (other[0] - centre[0], other[1] - centre[1])
            length = math.hypot(*normal)
            normal = (normal[0] / length, normal[1] / length)
            middle = ((centre[0] + other[0]) / 2, (centre[1] + other[1]) / 2)
            polygon = cut(polygon, normal, normal[0] * middle[0] + normal[1] * middle[1] - gap / 2)
        cells.append((centre, polygon))
    return cells


def lit_edges(outline, light, panel):
    """A bevel stroke along each edge of a clockwise slab outline that faces `light`, none along the edge of the glass."""
    drawn = []
    for index in range(len(outline)):
        from_point, to_point = outline[index], outline[(index + 1) % len(outline)]
        run = (to_point[0] - from_point[0], to_point[1] - from_point[1])
        facing = (run[1] * panel.height_millimetres * -1 * light.toward_x + run[0] * panel.width_millimetres * light.toward_y)   # the outward normal against the light
        if facing > 0.35 * math.hypot(run[0] * panel.width_millimetres, run[1] * panel.height_millimetres) and -1 < min(from_point[0], to_point[0]) and max(from_point[0], to_point[0]) < 101:
            drawn.append(stroke([from_point, to_point], "bevel"))
    return drawn


def cleft_line(chance, outline, centre, turn, light, panel):
    """One faint dark line across a slab along the cleave direction `turn` (radians), with a lit twin on the light's side."""
    offset = chance.uniform(-0.8, 0.8)
    span = max(max(abs(x - centre[0]) for x, y in outline), max(abs(y - centre[1]) for x, y in outline))
    middle_x, middle_y = centre[0] - math.sin(turn) * offset * span, centre[1] + math.cos(turn) * offset * span
    chord = clip_chord(outline, (middle_x, middle_y), (math.cos(turn), math.sin(turn)))
    if not chord:
        return []
    return [stroke(chord, "cleft_dark"),
            stroke([(x - light.toward_x * 0.3 / panel.width_millimetres * 100, y - light.toward_y * 0.3 / panel.height_millimetres * 100) for x, y in chord], "cleft_lit")]


def slate(light=None, panel=DEFAULT_PANEL, seed=11, mode="dark", columns=6, rows=4, relief_millimetres=1.8, gap_millimetres=0.9, tilt=0.12, cleft_lines=1,
          rung=2, cleave=-20, ink=False):
    """Cleft slate flagstones. Each slab is one plane that leans by its own seeded tilt: its tone is that plane's Lambert light under
    `light` (a slab leaning toward the light is pale, one leaning away dark), so the tones of neighbours agree with one light and
    not with a palette. The edges that face the light carry a lit bevel, and each slab casts a shadow `relief_millimetres / tan(height)`
    long into the gap and over any lower neighbour: slabs are drawn from the lowest up, each one's shadow just before it. A cleft
    face is faint fine lines parallel to `cleave` (degrees on the glass), each with a lit twin on the light's side, and
    `ink` is the e-paper twin: the lowest slabs and every shadow solid ink, the
    cleft lines the darker of the pair."""
    light = light or Light(315, 35)
    shade, lit = tones(mode)
    ranks = ladder(mode)
    chance = random.Random(seed)
    cells = voronoi_cells(chance, columns, rows, 0.8, gap_millimetres / panel.width_millimetres * 100)
    shadow_x, shadow_y = light.shadow(relief_millimetres)
    shift = (shadow_x / panel.width_millimetres * 100, shadow_y / panel.height_millimetres * 100)
    flat = light.brightness((0, 0, 1))
    slabs = []
    for centre, outline in cells:
        slabs.append((chance.random(), outline, centre, (chance.gauss(0, tilt), chance.gauss(0, tilt))))
    drawn = []
    turn = math.radians(cleave)
    for _, outline, centre, lean in sorted(slabs, key=lambda slab: slab[0]):   # the lowest first, so a higher slab's shadow lands on it
        length = math.sqrt(lean[0] ** 2 + lean[1] ** 2 + 1)
        brightness = light.brightness((-lean[0] / length, -lean[1] / length, 1 / length)) - flat   # a slab leaning toward the light is lit
        drawn += [polygon([(x + shift[0], y + shift[1]) for x, y in outline], "flag_shadow")]
        drawn += [polygon(outline, f"flag_{max(0, min(4, int(round(2 + brightness * 7))))}")]
        drawn += lit_edges(outline, light, panel)
        for _ in range(cleft_lines):   # cleft lines through the slab, clipped to it by sampling its chord
            drawn += cleft_line(chance, outline, centre, turn, light, panel)
    drawn = [shape for shape in drawn if shape]
    classes = {"flag_0": {"fill-color": ranks[rung], "opacity": 80, "_ink": 100}, "flag_1": {"fill-color": ranks[rung], "opacity": 92},
               "flag_2": {"fill-color": ranks[rung + 1], "opacity": 80}, "flag_3": {"fill-color": ranks[rung + 1], "opacity": 92},
               "flag_4": {"fill-color": ranks[rung + 2], "opacity": 84}}
    classes.update({
        "flag_shadow": {"fill-color": shade, "opacity": 40, "_ink": 100},
        "bevel": {"stroke-color": lit, "stroke-width": "0.25mm", "opacity": 22},
        "cleft_dark": {"stroke-color": shade, "stroke-width": "0.22mm", "opacity": 24, "_ink": 100},
        "cleft_lit": {"stroke-color": lit, "stroke-width": "0.22mm", "opacity": 12}})
    base = {"background-color": ranks[0], "fill-grain": 5, "fill-seed": seed}
    sheen = pool((50 + 30 * light.toward_x, 50 + 30 * light.toward_y), "100%", ranks[rung + 2], ranks[0], grain=3, seed=seed)
    return finish(Recipe(wall([sheen, group(drawn)], base), classes), ink,
                  {"background-color": "bg", "fill-grain": 3, "fill-seed": seed})


def clip_chord(polygon, through, direction):
    """The chord of a convex polygon along `direction` through `through`: two points, or None."""
    hits = []
    for index in range(len(polygon)):
        from_point, to_point = polygon[index], polygon[(index + 1) % len(polygon)]
        edge = (to_point[0] - from_point[0], to_point[1] - from_point[1])
        turn_of_edge = direction[0] * edge[1] - direction[1] * edge[0]
        if abs(turn_of_edge) < 1e-9:
            continue
        diff = (from_point[0] - through[0], from_point[1] - through[1])
        along = (diff[0] * edge[1] - diff[1] * edge[0]) / turn_of_edge
        share = (diff[0] * direction[1] - diff[1] * direction[0]) / turn_of_edge
        if 0 <= share <= 1:
            hits.append(along)
    if len(hits) < 2:
        return None
    low, high = min(hits), max(hits)
    shrink = 0.06 * (high - low)
    return [(through[0] + direction[0] * (low + shrink), through[1] + direction[1] * (low + shrink)),
            (through[0] + direction[0] * (high - shrink), through[1] + direction[1] * (high - shrink))]


# ---------------------------------------------------------------- 3. terrazzo: chips in cement ---------------------

def terrazzo(light=None, panel=DEFAULT_PANEL, small=120, large=34, seed=5, mode="dark", rung=3, dividers=((33, "x"), (66, "x"), (50, "y")),
             gloss=True, palette=("fg", "muted", "bg", "heat"), ink=False):
    """Polished terrazzo: marble chips of two sizes and four tones set in cement, brass dividers, and the gloss of a window across
    it. Polished stone has no relief, so the light plays as reflection: a pale band square to `light`, and each divider a lit
    hairline on the light's side with a shade one on the other. The small chips are a seeded `repeat` of boxes, the large ones
    shards written out by the generator, each with its own vertices. `ink` is the e-paper twin: every chip that is not paper a solid
    ink mark. The cement is grain on a flat ground, which every panel draws."""
    light = light or Light(270, 70)
    shade, lit = tones(mode)
    ranks = ladder(mode)
    across, down = percent_of(panel)
    chance = random.Random(seed)
    pick = {"expr": f"rand(k*19+{seed})<0.34", "then": "chip_a", "else": {
        "expr": f"rand(k*19+{seed})<0.62", "then": "chip_b", "else": {"expr": f"rand(k*19+{seed})<0.86", "then": "chip_c", "else": "chip_d"}}}
    chips = repeat(small, [{"type": "box", "class": pick, "at": {"x": expression(f"1+98*rand(k*59+{seed})"), "y": expression(f"1+98*rand(k*65+{seed})")},
                            "width": expression(f"(0.8+1.5*rand(k*31+{seed}))*1mm"), "height": expression(f"(0.7+1.3*rand(k*37+{seed}))*1mm")}])
    fragments = []
    for _ in range(large):
        middle_x, middle_y, radius = chance.uniform(1, 99), chance.uniform(1, 99), chance.uniform(1.4, 3.4)
        sides, turn = chance.choice((5, 6, 7)), chance.uniform(0, 360)
        points = [(middle_x + radius * chance.uniform(0.5, 1.2) * math.cos(math.radians(turn + step * 360 / sides)) / panel.width_millimetres * 100,
                   middle_y + radius * chance.uniform(0.5, 1.2) * math.sin(math.radians(turn + step * 360 / sides)) / panel.height_millimetres * 100)
                  for step in range(sides)]
        fragments.append(polygon(points, chance.choice(("chip_a", "chip_a", "chip_b", "chip_c", "chip_d"))))
    away = (-light.toward_x * 0.35, -light.toward_y * 0.35)
    strips = []
    def divider(where, axis, shift_millimetres, name):   # a line the whole width or height of the box, `shift_millimetres` along the light's axis
        nudge = (across(shift_millimetres[0]), down(shift_millimetres[1]))
        if axis == "x":
            return stroke([(where + nudge[0], nudge[1]), (where + nudge[0], 100 + nudge[1])], name)
        return stroke([(nudge[0], where + nudge[1]), (100 + nudge[0], where + nudge[1])], name)
    for where, axis in dividers:
        strips += [divider(where, axis, (0, 0), "brass"), divider(where, axis, (away[0] * -1.6, away[1] * -1.6), "brass_lit"),
                   divider(where, axis, (away[0] * 1.6, away[1] * 1.6), "brass_shade")]
    classes = {
        "chip_a": {"background-color": palette[0], "fill-color": palette[0], "opacity": 62, "border-radius": "0.3mm", "_ink": 100},
        "chip_b": {"background-color": palette[1], "fill-color": palette[1], "opacity": 70, "border-radius": "0.3mm", "_ink": 100},
        "chip_c": {"background-color": palette[2], "fill-color": palette[2], "opacity": 60, "border-radius": "0.3mm"},
        "chip_d": {"background-color": palette[3], "fill-color": palette[3], "opacity": 55, "border-radius": "0.3mm", "_ink": 100},
        "brass": {"stroke-color": "light", "stroke-width": "0.7mm", "opacity": 75, "_ink": 100},
        "brass_lit": {"stroke-color": lit, "stroke-width": "0.2mm", "opacity": 35},
        "brass_shade": {"stroke-color": shade, "stroke-width": "0.3mm", "opacity": 45},
        "gloss_wide": {"fill-color": lit, "opacity": 5}, "gloss_edge": {"fill-color": lit, "opacity": 4},
    }
    glints = []
    if gloss:
        def band(offset, width, name):   # a strip whose axis is square to the light, `offset` percent toward it from the middle
            along = (-light.toward_y, light.toward_x)
            middle = (50 + offset * light.toward_x, 50 + offset * light.toward_y)
            corners = [(middle[0] + along_sign * 160 * along[0] + toward_sign * width / 2 * light.toward_x, middle[1] + along_sign * 160 * along[1] + toward_sign * width / 2 * light.toward_y)
                       for along_sign, toward_sign in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            return polygon(corners, name)
        glints = [band(22, 26, "gloss_wide"), band(22, 6, "gloss_edge")]
    base = {"background-color": ranks[rung], "fill-grain": 9, "fill-seed": seed}
    return finish(Recipe(wall([group([chips, *fragments, *strips, *glints])], base), classes), ink,
                  {"background-color": "bg", "fill-grain": 6, "fill-seed": seed})


# ---------------------------------------------------------------- 4. marble: veins, cracks, cloud -----------------

def meander(chance, start, heading_degrees, steps, step_millimetres, bend_degrees):
    """Control points (millimetres) of a line that keeps its heading and bends a little at each step."""
    points, heading = [start], math.radians(heading_degrees)
    for _ in range(steps):
        heading += math.radians(chance.uniform(-bend_degrees, bend_degrees))
        previous = points[-1]
        points.append((previous[0] + step_millimetres * math.cos(heading), previous[1] + step_millimetres * math.sin(heading)))
    return points


def spline(points, per_span):
    """A Catmull-Rom curve through `points`, `per_span` samples between each pair."""
    padded = [points[0], *points, points[-1]]
    out = []
    for index in range(1, len(padded) - 2):
        previous_knot, start_knot, end_knot, next_knot = padded[index - 1:index + 3]
        for step in range(per_span):
            share = step / per_span
            out.append(tuple(0.5 * (2 * start_knot[axis] + (-previous_knot[axis] + end_knot[axis]) * share + (2 * previous_knot[axis] - 5 * start_knot[axis] + 4 * end_knot[axis] - next_knot[axis]) * share * share
                                    + (-previous_knot[axis] + 3 * start_knot[axis] - 3 * end_knot[axis] + next_knot[axis]) * share ** 3) for axis in range(2)))
    out.append(points[-1])
    return out


def ribbon(path, width_millimetres, panel, origin, name, chance=None, chunk=6):
    """A tapered ribbon along `path` (millimetres) as filled polygons of at most sixteen points each: widest mid-way, a point at
    both ends. A polygon fills in one pass, so a translucent ribbon has none of the beads a translucent polyline gets where its
    round caps overlap. `origin` is the path's zero in percent."""
    count = len(path)
    left, right = [], []
    for index, (x, y) in enumerate(path):
        before, after = path[max(0, index - 1)], path[min(count - 1, index + 1)]
        length = math.hypot(after[0] - before[0], after[1] - before[1]) or 1.0
        normal = (-(after[1] - before[1]) / length, (after[0] - before[0]) / length)
        half = width_millimetres / 2 * math.sin(math.pi * index / (count - 1)) ** 0.7 * (0.75 + 0.5 * (chance.random() if chance else 0.5))
        left.append((x + normal[0] * half, y + normal[1] * half))
        right.append((x - normal[0] * half, y - normal[1] * half))
    to_percent = lambda spot: (origin[0] + spot[0] / panel.width_millimetres * 100, origin[1] + spot[1] / panel.height_millimetres * 100)
    shapes = []
    for start in range(0, count - 1, chunk - 1):
        stop = min(count, start + chunk)
        if stop - start < 2:
            continue
        ring = [to_percent(spot) for spot in left[start:stop]] + [to_percent(spot) for spot in reversed(right[start:stop])]
        shapes.append(polygon(ring, name))
    return shapes


def marble(light=None, panel=DEFAULT_PANEL, veins=5, branches=10, cracks=2, clouds=9, seed=3, mode="light", rung=5, ink=False):
    """Veined marble. Veins are the stone's own colour and have no relief, so they are soft: tapered ribbons, a narrow core and a
    wide faint halo, in `fg` (grey veins in white Carrara on a light theme, white in black Marquina on a dark one), with branches
    off them. Cracks are the opposite: a dark hairline with a lit lip on the side away from `light`, the wall that faces it, so
    they read as a cut. Cloud is a few seeded dithered discs of the neighbouring tones. Veins are written out by the generator
    from the seed, so `veins` and `branches` change the stone and nothing else does. `ink` is the e-paper twin: veins and cracks as ink
    ribbons and lines on paper."""
    light = light or Light(225, 60)
    shade, lit = tones(mode)
    ranks = ladder(mode)
    chance = random.Random(seed)
    reach = math.hypot(panel.width_millimetres, panel.height_millimetres)
    drawn = []
    for _ in range(veins):
        start = (chance.uniform(-0.55, 0.55) * panel.width_millimetres, chance.uniform(-0.55, 0.55) * panel.height_millimetres)
        heading = chance.uniform(20, 70) * chance.choice((1, 1, -1))
        control = meander(chance, (start[0] - reach * 0.45 * math.cos(math.radians(heading)), start[1] - reach * 0.45 * math.sin(math.radians(heading))),
                          heading, 6, reach * 0.15, 22)
        path = spline(control, 4)
        drawn += ribbon(path, 3.6, panel, (50, 50), "vein_halo", chance) + ribbon(path, 0.6, panel, (50, 50), "vein_core", chance)
        for _ in range(branches // veins + 1):   # a branch leaves a point of its vein at a slant
            anchor = path[chance.randrange(len(path) // 4, 3 * len(path) // 4)]
            twig = spline(meander(chance, anchor, heading + chance.choice((-1, 1)) * chance.uniform(25, 55), 3, chance.uniform(3, 6), 25), 3)
            drawn += ribbon(twig, 0.5, panel, (50, 50), "vein_core", chance)
    away = (-light.toward_x * 0.3, -light.toward_y * 0.3)
    for _ in range(cracks):
        start = (chance.uniform(-0.3, 0.3) * panel.width_millimetres, chance.uniform(-0.3, 0.3) * panel.height_millimetres)
        crack = spline(meander(chance, start, chance.uniform(0, 180), 5, chance.uniform(3, 5), 30), 2)   # a few long bends, not a zig-zag
        line = [(50 + x / panel.width_millimetres * 100, 50 + y / panel.height_millimetres * 100) for x, y in crack]
        brim = [(x + away[0] / panel.width_millimetres * 100, y + away[1] / panel.height_millimetres * 100) for x, y in line]
        drawn += [stroke(brim, "crack_lit"), stroke(line, "crack")]
    mist = {"type": "repeat", "count": clouds, "children": [{
        "type": "box", "class": {"expr": f"rand(i*7+{seed})<0.5", "then": "cloud_dim", "else": "cloud_pale"},
        "at": {"x": expression(f"10+80*rand(i*11+{seed})"), "y": expression(f"10+80*rand(i*17+{seed})")},
        "width": expression(f"(30+50*rand(i*23+{seed}))*1%"), "height": expression(f"(30+50*rand(i*23+{seed}))*1%")}]}
    radial = {"gradient-shape": "radial", "fill-dither": True, "border-radius": CIRCLE, "background-opacity": 70}
    classes = {
        "vein_halo": {"fill-color": "fg", "opacity": 9}, "vein_core": {"fill-color": "fg", "opacity": 46, "_ink": 100},
        "crack": {"stroke-color": shade, "stroke-width": "0.2mm", "opacity": 48, "_ink": 100}, "crack_lit": {"stroke-color": lit, "stroke-width": "0.3mm", "opacity": 90},
        "cloud_dim": {"background-color": ranks[rung - 1], "gradient-to": ranks[rung], **radial, "background-opacity": 85},
        "cloud_pale": {"background-color": ranks[rung + 1], "gradient-to": ranks[rung], **radial, "background-opacity": 85},
    }
    base = {"background-color": ranks[rung], "fill-grain": 2, "fill-seed": seed}
    return finish(Recipe(wall([mist, group(drawn)], base), classes), ink, {"background-color": "bg", "fill-grain": 2, "fill-seed": seed})


# ---------------------------------------------------------------- 5. plaque: cut into stone -----------------------

def plaque(light=None, panel=DEFAULT_PANEL, seed=9, mode="dark", rung=3, bevel_millimetres=1.5, specks=110, ink=False):
    """A slab of fine granite with a chamfered edge, for things cut into it. The grain is a flat ground with noise, and `specks`
    seeded dark and pale flecks of two sizes. The chamfer is lit on the two edges that face `light` and shaded on the other two, a
    four-sided frame of `bevel_millimetres`. `_stone_ui.Kit` cuts recesses into it and raises keys from it by the same light. `ink` is the e-paper twin: ink flecks and the shaded chamfer."""
    light = light or Light(225, 40)
    shade, lit = tones(mode)
    ranks = ladder(mode)
    across, down = percent_of(panel)
    flecks = repeat(specks, [{"type": "box", "class": {"expr": f"rand(k*19+{seed})<0.5", "then": "fleck_dark", "else": "fleck_pale"},
                              "at": {"x": expression(f"1+98*rand(k*59+{seed})"), "y": expression(f"1+98*rand(k*65+{seed})")},
                              "width": expression(f"(0.35+0.7*rand(k*31+{seed}))*1mm"), "height": expression(f"(0.3+0.5*rand(k*37+{seed}))*1mm")}])
    base = {"background-color": ranks[rung], "fill-grain": 12, "fill-seed": seed}
    top, left = down(bevel_millimetres), across(bevel_millimetres)
    outer = [(0, 0), (100, 0), (100, 100), (0, 100)]
    inner = [(left, top), (100 - left, top), (100 - left, 100 - top), (left, 100 - top)]
    lit_top, lit_left = light.toward_y < 0, light.toward_x < 0
    edge = group([polygon([outer[0], outer[1], inner[1], inner[0]], "chamfer_lit" if lit_top else "chamfer_shade"),
                  polygon([outer[3], outer[2], inner[2], inner[3]], "chamfer_shade" if lit_top else "chamfer_lit"),
                  polygon([outer[0], inner[0], inner[3], outer[3]], "chamfer_lit" if lit_left else "chamfer_shade"),
                  polygon([outer[1], outer[2], inner[2], inner[1]], "chamfer_shade" if lit_left else "chamfer_lit")])
    classes = {"fleck_dark": {"background-color": shade, "opacity": 50, "border-radius": 256, "_ink": 100},
               "fleck_pale": {"background-color": lit, "opacity": 42, "border-radius": 256},
               "chamfer_lit": {"fill-color": lit, "opacity": 30}, "chamfer_shade": {"fill-color": shade, "opacity": 45, "_ink": 100}}
    return finish(Recipe(wall([group([flecks]), edge], base), classes), ink, {"background-color": "bg", "fill-grain": 12, "fill-seed": seed})


# ---------------------------------------------------------------- 6. daylight: the sun across a limestone floor ------

def daylight(panel=DEFAULT_PANEL, seed=17, mode="dark", rows=4, blocks=3, dimples=30, azimuth="sun_az", rung=3, rotated=True, ink=False):
    """A limestone flagged floor seen from above with a south window in one edge: the plan has north up (the window in the bottom edge), or
    `rotated` a half turn, so south is up (the window in the top edge, east on the left). The flags are a faint tint each with a dark joint
    along their far edges and a few pits, all cached. The one thing that follows the sun is the ground: grain under one of three baked tonal
    ramps, the side the sun is on a step lighter, picked by a `class` on the wall from `azimuth`, the degrees Home Assistant's sun entity
    reports (east 90, south 180, west 270), so the cache repaints only when the ground flips, twice a day.
    `ink` is the e-paper twin: joints in ink."""
    shade, lit = tones(mode)
    steps = ladder(mode)
    bond = Courses(rows, blocks, seed, 0.25)
    tint = {"expr": f"rand(k*13+{seed})<0.5", "then": "flag_lit", "else": "flag_shade"}
    flags = repeat(bond.total, [bond.tinted(tint), *bond.joints(0.5)])
    dents = [dimple_field(dimples, seed, Light(270, 45), panel)] if dimples else []   # the window's light: from the top edge
    near, far = steps[rung + 1], steps[rung]
    east, west = ((near, far), (far, near)) if rotated else ((far, near), (near, far))   # east is the left edge of a plan with south up
    south = (near, far) if rotated else (far, near)
    grain = {"fill-grain": 7, "fill-seed": seed}   # in the classes, not the node's own style: a style with a fill and no colour of its own has nothing to start from
    which = {"expr": f"{azimuth}<135", "then": "ground_east", "else": {"expr": f"{azimuth}<225", "then": "ground_south", "else": "ground_west"}}
    classes = {
        "ground_east": {"background-color": east[0], "gradient-to": east[1], **grain, "gradient-direction": "to-right"},
        "ground_south": {"background-color": south[0], "gradient-to": south[1], **grain, "gradient-direction": "to-bottom"},
        "ground_west": {"background-color": west[0], "gradient-to": west[1], **grain, "gradient-direction": "to-right"},
        "flag_lit": {"background-color": lit, "opacity": 5}, "flag_shade": {"background-color": shade, "opacity": 9},
        "joint": {"background-color": shade, "opacity": 60, "_ink": 100},
        "pit_dark": {"background-color": shade, "opacity": 40, "border-radius": 256, "_ink": 100},
        "pit_lit": {"background-color": lit, "opacity": 14, "border-radius": 256},
    }
    node = wall([group([flags, *dents])], {})
    node["class"] = which
    return finish(Recipe(node, classes), ink, {"background-color": "bg", "fill-grain": 6, "fill-seed": seed})
