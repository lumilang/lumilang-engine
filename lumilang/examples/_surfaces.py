"""Backdrops and surfaces a scene lays under its controls: materials, the surfaces that carry them, and one recipe
per gallery document. @req UI-131

A **material** is a class body for LumiLang's fill kernel (UI-134): a ramp, a wash of state colour, brushing, engraving,
a grille, a halftone screen. One node paints it, whatever the number of marks, so it goes on any box-shaped node: the
wall, a plate, a button's platter, a level bar's column, the box behind an arc. A **surface** is where a material is
placed: `wall()` (the whole page, cached), `plate()` and `band()` (a confined region), `platter()` (a button), `level()`
(a bar as a column of liquid) and `ring_face()` (the arc's own box). An **ambient accent** (`drift_dot()`,
`radar_sweep()`) is a sixth, different thing: a tiny sibling that reads `g.uptime` to look alive, never a material
and never inside a `wall()`'s cache (DEC-244). A **recipe** returns a `Recipe(wall, classes, components)` for
`document()`.

The references the library is drawn from: watch dials (sunray, guilloché and côtes are confined to the dial face,
read by light, never under the numerals), automotive clusters and the Nest thermostat (a dark neutral ground lit
from the centre; colour appears only as a state wash behind the hero reading), marine and aviation instruments (a
flat matte ground with no texture under data; the bezel is the only frame), hi-fi and lab faceplates (brushing runs
along the plate and stops at its edge; a grille sits where the speaker is) and print (a halftone screen is a tone,
not a motif). The rules that follow: the ground is one tonal step; texture lives on a part, never full-bleed under
text; marks stay under 25 % alpha on a colour panel; colour is state. Colours are theme tokens, never hex, so one
document serves dark, light and e-paper themes. `lumilang/BACKDROPS.md` says what each costs and which board fits.
"""
from collections import namedtuple

Recipe = namedtuple("Recipe", "wall classes components", defaults=({}, {}))

CIRCLE = "60mm"   # a radius past half any panel: the box is a circle


def round_to(value, places=2):
    return round(value, places) if isinstance(value, (int, float)) else value


def percent(value):
    """A whole percent as a string; a fraction through an expression, as the schema takes no fraction there."""
    if isinstance(value, (str, dict)):
        return value
    return f"{int(round(value))}%" if abs(value - round(value)) < 1e-6 else {"expr": f"{round_to(value)} * 1%"}


def ramp(top, bottom, direction="to-bottom"):
    """LVGL's own two-stop ramp: 16 B, no dither, one axis. The materials below use the kernel instead."""
    return {"background-color": top, "gradient-to": bottom, "gradient-direction": direction}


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


# ---------------------------------------------------------------- materials ------------------------------------
# Each returns a class body: the fill kernel's keys (SPEC.md "A fill may be painted from its place"). A ramp alone is
# fill level 1 (every chip, the esp32c3 included); a `fill-pattern` is level 2 (every chip but the esp32c3).

def lift(top="surface-1", bottom="bg", shape="radial", grain=0, seed=7):
    """The lit face: one tonal step from the centre (`radial`) or the top edge (`to-bottom`) to the page, dithered so a
    16-bit panel shows no band. The ground every other material sits on; a little grain (2-3) reads as matte paint."""
    style = {"background-color": top, "gradient-to": bottom, "fill-dither": True}
    style["gradient-shape" if shape == "radial" else "gradient-direction"] = shape
    if grain:
        style.update(**{"fill-grain": grain}, **{"fill-seed": seed})
    return style


def wash(tint, level, shape="radial", to="bg", hold=None):
    """State colour over a surface: a dome (`radial`), a band from an edge (`to-bottom`/`to-right`), or a column whose
    reading edge holds solid to `hold` percent and then shades to `to` (a bar). `level` is the wash's opacity; a
    whisper is 8-12, a wash the eye catches from across a room 35-45. The tint is a condition token (`danger`, `warn`,
    `ok`) or `accent`; nothing else on a ground carries hue."""
    style = {"background-color": tint, "gradient-to": to, "fill-dither": True, "background-opacity": level}
    style["gradient-shape" if shape == "radial" else "gradient-direction"] = shape
    if hold:
        style.update(**{"gradient-via": tint}, **{"gradient-via-at": hold})
    return style


def brushed(along="to-right", light="fg", depth=9, grain=4, base=("surface-1", "surface-2"), seed=7):
    """Brushed metal: streaks of a hashed intensity per row (`along` to-right) or column, over a one-step ramp. Runs
    along a plate's long axis and stops at its edge, as a faceplate's brushing does."""
    return {"background-color": base[0], "gradient-to": base[1], "gradient-direction": along, "fill-pattern": "streaks",
            "fill-color": light, "fill-pitch": 2, "fill-level": depth, "fill-angle": 0 if along == "to-right" else 90,
            "fill-seed": seed, "fill-grain": grain}


def engraved(marks="rings", ink="fg", alpha=10, level=12, pitch="0.7mm", jitter=0, count=None, base=("surface-2", "surface-1")):   # namecheck: ok jitter is the schema's fill_jitter
    """An engraved dial face: `rings` (côtes), `spokes` (a sunray) or `lines` (a hatched chapter) in thin ink at low
    alpha over a radial lift, so the marks read as light on metal, not as drawing. `count` is the number of spokes."""
    style = {"background-color": base[0], "gradient-to": base[1], "gradient-shape": "radial", "fill-dither": True,
             "fill-pattern": marks, "fill-color": ink, "fill-alpha": alpha, "fill-level": level, "fill-pitch": pitch}
    if jitter:
        style["fill-jitter"] = jitter
    if count:
        style["fill-count"] = count
    return style


def grille(ink="surface-3", pitch="2.2mm", level=18, alpha=60, base="surface-1"):
    """A perforated plate: round holes on a pitch, in a darker tone than the plate. Goes on a band or a plate where a
    speaker or a vent would be, never under text."""
    return {"background-color": base, "fill-pattern": "dots", "fill-color": ink, "fill-pitch": pitch,
            "fill-level": level, "fill-alpha": alpha}


def screen(ink="fg", level=35, alpha=100, base="bg"):
    """A halftone screen: a tone made of ink, the one way a 1-bit panel shows grey. On a colour panel keep `alpha` low
    (15-25) or it is a motif; `level` is the dot density."""
    return {"background-color": base, "fill-pattern": "dither", "fill-color": ink, "fill-level": level, "fill-alpha": alpha}


def hatched(ink="fg", alpha=20, level=25, pitch="2.4mm", angle=45, base="bg"):
    """Diagonal hatching: ink lines on a pitch. Full alpha is ink for e-paper and categories; 15-25 is a tone."""
    return {"background-color": base, "fill-pattern": "lines", "fill-color": ink, "fill-pitch": pitch,
            "fill-level": level, "fill-alpha": alpha, "fill-angle": angle}


def dotted(ink="muted", alpha=30, pitch="5mm", level=1, base=None):
    """A stationery dot grid, the one mark made to sit under writing: a dot every `pitch` (5 mm, as a dotted
    notebook), a tenth of the pitch across (`level` 1), in `muted` at 30 % so the writing wins. Over the lit face
    unless `base` is another ramp; a page's cards and labels snap to it."""
    style = dict(base) if base else lift()
    style.update(**{"fill-pattern": "dots"}, **{"fill-color": ink}, **{"fill-pitch": pitch}, **{"fill-level": level}, **{"fill-alpha": alpha})
    return style


def spun(base="surface-1", light="surface-3", ink="fg", alpha=4, pitch=2, jitter=100):  # namecheck: ok spun and jitter are whole words (jitter is the schema's fill-jitter)
    """Lathe-spun metal, a hi-fi knob's face: circular brushing (rings a pixel wide, each straying from its pitch by a
    hash) under one highlight lobe at twelve o'clock, lit from above. The lobe is a conic ramp whose near and far
    stops are the same `light`, so the turn closes with no seam, through `base` at six o'clock. One node."""
    return {"background-color": light, "gradient-to": light, "gradient-via": base, "gradient-via-at": 50,
            "gradient-shape": "conic", "fill-dither": True, "fill-pattern": "rings", "fill-color": ink,
            "fill-alpha": alpha, "fill-pitch": pitch, "fill-level": 50, "fill-jitter": jitter}


TINCTURES = {"danger": ("lines", 90), "warn": ("dots", None)}   # gules: vertical lines; or: dots; argent (ok): plain


def tinctured(material, band, ink="fg", alpha=22, pitch="2.4mm"):
    """A state band coded by a mark as well as its tint, so a two-ink panel and an eye that does not tell the hues
    apart still read it: the heraldic hatching system (Petra Sancta, 1638) on today's rule that colour is never the
    only cue. `danger` is vertical lines, `warn` dots, `ok` plain. At 22 % the mark is a texture on a colour panel;
    `alpha` 100 is ink for a two-ink panel, where 22 % thresholds to a few pixels."""
    if band not in TINCTURES:
        return dict(material)
    pattern, angle = TINCTURES[band]
    style = {**material, "fill-pattern": pattern, "fill-color": ink, "fill-alpha": alpha, "fill-pitch": pitch,
             "fill-level": 8}
    if angle is not None:
        style["fill-angle"] = angle
    return style


# ---------------------------------------------------------------- state ----------------------------------------

def bands(key, worst_first):
    """A class condition stepping through `worst_first`, a list of `(class, condition)` with the worst band first and
    the last entry the rest (`None`); `condition` is a SPEC.md comparison on `key` (`{"lt": 15}`). The one rule that
    colours a wash, a platter, a level and a ring together."""
    picked = worst_first[-1][0]
    for name, condition in reversed(worst_first[:-1]):
        picked = {"$": key, **condition, "then": name, "else": picked}
    return picked


# ---------------------------------------------------------------- surfaces -------------------------------------

def wall(children, top="bg", bottom=None, direction="to-bottom", style=None):
    """The one cached container of a backdrop: static things only, drawn once into a copy where PSRAM allows. `style`
    is a material; without one, a plain colour or LVGL's two-stop ramp. Always the whole page: a box past 100 % of
    its parent draws nothing."""
    if style is None:
        style = ramp(top, bottom, direction) if bottom else {"background-color": top}
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
            "style": style, "children": children}


def plate(material, at=(50, 50), size="30mm", radius=CIRCLE, children=(), **more):
    """A material confined to a region: a dial face (a disc, the default), a tile or a faceplate. `size` is one
    millimetre length (a disc on any panel) or `(width, height)`; percent geometry is an ellipse on a wide panel."""
    width, height = (size, size) if isinstance(size, str) else size
    node = {"type": "box", "at": list(at), "width": width, "height": height, "padding": 0,
            "style": {**material, "border-radius": radius}}
    if children:
        node["children"] = list(children)
    node.update(more)
    return node


def rehaut(radius=CIRCLE, opacity=60):
    """A hairline rim on a plate's edge, over its material: a dial's rehaut, a faceplate's rim. `opacity` None is
    the full `outline` tone."""
    style = {"background-opacity": 0, "border-width": 1, "border-color": "outline", "border-radius": radius}
    if opacity is not None:
        style["opacity"] = opacity
    return {"type": "box", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0, "style": style}


def band(material, side, thickness):
    """A strip of material along one edge of the box: `top`, `bottom`, `left` or `right`, `thickness` in millimetres;
    the frame a bezel makes around flush glass. The strip is twice as thick and centred on the edge, so the box clips
    the outer half and the inner half lies flush on any panel without a percent worked out per size."""
    along = side in ("top", "bottom")
    at = {"top": [50, 0], "bottom": [50, 100], "left": [0, 50], "right": [100, 50]}[side]
    doubled = f"{round_to(2 * thickness)}mm"
    return {"type": "box", "at": at, "width": "100%" if along else doubled, "height": doubled if along else "100%",
            "padding": 0, "style": dict(material)}


def platter(material, lit, pressed_opacity=60, radius="2mm", rim="outline", lit_rim="accent", text=("fg", "on-accent")):
    """A button's two looks: `platter_off` and `platter_on`, each a material with a rim, swapped by a class condition
    on the node (`class: bands(key, ...)` or `{"$": key, "then": "platter_on", "else": "platter_off"}`). A `while`
    look's `background-color` is invisible on a kernel fill, so the press is acknowledged by dimming the whole platter
    and lighting its rim, which the kernel does show."""
    press = {"state": "pressed", "opacity": pressed_opacity, "border-color": "fg"}
    off = {**material, "border-radius": radius, "border-width": 1, "border-color": rim, "color": text[0], "while": [press]}
    on = {**lit, "border-radius": radius, "border-width": 1, "border-color": lit_rim, "color": text[1], "while": [press]}
    return {"platter_off": off, "platter_on": on}


def level(key, node_id, fill_class, trough_class="trough", radius="1.5mm"):
    """A bar as a column of liquid: a `col` trough packing one fill box at its base, the fill's height the value in
    percent and its class the band. A native `bar` keeps LVGL's flat indicator (the kernel does not reach it), so a
    shaded or washed level is this composition. `fill_class` is a class name or a `bands()` condition."""
    fill = {"type": "box", "width": "fill", "height": {"expr": f"{key} * 1%"}, "class": fill_class,
            "style": {"border-radius": radius}, "hidden": {"$": key, "le": 0}}
    return {"type": "col", "id": node_id, "width": "fill", "height": "fill", "justify": "end", "class": trough_class,
            "children": [fill]}


def ring_face(material, ring):
    """An arc whose own box carries a material: the dome sits inside the ring, confined by its box, the arc's stroke
    over it. The arc's stroke itself takes a flat `arc-color` only (SPEC.md): a ramp along the sweep is not drawable."""
    return {**ring, **material, "border-radius": CIRCLE}


# ---------------------------------------------------------------- ambient accents --------------------------------
# A sixth place, past the five surfaces: a tiny sibling `shapes` group (the one place `g.uptime` re-reads every
# frame, not just on a state patch) that moves to look alive, never a material. Call beside the card, never inside
# `wall()`'s own children: that nests it in the cache, which BACKDROPS.md section 2a explains and measures (DEC-244).

def _turn_angle(period_ms, phase_ms):
    """One pass 0..360 every `period_ms` of `g.uptime`, offset by `phase_ms` so two accents never lock in step."""
    return {"expr": f"(g.uptime + {phase_ms}) % {period_ms} / {period_ms} * 360"}


def drift_dot(radius=32, period_ms=6000, size="2.4mm", color="accent", phase_ms=0, at=(50, 50), box="100%"):
    """A small dot drifting on a circle: the cheapest "alive" accent, read as motion rather than as a value. `radius`
    is the orbit's radius, percent of its own group (50 reaches the group's own edge); `period_ms` is one full lap;
    `color` a theme token, never hex. `at`/`box` place and size the group itself (library rule 2's "never full-bleed
    under text" applies here too: `at`/`radius`/`box` default to the whole page centred, so keep a card clear of them
    (the backdrops gallery places its demo in a corner, `at=(20, 20), box="30%"`)."""
    dot = {"type": "box", "at": {"radius": radius, "angle": _turn_angle(period_ms, phase_ms)}, "width": size, "height": size,
           "style": {"background-color": color, "border-radius": CIRCLE}}
    return group([dot], id="accent_dot", at=list(at), width=box, height=box)


def radar_sweep(reach=40, period_ms=3000, stroke="1.4mm", color="accent", alpha=35, phase_ms=0, at=(50, 50), box="100%"):
    """A thin highlight line turning about its own group's centre like a radar sweep (`instrument_radar`'s beam, over
    a backdrop rather than a scope). `reach` is the line's length, percent of its own group (50 reaches the group's
    own edge); `period_ms` one full turn; `alpha` keeps it a highlight, not a spoke (compare `fill-pattern: "spokes"`,
    a static mark, never a moving one). `at`/`box` as `drift_dot`."""
    sweep = {"type": "line", "points": [[50, 50], [50, 50 - reach]], "rotate": _turn_angle(period_ms, phase_ms),
             "style": {"stroke-color": color, "stroke-width": stroke, "opacity": alpha}}
    return group([sweep], id="accent_sweep", at=list(at), width=box, height=box)


# ---------------------------------------------------------------- foreground -------------------------------------

def reading_card(centre_x, centre_y, width, height, caption, key, opacity=85, frosted=False):
    """Text on a translucent `surface-1` card: the reading stays legible over any backdrop (contrast is the card's)."""
    style = {**ramp("surface-1", "bg"), "background-opacity": opacity, "border-width": 1, "border-color": "outline",
             "border-radius": "3mm"}
    shapes = []
    if frosted:   # a 1 px top highlight and a diagonal specular streak
        highlight = shape_box(50, 3, 88, 0, {"background-color": "fg", "opacity": 35})
        highlight["height"] = 1   # pixels: a percent of the card is a fraction of one
        shapes = [group([highlight,
                         {"type": "polygon", "points": [[14, 0], [34, 0], [20, 100], [0, 100]],
                          "style": {"fill-color": "fg", "opacity": 7}}])]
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


def lift_wall(shape="radial", grain=2):
    """The lit face as a whole page: `surface-1` at the centre to `bg` at the rim, dithered, a little grain. What a
    vignette was for, with no step: the kernel's ramp replaces ten stacked rings."""
    return Recipe(wall([], style=lift(shape=shape, grain=grain)))


def glass_wall(tint="accent", level=45, size="70mm"):
    """The Glass look: a cool tonal ground lit by one soft light high on the left, over which frosted cards float.
    One light, not three: a room has one window. The light is the kernel's dithered radial on a disc whose far stop
    is the ground, so it tapers into the wall with no rim and no band."""
    light = plate(wash(tint, level, "radial", to="accent-container"), at=(22, 18), size=size)
    return Recipe(wall([light], "accent-container"))


def dial_face(marks="rings", size="30mm", count=None, pitch="0.7mm", alpha=10, level=12, jitter=0):   # namecheck: ok jitter is the schema's fill_jitter
    """An engraved dial: côtes (`rings`) or a sunray (`spokes`) in thin ink on a disc, with a hairline rehaut, over the
    lit face. The texture stops at the rehaut, so text outside the dial sits on plain ground."""
    face = plate(engraved(marks, alpha=alpha, level=level, pitch=pitch, count=count, jitter=jitter), size=size,
                 children=[rehaut()])
    return Recipe(wall([face], style=lift(grain=2)))


def brushed_plate(size=("44mm", "26mm"), along="to-right"):
    """A brushed faceplate: the brushing runs along the plate and stops at its edge, a hairline rim, on the lit face."""
    face = plate(brushed(along), size=size, radius="2mm",
                 children=[rehaut("2mm", opacity=None)])
    return Recipe(wall([face], style=lift(grain=2)))


def grille_bezel(margin=3, pitch="2.2mm", level=18, alpha=60):
    """A perforated frame: four strips of `grille`, each `margin` millimetres wide, along the edges of the box, over the
    lit face. Pass the millimetres the foreground's own `padding` reserves, so the holes stop where the content starts."""
    material = grille(pitch=pitch, level=level, alpha=alpha)
    strips = [band(material, side, margin) for side in ("left", "right", "top", "bottom")]   # sides under the ends: corners once
    return Recipe(wall(strips, style=lift()))


def screen_band(level=35, alpha=22, thickness=12):
    """A halftone tone along the top edge, as a printed page tints a header: ink on a 1-bit panel, a quiet tone on
    colour."""
    return Recipe(wall([band(screen(level=level, alpha=alpha), "top", thickness)], style=lift()))


def hatch(lines=32):
    """Diagonal hatching in ink at 45 degrees (`lines` even), clipped to the box by min/max in the points: survives a
    1-bit panel. Shapes, not the kernel, so it also draws on an esp32c3; the ink is full strength, so it is for
    e-paper and category areas, never under text on a colour panel."""
    def stroke(first):
        pitch = 200 / lines
        at = f"({first} + k) * {pitch:g}"
        return {"type": "line", "width": "100%", "height": "100%", "style": {"stroke-color": "fg", "stroke-width": 1},
                "points": [[{"expr": f"max(0, {at} - 100)"}, {"expr": f"max(0, 100 - {at})"}],
                           [{"expr": f"min(100, {at})"}, {"expr": f"min(100, 200 - {at})"}]]}
    return Recipe(wall([group([repeat(lines // 2, [stroke(first)], "k") for first in (0, lines // 2)])], "bg"))


def machined_bezel():
    """A watch bezel: two opposed steel ramps, a groove, a dial, and a 121-tick knurl on the `scale` ring. Percent
    geometry: a round or square panel only."""
    def steel(size, top, bottom):
        return shape_box(50, 50, size, size, {**ramp(top, bottom), "border-radius": CIRCLE})
    edge_ticks = {"type": "scale", "width": "100%", "height": "100%", "at": [50, 50], "scale-mode": "round-inner",
                  "min": 0, "max": 120, "scale-ticks": 121, "scale-major-every": 1, "scale-labels": False,
                  "from": 270, "to": 270,
                  "style": {"scale-color": "bg", "scale-width": 1, "scale-tick-length": "0.6mm", "opacity": 55}}
    rings = [steel(100, "muted", "outline"), steel(92, "outline", "muted"),
             shape_box(50, 50, 88, 88, {"background-color": "bg", "border-radius": CIRCLE}),
             steel(87, "surface-2", "bg")]
    return Recipe(wall([group(rings), edge_ticks], "bg"))


def state_dome(key, worst_first, at=(50, 50), size="34mm"):
    """A wash behind one focal reading whose tint and strength follow a bound value: `worst_first` is
    `[(tint, level, condition), ...]`, the worst band first, the last the rest (`None`). Automotive telltale lighting:
    a wash caught in peripheral vision before the eye resolves the number. Each band is one dithered radial disc
    whose far stop is the lit face's own centre colour, so near the centre it tapers in with no rim and no band;
    all but one are hidden. Keep `at` within a third of the centre, where the face is still `surface-1`. For a wash
    inside an arc, `ring_face()` instead."""
    domes = []
    for index, (tint, strength, condition) in enumerate(worst_first):
        terms = [f"({key} {_relation(other[2])})" for other in worst_first[:index]]   # a worse band holds
        if condition:
            terms.append(f"(({key} {_relation(condition)}) == 0)")   # this band's own condition does not
        hidden = {"expr": " + ".join(terms) + " > 0"} if terms else None
        domes.append(plate(wash(tint, strength, "radial", to="surface-1"), at=at, size=size, id=f"dome_{index}",
                           **({"hidden": hidden} if hidden else {})))
    return Recipe(wall(domes, style=lift(grain=2)))


def dot_grid_wall(pitch="5mm", alpha=30):
    """A page that carries writing: the lit face with a stationery dot grid, the ground of a layout whose cards sit
    on the grid. The one full-bleed mark under text, because that is what it was drawn for."""
    return Recipe(wall([], style=dotted(pitch=pitch, alpha=alpha)))


def hairline(across, at_percent, colour="outline", opacity=45):
    """A one-pixel rule across a shapes group: `across` is `x` (a vertical rule at `at_percent` of the width) or `y`."""
    at = {"x": at_percent, "y": 50} if across == "x" else {"x": 50, "y": at_percent}
    node = {"type": "box", "at": at, "width": "100%" if across == "y" else 1, "height": 1 if across == "y" else "100%",
            "style": {"background-color": colour, "opacity": opacity}}
    return node


def chart_graticule(divisions=(10, 8), division="2.5mm", at=(50, 58), data=None):
    """The ground under a plot: an oscilloscope's graticule, ten by eight divisions with the centre lines heavier,
    on a plate with a hairline rim. The rules are one-pixel boxes placed by a repeat, not the kernel's `grid`: a
    plate of eighteen rules is sparse, so shapes draw it for less than the kernel's per-pixel sweep and the divisions
    land on the rim exactly, which a pitch rounded to whole pixels does not. `data` is a polyline over it."""
    columns, rows = divisions
    size = (f"{round_to(columns * float(division[:-2]))}mm", f"{round_to(rows * float(division[:-2]))}mm")
    rules = [repeat(columns - 1, [hairline("x", {"expr": f"(k + 1) * {100 / columns:g}"})], "k"),
             repeat(rows - 1, [hairline("y", {"expr": f"(k + 1) * {100 / rows:g}"})], "k"),
             hairline("x", 50, "muted", 70), hairline("y", 50, "muted", 70)]
    children = [group(rules)]
    if data:
        children.append({"type": "line", "width": "100%", "height": "100%", "at": [50, 50], "points": data,
                         "style": {"stroke-color": "accent", "stroke-width": 2}})
    face = plate({"background-color": "surface-1", "border-width": 1, "border-color": "outline"}, at=at, size=size,
                 radius="1mm", children=children)
    return Recipe(wall([face], style=lift(grain=2)))


def polar_graticule(rings=4, bearings=12, reach=84, hub=26):
    """A polar graticule for an arc's face: range rings and bearing lines, as a radar scope or polar graph paper
    draws them under the trace, the cardinal pair heavier, and a hub disc `hub` percent wide where the bearings
    would meet, for the reading. Returns the arc's children: a shapes group `reach` percent of the arc, so the
    outermost ring stays inside the stroke. Shapes, not the kernel's `rings` and `spokes`: a dozen rules are sparse,
    and a kernel spoke is at least a hundredth of a turn wide, a wedge on a bearing line. The rules are `outline` at
    full opacity, the quiet tone a border has, and solid ink on a two-ink panel. The arc's own `text` draws under its
    children, so the reading is a `label` child after the hub, not the arc's `text`."""
    ring = {"type": "box", "at": [50, 50], "width": {"expr": f"(k + 1) * {100 / rings:g}"},
            "height": {"expr": f"(k + 1) * {100 / rings:g}"},
            "style": {"background-opacity": 0, "border-width": 1, "border-color": "outline", "border-radius": CIRCLE}}
    def bearing(turn, width):
        return {"type": "line", "width": "100%", "height": "100%", "points": [[50, 0], [50, 100]], "rotate": turn,
                "style": {"stroke-color": "outline", "stroke-width": width}}
    lines = [repeat(bearings // 2, [bearing({"expr": f"k * {360 / bearings:g}"}, 1)], "k"), bearing(0, 2), bearing(90, 2)]
    hub_disc = shape_box(50, 50, hub, hub, {"background-color": "surface-1", "border-radius": CIRCLE})  # namecheck: ok a hub is a whole word
    face = {**group([repeat(rings, [ring], "k"), *lines, hub_disc]), "width": f"{reach}%", "height": f"{reach}%"}
    del face["at"]   # an arc centres its children; `at` is for a box
    return [face]


def spun_dial(size="28mm", at=(50, 42)):
    """A spun-metal dial with a hairline rehaut over the lit face, as a lathe-turned knob face; the same material
    goes on a round platter (`platter(spun(), ...)`), the hi-fi knob."""
    face = plate(spun(), at=at, size=size,
                 children=[rehaut()])
    return Recipe(wall([face], style=lift(grain=2)))


def graduated_level(key, node_id, fill_class, ticks=10, trough_class="trough", radius="1.5mm", opacity=55):
    """`level()` in a graduated tube: a trough whose glass carries the graduations of laboratory glassware, a short
    tick every tenth and a longer one every fifth, as hairline boxes placed by one repeat (sparse: nine rules). The
    liquid draws over them, so the empty part of the tube reads as a scale of what is left. `opacity` is the ticks'
    (a shape's opacity is one integer, so length alone tells a long tick from a short); 100 is ink on a two-ink panel."""
    tick = {"type": "box", "at": {"x": {"expr": "((k % 2) * 20 + 30) / 2"}, "y": {"expr": f"(k + 1) * {100 / ticks:g}"}},
            "width": {"expr": "((k % 2) * 20 + 30) * 1%"}, "height": 1,
            "style": {"background-color": "muted", "opacity": opacity}}
    scale = {**group([repeat(ticks - 1, [tick], "k")]), "at": [50, 50]}
    liquid = level(key, node_id, fill_class, trough_class=None, radius=radius)
    del liquid["class"]
    return {"type": "box", "width": "fill", "height": "fill", "padding": 0, "class": trough_class, "children": [scale, liquid]}


def _relation(condition):
    """`{"lt": 15}` as expression text: `< 15`."""
    (name, value), = condition.items()
    return {"lt": "<", "le": "<=", "gt": ">", "ge": ">=", "eq": "==", "ne": "!="}[name] + f" {value}"
