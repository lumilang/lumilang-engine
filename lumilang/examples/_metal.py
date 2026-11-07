"""Metal finishes for LumiLang's fill kernel: how a faceplate and a turned knob read as metal. @req UI-131

A finish is a few boxes, not a picture. The kernel paints one ramp and one mark per node, so each finish is the smallest
stack that carries the cue the eye uses to call a surface metal, and every edge of it is a slope, not a cut:

- brushed steel: the grain runs along the plate and the highlight is stretched across it, a band (`brushed_steel`), finely
  hashed rows for the grooves, a glint that crosses it as a feathered lobe (`shine`) and stops under a reading window
- turned aluminium: a lobe of light that fades round the lathe's circle, the one lobe the kernel's seamless conic gives,
  a rim that steps to the face through a ring of half the contrast, a cap seated in a soft shadow (`turned_knob`)

Every colour is a theme token. A finish is a ladder of tones (`Tones`), dark to bright, one ladder a theme (`ladder`):
the neutral tokens reverse between the dark and the light theme, so each theme draws the ladder made for it. `tier` 1 is
what an esp32c3 draws (ramps, grain and glow, no conic and no mark): a finish keeps its shape and loses its texture.
`tier` 0 is a 1-bit panel's: no glow and no accent.
"""
from collections import namedtuple

from _surfaces import CIRCLE, group, plate, round_to
from _values import calc  # noqa: E402

# dark to bright, in the theme the ladder is made for. `scratch` is the grooves' tone. The neutral tokens reverse between
# themes, so a document is drawn from the ladder of the theme it is sent with (`ladder`); a dark ladder in the light theme
# is the same metal in negative.
Tones = namedtuple("Tones", "deep low body high sheen glint scratch")
LADDERS = {
    ("steel", "dark"): Tones("bg", "surface-1", "surface-3", "outline", "muted", "fg", "fg"),
    ("steel", "light"): Tones("muted", "outline", "surface-3", "surface-2", "surface-1", "surface-1", "muted"),
    # a front panel of anodised metal: dark in the dark theme, so the print on it is light, and pale silver in the light
    # theme, where the print is dark and the whole panel stays a step or two from white so the print holds its contrast;
    # a band of light a step or two above the metal, never as bright as the ink
    ("graphite", "dark"): Tones("bg", "bg", "surface-1", "surface-2", "surface-3", "muted", "muted"),
    ("graphite", "light"): Tones("outline", "surface-3", "surface-2", "surface-1", "surface-1", "surface-1", "outline"),
}
STEEL = LADDERS["steel", "dark"]


def ladder(metal="steel", mode="dark"):
    """The tones of `metal` (`steel`, `graphite`) for a `dark` or `light` theme."""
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


# ---------------------------------------------------------------- materials ------------------------------------
# Each returns a class body for one node.

def brushed_steel(tones=STEEL, band=30, depth=6, grain=4, seed=7, tier=2):
    """Anisotropic brushed metal. The grooves run along the plate, so they scatter light across it and the highlight is
    a band stretched across the grain: a three-stop ramp along the plate, brightest at `band` percent (light from
    the left is 20-35), under rows of a hashed intensity, the grooves that catch it. Tier 1 keeps the band only."""
    style = {"background-color": tones.body, "gradient-via": tones.sheen, "gradient-via-at": band,
             "gradient-to": tones.low, "gradient-direction": "to-right", "fill-dither": True, "fill-grain": grain,
             "fill-seed": seed}
    if tier > 1:
        style.update(**{"fill-pattern": "streaks"}, **{"fill-color": tones.scratch}, **{"fill-pitch": 2}, **{"fill-level": depth}, **{"fill-angle": 0})
    return style


def turned_aluminium(tones=STEEL, grooves=3, tier=2):
    """Turned metal: the light is one lobe, brightest at twelve o'clock and falling to `low` at six; near and far are
    the same tone, so the turn closes with no seam. Pitch-2 grooves ring it. The reflection stays where the light is,
    so a knob's pointer turns and its lobe does not. Tier 1 is a vertical ramp: the lobe's profile, not its turn."""
    if tier < 2:
        return {"background-color": tones.sheen, "gradient-to": tones.low, "gradient-direction": "to-bottom",
                "fill-dither": True}
    return {"background-color": tones.sheen, "gradient-via": tones.body, "gradient-via-at": 50, "gradient-to": tones.sheen,
            "gradient-shape": "conic", "fill-dither": True, "fill-pattern": "rings", "fill-color": tones.glint,
            "fill-alpha": grooves, "fill-pitch": 2, "fill-level": 50, "fill-jitter": 100}


def rim_lobe(tones=STEEL, tier=2, near=None, far=None, opacity=100):
    """A turned rim: the knob's lobe, bright at the top where `near` is and dark at the bottom, `far`; at full contrast
    by default. A knob steps from its rim to its face through a ring of this at half contrast, so the change is a
    slope. Tier 1 is a vertical ramp."""
    near, far = near or tones.glint, far or tones.deep
    style = {"background-color": near, "gradient-to": far, "gradient-direction": "to-bottom", "fill-dither": True,
             "border-radius": CIRCLE}
    if tier > 1:
        style.update(**{"gradient-via": far}, **{"gradient-via-at": 50}, **{"gradient-to": near}, **{"gradient-shape": "conic"})
        del style["gradient-direction"]
    if opacity < 100:
        style["background-opacity"] = opacity
    return style


# ---------------------------------------------------------------- parts ----------------------------------------

def glint(at, size, tones=STEEL, opacity=80, **more):
    """A soft specular spot: a flat tone whose alpha falls to nothing at the box's edge (`fill-glow`), no rim. It
    draws on every chip, the esp32c3 included."""
    return placed(at, size, size, {"background-color": tones.glint, "fill-glow": 100, "background-opacity": opacity},
                  **more)


def screw(at, size="2.6mm", tones=STEEL, turn=32, tier=2):
    """A slotted screw head: a domed disc, a lit spot toward the light, and a slot cut into it, the slot a dark line
    with a lit ledge below it (the wall that faces the light), both turned `turn` degrees."""
    head = {"background-color": tones.sheen, "gradient-to": tones.low, "gradient-shape": "radial", "fill-dither": True,
            "border-radius": CIRCLE}
    cut = {"type": "line", "points": [[20, 50], [80, 50]], "rotate": turn,
           "style": {"stroke-color": tones.deep, "stroke-width": 1, "opacity": 85}}
    ledge = {"type": "line", "points": [[22, 58], [78, 58]], "rotate": turn,
           "style": {"stroke-color": tones.glint, "stroke-width": 1, "opacity": 40}}
    spot = [glint([36, 32], length(float(size[:-2]) * 0.55), tones, opacity=55)] if tier > 0 else []
    return placed(at, size, size, head, children=[*spot, group([ledge, cut])])


def scale_ticks(count, start, sweep, inner, outer, color="fg", major=5, opacity=70):
    """The scale round a dial as one `shapes` group: `count` ticks over `sweep` degrees from `start` (clockwise from
    twelve), from `inner` to `outer` percent of the box's half, every `major`th one longer and stronger."""
    ticks = []
    for step in range(count):
        long = step % major == 0
        reach = outer + (3 if long else 0)
        ticks.append({"type": "line", "points": [[50, round_to(50 - inner / 2)], [50, round_to(50 - reach / 2)]],
                      "rotate": round_to(start + sweep * step / (count - 1)),
                      "style": {"stroke-color": color, "stroke-width": 1, "opacity": 100 if long else opacity}})
    return group(ticks)


PIXEL = 0.17   # mm: one pixel at the 150 dpi the examples are drawn for
GLASS_INSET = 1.2   # mm: how far the glass sits inside its bezel


def window_bezel(width, height, tones=STEEL, ring="surface-2", at=(50, 50), radius=1.2):
    """The cut a reading window is set in, in mm, for the cache: a frame a step off the plate, a dark lip along its top
    and left, where the cut shades the light, and a lit one along its lower and right edges, which face it."""
    whole_width, whole_height = width + 3 * PIXEL, height + 3 * PIXEL
    span = lambda extra: (length(width + extra), length(height + extra))
    shift = lambda dx, dy: [round_to(50 + 100 * dx / whole_width), round_to(50 + 100 * dy / whole_height)]
    parts = [placed(shift(PIXEL, PIXEL), *span(PIXEL), {"background-color": tones.glint, "background-opacity": 60,
                                                        "border-radius": length(radius)}),
             placed(shift(-PIXEL, -PIXEL), *span(PIXEL), {"background-color": tones.deep, "background-opacity": 90,
                                                          "border-radius": length(radius)}),
             placed([50, 50], *span(0), {"background-color": ring, "border-radius": length(radius)})]
    return placed(at, length(whole_width), length(whole_height), None, children=parts)


def glare(opacity=10, tones=STEEL, left=14, width=10, lean=14):
    """One soft diagonal strip of light on the glass, in percent of the pane: feathered strips from the upper left, its
    foot leaning to the left, so it keeps to the pane's left third and never crosses a reading in its middle."""
    edges = [left + width * step / len(FEATHER) for step in range(len(FEATHER) + 1)]
    return feathered(edges, lean, tones.glint, opacity)


def reading_window(width, height, tones=STEEL, pane="bg", gloss="surface-3", gloss_opacity=55, at=(50, 50), inset=GLASS_INSET):
    """A reading window's glass in mm, to sit in a `window_bezel` of the same size: a flat pane `inset` mm inside it, a
    sheen over its upper part that is lighter at the top and falls to the pane's own tone halfway down (`gloss`
    at `gloss_opacity` per cent), and one glare strip. It is above the plate's light, so a glint never crosses the
    reading; the readings go in after it, above the sheen. The sheen and the glare are siblings of the text, so the
    ground the text is graded against is the flat pane."""
    sheen = placed([50, 27], "100%", "54%", {"background-color": gloss, "gradient-to": pane, "gradient-direction": "to-bottom",
                                            "fill-dither": True, "background-opacity": gloss_opacity,
                                            "border-radius": length(0.6)})
    body = {"background-color": pane, "border-radius": length(0.6)}
    return placed(at, length(width - 2 * inset), length(height - 2 * inset), body,
                  children=[sheen, *glare(tones=tones)])


def steel_plate(width, height, tones=STEEL, band=30, radius=2, screws=True, at=(50, 50), tier=2):
    """A faceplate, sizes in mm: brushed steel, a hairline lit edge along the top, a rim and two screws. Text cannot sit on
    the grain: a band's bright centre and its dark ends are both under a line of it, so the reading goes in a
    `reading_window` above the plate and its glint. Static, so the plate goes under the wall's cache."""
    edge = placed([50, 0], "94%", 1, {"background-color": tones.glint, "opacity": 45})
    rim = {"background-opacity": 0, "border-width": 1, "border-color": tones.high, "border-radius": length(radius)}
    parts = [edge]
    if screws:
        inset = round_to(100 * 2.6 / width)
        parts += [screw([inset, 50], tones=tones, turn=32, tier=tier), screw([100 - inset, 50], tones=tones, turn=-20, tier=tier)]
    return plate(brushed_steel(tones, band=band, tier=tier), at=at, size=(length(width), length(height)),
                 radius=length(radius), children=[*parts, placed([50, 50], "100%", "100%", rim)])


FEATHER = (0.2, 0.6, 1.0, 0.6, 0.2)   # a lobe's profile, edge to edge: no step is more than 40 % of the peak


def feathered(edges, lean, color, opacity):
    """A band of light as `len(FEATHER)` strips side by side, brightest in the middle: `edges` are the x, in percent, of
    the `len(FEATHER) + 1` strip boundaries along the top (numbers, or expression text), and each strip leans `lean`
    percent to the left by its foot. One blend a pixel, so no hue drift, and no strip is more than 40 % of the peak above
    its neighbour: a lobe, not a parallelogram."""
    def at(x, shift=0):
        if isinstance(x, str):
            return calc(f"{x}-{round_to(shift)}" if shift else x)
        return round_to(x - shift)
    return [{"type": "polygon", "width": "100%", "height": "100%", "at": [50, 50],
             "points": [[at(left), 0], [at(right), 0], [at(right, lean), 100], [at(left, lean), 100]],
             "style": {"fill-color": color, "opacity": max(1, round(opacity * weight))}}
            for left, right, weight in zip(edges, edges[1:], FEATHER)]


def shine(width, height, period=7000, sweep=0.28, tones=STEEL, opacity=14, at=(50, 50)):
    """A glint that crosses the plate every `period` ms for the first `sweep` of it: the light catching as the panel
    moves. A lobe feathered to nothing at both edges (`feathered`), over the plate and under whatever has its own
    light, a reading window; a `shapes` group reading `g.uptime`, beside the card and never inside the cache
    (BACKDROPS.md section 2a); it binds no fill key. `width` and `height` are the plate's, in mm. Its cost is the area of
    the strips' boxes, a frame at a time while it moves, so it belongs on a plate and not on a whole page."""
    clock = f"(g.uptime%{period})*{round_to(150 / (period * sweep), 4):g}-25"
    lean = 100 * height * 0.2 / width   # a slant of one in five, in percent of the plate's width
    reach = 30   # the lobe's width in percent of the plate's
    edges = [f"{clock}+{round_to(reach * step / len(FEATHER))}" for step in range(len(FEATHER) + 1)]
    return {**group(feathered(edges, lean, tones.glint, opacity), id="shine"), "at": list(at),
            "width": length(width), "height": length(height)}


def dished_cap(size, tones=STEEL, at=(50, 50)):
    """The knob's centre as a dish cut in the face, lit from the upper left: the wall is dark where the light is blocked
    (the upper left) and lit where it faces it, a vertical ramp under a 1 px lip, and the floor is a flat disc a
    step in from it. No halo and no spot: a cap that is a flat piece, not a ball in a pit."""
    wall = placed(at, length(size), length(size),
                  {"background-color": tones.low, "gradient-to": tones.sheen, "gradient-direction": "to-bottom",
                   "fill-dither": True, "border-radius": CIRCLE, "border-width": 1, "border-color": tones.body})
    floor = placed(at, length(size * 0.74), length(size * 0.74),
                   {"background-color": tones.body, "gradient-to": tones.sheen, "gradient-direction": "to-bottom",
                    "fill-dither": True, "border-radius": CIRCLE})
    return [wall, floor]


def turned_knob(key, size, tones=STEEL, turn=135, at=(50, 50), tier=2, travel="30mm"):
    """A hi-fi knob as `(static, live)`. The static part, for the wall's cache: a shadow, a chamfered rim lit more
    strongly than its face, the turned face, a cap and a glint at the lit rim. The live part, above it: a pointer that
    turns with `key` (0-100, `turn` degrees either side of the middle), which a vertical drag turns without a jump. The
    reflections stay where the light is while the pointer turns."""
    reach = 50 * size / (size + 2.4)   # the knob's radius in percent of the node, which has room for the shadow
    extent = length(size + 2.4)
    shadow = placed([52, 54], length(size + 1.2), length(size + 1.2),
                    {"background-color": tones.deep, "opacity": 45, "border-radius": CIRCLE})
    face = placed([50, 50], length(size * 0.84), length(size * 0.84),
                  {**turned_aluminium(tones, tier=tier), "border-radius": CIRCLE})
    slope = placed([50, 50], length(size * 0.92), length(size * 0.92),
                   rim_lobe(tones, tier, tones.sheen, tones.body, 50))
    cap = dished_cap(size * 0.34, tones)
    pointer = {"type": "line", "points": [[50, round_to(50 - 0.5 * reach)], [50, round_to(50 - 0.92 * reach)]],
               "rotate": calc(f"({key} - 50) * {2 * turn / 100:g}"),
               "style": {"stroke-color": "accent", "stroke-width": "1.4mm"}}
    parts = [shadow, placed([50, 50], length(size), length(size), rim_lobe(tones, tier)), slope, face, *cap]
    if tier > 0:
        parts.append(glint([50, round_to(50 - 0.78 * reach)], length(size * 0.3), tones, opacity=60))
    static = placed(at, extent, extent, None, children=parts)
    drag = {"mode": "relative", "slop": "2mm", "zone": {"pad": "2mm"},
            "y": {"set": key, "min": 0, "max": 100, "step": 1, "direction": "to-top", "travel": travel}}
    live = placed(at, extent, extent, None, id=f"{key}_knob", drag=drag, children=[group([pointer])])
    return static, live


