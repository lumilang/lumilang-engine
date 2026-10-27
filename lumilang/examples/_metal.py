"""Metal finishes for LumiLang's fill kernel: how a plate, a knob, a bezel, a key, a pushbutton and a level read as metal.
@req UI-131

A finish is a few boxes, not a picture. The kernel paints one ramp and one mark per node, so each finish is the smallest
stack that carries the cue the eye uses to call a surface metal:

- brushed steel: the grain runs along the plate and the highlight is stretched across it, a band (`brushed_steel`)
- turned aluminium: a lobe of light that fades round the lathe's circle, the one lobe the kernel's seamless conic gives
- chrome: a mirror, so a hard horizon between a pale sky and a dark floor (`chrome_disc`)
- a chamfer: two faces lit from opposite sides (`edged_key`)
- brass and copper: a tinted highlight (`BRASS`, `COPPER`)
- a polished column whose glint rides the reading (`tube_level`)

Every colour is a theme token. A finish is a ladder of tones (`Tones`), dark to bright, one ladder a theme (`ladder`):
the neutral tokens reverse between the dark and the light theme, so each theme draws the ladder made for it. `tier` 1 is
what an esp32c3 draws (ramps, grain and glow, no conic and no mark): a finish keeps its shape and loses its texture.
`tier` 0 is a 1-bit panel's: no glow, no accent, and the warm metals as steel, which two inks cannot tell apart.
"""
from collections import namedtuple

import _surfaces
from _surfaces import CIRCLE, group, plate, round_to

# dark to bright, in the theme the ladder is made for. `scratch` is the grooves' tone, `label` the text colour on a plain
# face and `hot` the core of a lit cap. The neutral tokens reverse between themes, so a document is drawn from the ladder
# of the theme it is sent with (`ladder`); a dark ladder in the light theme is the same metal in negative. A warm metal's
# shadow is the theme's own dark (`bg`, `fg`).
Tones = namedtuple("Tones", "deep low body high sheen glint scratch label hot glare")
LADDERS = {
    ("steel", "dark"): Tones("bg", "surface_1", "surface_3", "outline", "muted", "fg", "fg", "fg", "fg", "muted"),
    ("steel", "light"): Tones("muted", "outline", "surface_3", "surface_2", "surface_1", "surface_1", "muted", "fg", "surface_1",
                              "surface_2"),
    # a highlight on a metal takes the metal's colour: the tint is a condition token
    ("brass", "dark"): Tones("bg", "bg", "bg", "light", "warn", "light", "light", "fg", "fg", "warn"),
    ("brass", "light"): Tones("fg", "fg", "fg", "light", "warn", "light", "light", "fg", "surface_1", "warn"),
    ("copper", "dark"): Tones("bg", "bg", "bg", "heat", "heat", "warn", "warn", "fg", "fg", "heat"),
    ("copper", "light"): Tones("fg", "fg", "fg", "heat", "heat", "warn", "warn", "fg", "surface_1", "heat"),
}
STEEL = LADDERS["steel", "dark"]
BRASS = LADDERS["brass", "dark"]
COPPER = LADDERS["copper", "dark"]


def ladder(metal="steel", mode="dark"):
    """The tones of `metal` (`steel`, `brass`, `copper`) for a `dark` or `light` theme."""
    return LADDERS[metal, mode]


def length(value):
    """Millimetres as the schema writes them."""
    return f"{round_to(value)}mm"


def placed(at, width, height, style=None, **more):
    """A box at `at`, its centre in percent of its parent; with no `at`, one for a row or column to place."""
    box = {"type": "box", "width": width, "height": height, "padding": 0}
    if at:
        box["at"] = list(at)
    if style:
        box["style"] = style
    box.update(more)
    return box


def polygon(points, color, opacity=100, **more):
    """A flat polygon over its parent's box. It draws after the parent's own children, so nothing sits under it that
    should show through; a parent with `clip` cuts it to the parent's corners."""
    return {"type": "polygon", "points": [[round_to(x), round_to(y)] for x, y in points], "width": "100%", "height": "100%",
            "at": [50, 50], "style": {"fill_color": color, "opacity": opacity}, **more}


# ---------------------------------------------------------------- materials ------------------------------------
# Each returns a class body for one node.

def brushed_steel(tones=STEEL, band=30, depth=11, grain=3, seed=7, tier=2):
    """Anisotropic brushed metal. The grooves run along the plate, so they scatter light across it and the highlight is
    a band stretched across the grain: a three-stop ramp along the plate, brightest at `band` percent (light from
    the left is 20-35), under rows of a hashed intensity, the grooves that catch it. Tier 1 keeps the band only."""
    style = {"background_color": tones.body, "gradient_via": tones.sheen, "gradient_via_at": band,
             "gradient_to": tones.low, "gradient_direction": "to_right", "fill_dither": True, "fill_grain": grain,
             "fill_seed": seed}
    if tier > 1:
        style.update(fill_pattern="streaks", fill_color=tones.scratch, fill_pitch=2, fill_level=depth, fill_angle=0)
    return style


def turned_aluminium(tones=STEEL, grooves=3, tier=2):
    """Turned metal: the light is one lobe, brightest at twelve o'clock and falling to `low` at six; near and far are
    the same tone, so the turn closes with no seam. Pitch-2 grooves ring it. The reflection stays where the light is,
    so a knob's pointer turns and its lobe does not. Tier 1 is a vertical ramp: the lobe's profile, not its turn."""
    if tier < 2:
        return {"background_color": tones.sheen, "gradient_to": tones.low, "gradient_direction": "to_bottom",
                "fill_dither": True}
    return {"background_color": tones.sheen, "gradient_via": tones.low, "gradient_via_at": 50, "gradient_to": tones.sheen,
            "gradient_shape": "conic", "fill_dither": True, "fill_pattern": "rings", "fill_color": tones.glint,
            "fill_alpha": grooves, "fill_pitch": 2, "fill_level": 50, "fill_jitter": 100}


def blasted(tones=STEEL, top=None, bottom=None, grain=6, seed=11):
    """Bead-blasted or anodised metal: no streak and no hard edge, a broad soft sheen and an even grain. A ramp and
    grain only, so every chip draws it."""
    return {"background_color": top or tones.high, "gradient_via": tones.body, "gradient_via_at": 55,
            "gradient_to": bottom or tones.low, "gradient_direction": "to_bottom", "fill_dither": True,
            "fill_grain": grain, "fill_seed": seed}


def rim_lobe(tones=STEEL, tier=2):
    """A turned rim: the knob's lobe at full contrast, bright where the face is bright."""
    if tier < 2:
        return {"background_color": tones.glint, "gradient_to": tones.deep, "gradient_direction": "to_bottom",
                "fill_dither": True, "border_radius": CIRCLE}
    return {"background_color": tones.glint, "gradient_via": tones.deep, "gradient_via_at": 50, "gradient_to": tones.glint,
            "gradient_shape": "conic", "fill_dither": True, "border_radius": CIRCLE}


def domed_face(tones=STEEL, lit=False, grain=2):
    """The cap of a pushbutton: lit at the centre and darkening to the rim, a radial ramp. A lit cap has a hot core,
    `hot`, before the metal's own tone."""
    style = {"background_color": tones.sheen, "gradient_to": tones.deep, "gradient_shape": "radial", "fill_dither": True,
             "fill_grain": grain, "border_radius": CIRCLE}
    if lit:
        style.update(background_color=tones.hot, gradient_via=tones.sheen, gradient_via_at=40)
    return style


def cylinder(tones=STEEL, light_at=34, grain=2):
    """A polished tube seen across its width: the ramp runs across, so a column's height never changes its shading."""
    return {"background_color": tones.high, "gradient_via": tones.glint, "gradient_via_at": light_at,
            "gradient_to": tones.deep, "gradient_direction": "to_right", "fill_dither": True, "fill_grain": grain}


# ---------------------------------------------------------------- parts ----------------------------------------

def glint(at, size, tones=STEEL, opacity=80, **more):
    """A soft specular spot: a flat tone whose alpha falls to nothing at the box's edge (`fill_glow`), no rim. It
    draws on every chip, the esp32c3 included."""
    return placed(at, size, size, {"background_color": tones.glint, "fill_glow": 100, "background_opacity": opacity},
                  **more)


def screw(at, size="2.6mm", tones=STEEL, turn=32):
    """A slotted screw head: a domed disc and its slot, the slot a thin line turned `turn` degrees."""
    head = {"background_color": tones.sheen, "gradient_to": tones.low, "gradient_shape": "radial", "fill_dither": True,
            "border_radius": CIRCLE}
    slot = {"type": "line", "points": [[18, 50], [82, 50]], "rotate": turn,
            "style": {"stroke_color": tones.deep, "stroke_width": 1, "opacity": 80}}
    return placed(at, size, size, head, children=[group([slot])])


def steel_plate(width, height, tones=STEEL, band=30, radius=2, screws=True, window=None, at=(50, 50), tier=2):
    """A faceplate, sizes in mm: brushed steel, a hairline lit edge along the top, a rim and two screws, and a
    `window` of (width, height) mm, the theme's own card inset where the reading goes. Text cannot sit on the grain: a
    band's bright centre and its dark ends are both under a line of it. Static, so the plate goes under the wall's cache;
    the labels are not its children but siblings above the cache."""
    edge = placed([50, 0], "94%", 1, {"background_color": tones.glint, "opacity": 45})
    rim = {"background_opacity": 0, "border_width": 1, "border_color": tones.high, "border_radius": length(radius)}
    parts = [edge]
    if window:
        parts.append(placed([50, 50], length(window[0]), length(window[1]),
                            {"background_color": "surface_1", "background_opacity": 92, "border_width": 1,
                             "border_color": tones.low, "border_radius": length(1)}))
    if screws:
        inset = 100 * 2.6 / width
        parts += [screw([inset, 50], tones=tones, turn=32), screw([100 - inset, 50], tones=tones, turn=-20)]
    return plate(brushed_steel(tones, band=band, tier=tier), at=at, size=(length(width), length(height)),
                 radius=length(radius), children=[*parts, placed([50, 50], "100%", "100%", rim)])


def plate_of(material, width, height, tones=STEEL, radius=2, at=(50, 50)):
    """A plain metal plate, sizes in mm: a material on a rounded box, a lit hairline edge and a rim."""
    edge = placed([50, 0], "94%", 1, {"background_color": tones.glint, "opacity": 35})
    rim = {"background_opacity": 0, "border_width": 1, "border_color": tones.high, "border_radius": length(radius)}
    return plate(material, at=at, size=(length(width), length(height)), radius=length(radius),
                 children=[edge, placed([50, 50], "100%", "100%", rim)])


def shine(width, height, period=7000, sweep=0.28, tones=STEEL, opacity=14, at=(50, 50)):
    """A glint that crosses the plate every `period` ms for the first `sweep` of it: the light catching as the panel
    moves. A `shapes` group reading `g.uptime`, beside the card and never inside the cache (BACKDROPS.md section 2a);
    it binds no fill key. `width` and `height` are the plate's, in mm."""
    clock = f"(g.uptime % {period}) / {round_to(period * sweep, 0):g} * 150 - 25"
    lean = 100 * height * 0.5 / width   # a slant of one in two, in percent of the plate's width
    points = [[{"expr": f"{clock} + {round_to(offset)}"}, top] for offset, top in
              ((0, 0), (14, 0), (14 - lean, 100), (-lean, 100))]
    streak = {"type": "polygon", "points": points, "width": "100%", "height": "100%", "at": [50, 50],
              "style": {"fill_color": tones.glint, "opacity": opacity}}
    return {**group([streak], id="shine"), "at": list(at), "width": length(width), "height": length(height)}


def horizon_ground(horizon, tones=STEEL, tint=None, steps=8, floor_percent=85):
    """The ground half of a chrome reflection, polygons below `horizon` percent: the glare under the horizon (`glare`, or
    `tint`) darkening to the floor in `steps` strips, each one blend of `deep` over the glare, `floor_percent` at the
    bottom (stacked translucent layers drift in hue on 5-6-5 pixels, so no pixel takes more than one), a thin dark
    line under the horizon itself, where a mirror shows the edge of the world, and a lit rim at the very bottom where
    the floor bounces light back."""
    span = 100 - horizon
    shapes = [polygon([[0, horizon], [100, horizon], [100, 100], [0, 100]], tint or tones.glare)]
    for step in range(steps):
        top, bottom = horizon + span * step / steps, horizon + span * (step + 1) / steps
        shapes.append(polygon([[0, top], [100, top], [100, bottom], [0, bottom]], tones.deep,
                              round(floor_percent * (step + 0.5) / steps)))
    shapes.append(polygon([[0, horizon], [100, horizon], [100, horizon + 2.2], [0, horizon + 2.2]], tones.deep, 70))
    shapes.append(polygon([[0, 95], [100, 95], [100, 100], [0, 100]], tint or tones.sheen, 35))
    return shapes


def chrome_disc(size, tones=STEEL, horizon=46, sky="cool", ground=None, streaks=True, at=(50, 50)):
    """Polished chrome: a mirror shows its surroundings, so the top is a sky brightening to a hard horizon and the
    bottom a darker floor, with slanted bright streaks, windows. The sky is the kernel's ramp, from `sky` (a condition
    token, `cool`; `None` for a neutral one) to `glint` at the horizon; the ground is the polygons the disc's `clip`
    cuts to its circle, tinted by `ground` if given (`warn` for desert); the horizon is the one hard line no ramp can
    draw."""
    sky_style = {"clip": True, "background_color": sky or tones.high, "gradient_via": tones.glint, "gradient_via_at": horizon,
                 "gradient_to": tones.glint, "gradient_direction": "to_bottom", "fill_dither": True, "border_radius": CIRCLE}
    parts = horizon_ground(horizon, tones, ground)
    if streaks:
        parts += [polygon([[18, 0], [40, 0], [26, 100], [4, 100]], tones.glint, 14),
                  polygon([[27, 0], [31, 0], [19, 100], [15, 100]], tones.glint, 40)]
    return placed(at, length(size), length(size), sky_style, children=parts)


def chrome_bezel(size, ring, tones=STEEL, horizon=46, face=None, children=(), at=(50, 50)):
    """A bezel as `(static, dial)`: the chrome disc with its groove, which goes under the wall's cache, and the dial
    face with what it reads, a sibling above. The ground's polygons draw over the disc's own children, so the dial can
    be neither its child nor cached with it if a reading changes. `face` is the dial's class body."""
    inner = size - 2 * ring
    groove = placed([50, 50], length(inner + 1.2), length(inner + 1.2),
                    {"background_color": tones.low, "border_radius": CIRCLE})
    disc = chrome_disc(size, tones, horizon, at=(50, 50))
    disc["width"] = disc["height"] = "100%"
    dial = placed(at, length(inner), length(inner), {**(face or _surfaces.lift()), "border_radius": CIRCLE},
                  children=list(children))
    return placed(at, length(size), length(size), None, children=[disc, groove]), dial


def turned_knob(key, size, tones=STEEL, turn=135, at=(50, 50), tier=2, travel="30mm"):
    """A hi-fi knob as `(static, live)`. The static part, for the wall's cache: a shadow, a chamfered rim lit more
    strongly than its face, the turned face, a cap and a glint at the lit rim. The live part, above it: a pointer that
    turns with `key` (0-100, `turn` degrees either side of the middle), which a vertical drag turns without a jump. The
    reflections stay where the light is while the pointer turns."""
    reach = 50 * size / (size + 2.4)   # the knob's radius in percent of the node, which has room for the shadow
    extent = length(size + 2.4)
    shadow = placed([50, 53], length(size + 1.2), length(size + 1.2),
                    {"background_color": tones.deep, "opacity": 45, "border_radius": CIRCLE})
    face = placed([50, 50], length(size * 0.86), length(size * 0.86),
                  {**turned_aluminium(tones, tier=tier), "border_radius": CIRCLE})
    cap = placed([50, 50], length(size * 0.3), length(size * 0.3),
                 {"background_color": tones.low, "gradient_to": tones.high, "gradient_shape": "radial", "fill_dither": True,
                  "border_radius": CIRCLE, "border_width": 1, "border_color": tones.deep})
    pointer = {"type": "line", "points": [[50, round_to(50 - 0.5 * reach)], [50, round_to(50 - 0.92 * reach)]],
               "rotate": {"expr": f"({key} - 50) * {2 * turn / 100:g}"},
               "style": {"stroke_color": "accent", "stroke_width": "1.4mm"}}
    parts = [shadow, placed([50, 50], length(size), length(size), rim_lobe(tones, tier)), face, cap]
    if tier > 0:
        parts.append(glint([50, round_to(50 - 0.78 * reach)], length(size * 0.3), tones, opacity=60))
    static = placed(at, extent, extent, None, children=parts)
    drag = {"mode": "relative", "slop": "2mm", "zone": {"pad": "2mm"},
            "y": {"set": key, "min": 0, "max": 100, "step": 1, "direction": "to_top", "travel": travel}}
    live = placed(at, extent, extent, None, id=f"{key}_knob", drag=drag, children=[group([pointer])])
    return static, live


def edge_faces(width, height, edge, tones=STEEL, pressed=False):
    """A chamfered edge as two polygons: the top and left faces, which catch the light, as one L, and the bottom and
    right faces, which fall away, as another, mitred where they meet (one flat plane each at 45 degrees). `pressed`
    turns the key over, so the lit L is the dark one. Percent of the plate; a box with `clip` cuts them to its corners."""
    across, down = 100 * edge / width, 100 * edge / height
    lit = [[0, 0], [100, 0], [100 - across, down], [across, down], [across, 100 - down], [0, 100]]
    shade = [[100, 0], [100, 100], [0, 100], [across, 100 - down], [100 - across, 100 - down], [100 - across, down]]
    faces = [(lit, tones.glint, 70), (shade, tones.deep, 65)]
    if pressed:
        faces = [(lit, tones.deep, 65), (shade, tones.glint, 70)]
    return [polygon(points, color, opacity) for points, color, opacity in faces]


def edged_key(node_id, width, height, label, tones=STEEL, edge=1.2, radius=1.8, invert=True, action=None, at=None):
    """A bead-blasted key with a chamfer: a graphite face with a soft sheen and an even grain, so the label reads in the
    light tone, and an edge of two mitred L-shaped faces that catch the light, placed by `at` or by its parent's flow.
    A press dims the face and, with `invert`, turns the chamfer over, as a key sinks. The turned chamfer is a second pair
    of polygons, one pair shown while the key is up and one while it is held, because a look cannot change a polygon's
    colour but can change its opacity; it costs a key about a kilobyte of heap, so a keypad leaves it out."""
    up = edge_faces(width, height, edge, tones)
    down = edge_faces(width, height, edge, tones, pressed=True) if invert else []
    if invert:
        for shape in up:
            shape["style"]["while"] = [{"state": "pressed", "opacity": 0}]
        for shape in down:
            shape["style"]["opacity"] = 0
            shape["style"]["while"] = [{"state": "pressed", "opacity": 85}]
    face = {**blasted(tones, top=tones.high, bottom=tones.body), "clip": True, "border_radius": length(radius),
            "while": [{"state": "pressed", "opacity": 82}]}
    text = {"type": "label", "text": label, "at": [50, 50], "style": {"color": tones.label}}
    return placed(at, length(width), length(height), face, id=node_id, on={"tap": action or f"{node_id}.press"},
                  children=[text, *up, *down])


def pushbutton(node_id, key, size, tones=BRASS, prefix="cap", at=(50, 50), tier=2):
    """A domed pushbutton of warm metal, lit while `key` is 1: a turned rim, a domed cap, a glint toward the light, and
    a lit button a halo of the metal's own highlight and a hotter core. Returns `(nodes, classes)`: the halo and the
    button, and the two cap classes the button swaps between (`{prefix}_off`, `{prefix}_on`)."""
    classes = {f"{prefix}_off": domed_face(tones), f"{prefix}_on": domed_face(tones, lit=True)}
    halo = placed(at, length(size * 1.7), length(size * 1.7),
                  {"background_color": tones.sheen, "fill_glow": 100, "background_opacity": 50}, hidden={"expr": f"{key} < 1"})
    cap = placed([50, 50], "82%", "82%", None, **{"class": {"$": key, "then": f"{prefix}_on", "else": f"{prefix}_off"}},
                 children=[glint([38, 30], length(size * 0.4), tones, opacity=70)] if tier > 0 else [])
    rim = {**rim_lobe(tones, tier), "while": [{"state": "pressed", "opacity": 75}]}
    button = placed(at, length(size), length(size), rim, id=node_id, on={"tap": {"set": {key: {"expr": f"1 - {key}"}}}},
                    children=[cap])
    return ([halo, button] if tier > 0 else [button]), classes


def tube_level(key, node_id, width, height, tones=STEEL, at=(50, 50), tier=2):
    """A level as a column of polished metal in a groove: the liquid's ramp runs across its width, so its height never
    changes the shading; a streak runs up it and a glint rides its top, where the meniscus catches the light. Dragging
    the groove sets the value and lights the glint."""
    groove = {"background_color": tones.deep, "gradient_via": tones.low, "gradient_via_at": 50, "gradient_to": tones.deep,
              "gradient_direction": "to_right", "fill_dither": True, "border_radius": length(width / 2), "border_width": 1,
              "border_color": tones.high}
    streak = placed([30, 50], "12%", "92%", {"background_color": tones.glint, "opacity": 50, "border_radius": length(0.5)})
    cap = glint([50, 3], length(width * 0.95), tones, opacity=60)
    cap["style"]["while"] = [{"state": "dragging", "opacity": 100}]
    lit = [cap] if tier > 0 else []
    liquid = {"type": "box", "width": "fill", "height": {"expr": f"{key} * 1%"},
              "style": {**cylinder(tones), "border_radius": length(width / 2 - 0.8)}, "hidden": {"$": key, "le": 0},
              "children": [streak, *lit]}
    return {"type": "col", "id": node_id, "at": list(at), "width": length(width), "height": length(height),
            "padding": length(0.8), "justify": "end", "style": groove,
            "drag": {"y": {"set": key, "min": 0, "max": 100, "direction": "to_top"}}, "children": [liquid]}
