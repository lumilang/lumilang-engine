#!/usr/bin/env python3
"""The street answers: a lamp over a table, and the windows opposite that do as it does.

Every shape is a plane one light falls on: straw and ochre by the lamp, sea green by the moon, ink by neither. The room is
measured in metres and seen by one camera, so the lamp's height alone places every edge of its light: the bright middle, the
light, and the half shade that widens with the way it has come. What a thing is made of is drawn in ink and so shows only where
a light falls: planks, boards, tiles, print.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import _common  # noqa: E402

COLOURS = {
    "ink": "#0a1512", "sky": "#1d5a55", "hill": "#17463f", "far": "#143c38", "mid": "#10302e", "near": "#0d2523", "pane": "#081a18", "moonlit": "#86bfa9",
    "moon": "#eef3dc", "table_moon": "#3f8a7d", "faint": "#1c4540", "page_moon": "#a9d3bf", "fold_moon": "#74a894",
    "wall": "#b9782c", "wall_half": "#5f4620", "top": "#f2c14e", "top_half": "#8f7a35", "core": "#ffe08a", "paper": "#fff6d8", "fold": "#f5dfa0",
    "frame": "#f2b04a", "glow": "#fff7d6", "coffee": "#6b3a1c", "shade": "#f09aa6", "shade_dark": "#b0566e", "shade_out": "#3a6a64", "shade_out_dark": "#24504b",
    "honey": "#f9d06a", "amber": "#e9a53c", "cream": "#fbe9b4", "blind": "#1f4c46", "screen_a": "#c9f0e4", "screen_b": "#8fd0bd",
}
HEIGHT = 480

# ---- the room, metres; the camera's focal length and horizon, pixels
FOCAL, HORIZON, EYE = 520.0, 175.0, 1.35
WALL, LAMP_Z = 2.0, 1.35
TABLE_TOP, TABLE_RADIUS, SILL = 0.74, 0.70, 0.80
SPREAD = 2.5                              # tangent of the light's half angle
SOFT = 1.16                               # the bulb is no point: its half shade reaches this much further
CORE = 128                                # the brightness, level x height / distance cubed, where the inner step ends
RIM_LOW, RIM_HIGH, SHADE = 374.0, 136.0, 77      # the shade's rim at 0 and at 100, and half its width, pixels
RISE = (RIM_LOW - RIM_HIGH) / 100
BULB_LOW = EYE - (RIM_LOW - HORIZON) * LAMP_Z / FOCAL + 0.05
BULB_RISE = RISE * LAMP_Z / FOCAL
WALL_SCALE = FOCAL / WALL
TABLE_DROP = FOCAL * (EYE - TABLE_TOP)

# The figures of thermostat_glass, Hanken Grotesk Medium (SIL Open Font License 1.1), each in 224 x 330 and cut to lines no
# more than 0.2 px off; the per cent sign, 324 wide, is drawn to match.
FIGURES = [
    "M113 308 L131 306 L153 299 L180 274 L198 231 L205 165 L198 99 L180 56 L153 31 L130 24 L112 22 L93 24 L70 32 L57 40 L43"
    " 57 L25 100 L19 165 L25 230 L43 273 L58 290 L71 298 L94 306ZM113 271 L90 265 L72 244 L62 212 L59 166 L62 119 L71 87 "
    "L89 66 L112 60 L134 66 L152 86 L162 117 L165 166 L162 213 L152 245 L134 265Z",
    "M114 305 L153 305 L153 26 L114 26 L113 56 L102 68 L42 70 L42 101 L126 101 L114 82Z",
    "M18 274 L18 305 L206 305 L206 269 L60 269 L50 283 L96 255 L136 223 L169 186 L186 153 L195 118 L192 85 L178 55 L154 34 "
    "L122 24 L82 27 L54 41 L31 68 L21 91 L17 122 L56 125 L60 96 L71 77 L89 65 L109 61 L130 65 L147 77 L156 97 L157 120 L146"
    " 153 L119 191 L82 225Z",
    "M110 308 L151 302 L183 284 L204 257 L211 222 L208 200 L196 179 L178 164 L152 154 L176 140 L192 117 L195 92 L187 62 "
    "L175 47 L155 32 L134 25 L111 23 L75 29 L47 45 L29 71 L22 103 L60 105 L62 90 L69 77 L81 67 L96 62 L123 61 L145 73 L156 "
    "95 L152 118 L145 128 L132 137 L95 143 L95 174 L135 178 L162 193 L169 205 L172 217 L166 245 L156 258 L140 266 L120 271 "
    "L97 270 L78 264 L60 251 L51 236 L48 217 L9 219 L16 256 L37 284 L68 302Z",
    "M135 305 L174 305 L174 239 L219 239 L219 202 L174 202 L174 26 L139 26 L5 208 L5 239 L135 239ZM37 216 L140 72 L135 68 "
    "L135 202 L35 202Z",
    "M111 309 L151 301 L168 291 L186 274 L200 253 L207 235 L210 216 L208 190 L201 167 L184 143 L166 128 L144 118 L118 115 "
    "L93 119 L71 130 L52 147 L64 149 L83 46 L62 63 L198 63 L198 26 L48 26 L21 171 L59 181 L73 165 L88 156 L106 152 L125 153"
    " L152 166 L161 177 L167 194 L168 221 L160 243 L145 260 L123 270 L98 270 L75 260 L59 242 L51 219 L13 226 L25 259 L46 "
    "286 L76 303Z",
    "M150 26 L106 26 L16 173 L8 198 L8 227 L15 252 L32 277 L56 296 L86 307 L113 309 L144 302 L171 286 L191 263 L202 234 "
    "L204 208 L197 178 L181 152 L153 131 L124 122 L105 121 L88 125 L75 131 L80 137ZM106 155 L129 159 L147 172 L159 190 L164"
    " 213 L159 236 L147 255 L129 267 L106 271 L83 267 L64 255 L52 237 L47 214 L52 190 L64 171 L83 159Z",
    "M39 305 L83 305 L212 56 L212 26 L11 26 L11 63 L184 63 L173 48Z",
    "M112 309 L155 302 L185 284 L205 255 L211 224 L208 201 L199 181 L185 165 L166 153 L184 138 L195 117 L197 93 L190 67 "
    "L179 50 L159 35 L134 25 L112 23 L86 27 L66 34 L46 50 L34 67 L27 93 L29 117 L40 138 L58 153 L39 165 L25 181 L16 201 L13"
    " 224 L19 255 L39 284 L69 302ZM112 271 L86 267 L67 256 L55 239 L52 220 L56 199 L69 182 L88 172 L112 169 L136 173 L155 "
    "183 L168 199 L172 220 L169 239 L157 256 L139 267ZM113 142 L94 139 L79 131 L69 118 L66 104 L69 86 L78 73 L92 64 L109 60"
    " L128 62 L143 70 L154 82 L158 99 L156 116 L147 129 L131 139Z",
    "M67 305 L112 305 L201 159 L209 133 L209 104 L202 80 L186 54 L161 35 L132 25 L105 23 L74 30 L47 46 L27 69 L15 97 L13 "
    "123 L20 153 L36 179 L64 200 L93 209 L129 206 L142 200 L137 194ZM112 176 L89 172 L70 159 L58 141 L53 118 L58 95 L70 76 "
    "L89 64 L112 60 L135 64 L153 76 L165 94 L170 117 L165 141 L153 160 L135 172Z"]
PER_CENT = (
    "M70 22 L93 28 L111 43 L123 66 L128 94 L123 122 L111 145 L93 160 L70 166 L47 160 L29 145 L17 122 L12 94 L17 66 L29 43 "
    "L47 28ZM70 56 L61 59 L53 67 L46 94 L53 121 L61 129 L70 132 L79 129 L87 121 L94 94 L87 67 L79 59ZM254 164 L277 170 L295"
    " 185 L307 208 L312 236 L307 264 L295 287 L277 302 L254 308 L231 302 L213 287 L201 264 L196 236 L201 208 L213 185 L231 "
    "170ZM254 198 L245 201 L237 209 L230 236 L237 263 L245 271 L254 274 L263 271 L271 263 L278 236 L271 209 L263 201ZM82 "
    "305 L122 305 L242 25 L202 25Z")

# ---- the street: x, y, width, height, the level it joins at (-1: up anyway), its voice, its light, what stands in it
WIDE = {
    "size": (800, 480), "dpi": 133, "lamp": 188, "window": (292, 756, 14, 318), "post": 566,
    "near": (292, 433, 452), "moon": (674, 62), "hill": (440, 250), "globe": 724, "lantern": (668, 170),
    "houses": [("far", 540, 36, 192, 14, "side", 0), ("far", 582, 40, 172, 24, "gable", 0), ("far", 640, 42, 158, 14, "side", 0), ("far", 698, 40, 178, 26, "gable", 0),
               ("mid", 462, 86, 214, 36, "side", 0.68), ("mid", 568, 62, 236, 42, "gable", 0), ("mid", 630, 86, 222, 36, "side", 0.17), ("mid", 722, 66, 242, 42, "gable", 0)],
    "windows": {
        "hill": [(594, 161, 16, 20, 14, "quick", "cream")],
        "left": [(476, 228, 20, 30, 32, "quick", "cream"), (514, 228, 20, 30, 60, "over", "honey"), (476, 276, 20, 30, 22, "slow", "amber"),
                 (514, 276, 20, 30, 82, "quick", "cream")],
        "right": [(590, 214, 18, 20, 46, "quick", "amber"), (590, 256, 20, 30, 8, "quick", "cream"),
                  (644, 236, 20, 30, 0, "television", ""), (678, 236, 20, 30, 26, "quick", "honey"), (644, 284, 20, 28, 56, "late", "cream"),
                  (678, 284, 20, 28, 88, "quick", "amber")],
        "near": [(321, 34, 88, 58, -1, "quick", "honey", "plant"), (313, 122, 34, 52, 64, "slow", "amber"), (376, 122, 34, 52, 36, "over", "cream"), (313, 206, 30, 96, 50, "late", "honey"),
                 (364, 206, 56, 52, 18, "quick", "amber", "books")]},
    "cup": (0.52, 1.50), "book": (0.27, 1.15), "chair": True, "figures": 22,
}
SQUARE = {
    "size": (480, 480), "dpi": 170, "lamp": 112, "window": (204, 480, 14, 318), "post": 340,
    "near": (204, 312, 326), "moon": (428, 60), "hill": (330, 252), "globe": 446, "lantern": (426, 168),
    "houses": [("far", 392, 42, 156, 14, "side", 0), ("far", 440, 40, 172, 24, "gable", 0),
               ("mid", 350, 80, 216, 34, "side", 0.2), ("mid", 436, 80, 244, 40, "gable", 0)],
    "windows": {
        "hill": [(406, 160, 16, 20, 14, "quick", "cream"), (452, 170, 16, 20, 58, "slow", "amber")],
        "right": [(362, 230, 20, 30, 0, "television", ""), (396, 230, 20, 30, 26, "quick", "honey"), (362, 278, 20, 30, 50, "late", "cream"),
                  (396, 278, 20, 30, 84, "slow", "amber"), (446, 242, 24, 28, 38, "quick", "cream")],
        "near": [(216, 34, 84, 58, -1, "quick", "honey", "plant"), (216, 122, 32, 52, 64, "slow", "amber"), (268, 122, 32, 52, 32, "over", "cream"), (216, 206, 30, 96, 46, "late", "honey"),
                 (262, 206, 38, 52, 8, "quick", "amber", "books")]},
    "cup": (0.42, 1.46), "book": (0.24, 1.15), "chair": False, "figures": 22,
}
plan = WIDE
sheet = HEIGHT              # the height of the group being written; the table's is deeper, or the middle of its light would be held at the edge


# ---- writing shapes in panel pixels
def number(value, digits=2):
    if isinstance(value, str): return value
    text = f"{value:.{digits}f}".rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


def place(value, side):
    """A pixel position, written or computed, as a share of `side`."""
    return "{(%s)/%s}" % (value, number(side / 100)) if isinstance(value, str) else round(value * 100 / side, 2)


def width(): return plan["size"][0]
def size(value): return "{%s}" % value if isinstance(value, str) else max(1, round(value))
def plus(one, two): return f"{number(one)}+{number(two)}" if isinstance(one, str) or isinstance(two, str) else one + two
def half(value): return f"({value})/2" if isinstance(value, str) else value / 2
def when(condition): return {"hidden": "{%s}" % condition}


def box(paint, left, top, wide, tall, **more):
    return {"type": "box", "class": paint, "width": size(wide), "height": size(tall),
            "at": {"x": place(plus(left, half(wide)), width()), "y": place(plus(top, half(tall)), sheet)}, **more}


def polygon(paint, *corners, **more):
    return {"type": "polygon", "class": paint, "width": "100%", "height": "100%", "points": [[place(x, width()), place(y, sheet)] for x, y in corners], **more}


def path(paint, outline, wide, tall, x, y, **more):
    return {"type": "path", "class": paint, "d": outline, "width": size(wide), "height": size(tall), "at": {"x": place(x, width()), "y": place(y, sheet)}, **more}


def curve(paint, points, **more):
    """A filled outline through exact points; a polygon's corners fall on whole pixels, a path's do not."""
    left, top = (math.floor(min(p[axis] for p in points)) for axis in (0, 1))
    wide, tall = (math.ceil(max(p[axis] for p in points)) - low for axis, low in ((0, left), (1, top)))
    wide, tall = wide + wide % 2, tall + tall % 2      # an odd side would centre between two pixels
    outline = "M" + " L".join(f"{number(x - left, 1)} {number(y - top, 1)}" for x, y in points) + " Z"
    return {**path(paint, outline, wide, tall, left + wide / 2, top + tall / 2, **more), "view": [0, 0, wide, tall]}


def group(ident, children, binding=None):
    return {"type": "shapes", "id": ident, "width": "100%", "height": "100%", **({"binding": binding} if binding else {}), "children": children}


def on_a_deeper_sheet(build):
    global sheet
    sheet = 640
    shapes = {**build(), "height": sheet, "at": [50, round(sheet * 50 / HEIGHT, 2)]}
    sheet = HEIGHT
    return shapes


def eased(expression, duration, timing="ease-out"): return {"expr": expression, "ease": {"timing-function": timing, "duration": duration}}


def cut(outline, by):
    """An outline cut by a convex one, clockwise on the glass."""
    for (ax, ay), (bx, by_) in zip(by, by[1:] + by[:1]):
        side = lambda p, ax=ax, ay=ay, bx=bx, by_=by_: (bx - ax) * (p[1] - ay) - (by_ - ay) * (p[0] - ax)
        kept = []
        for one, two in zip(outline, outline[1:] + outline[:1]):
            if side(one) >= 0: kept.append(one)
            if (side(one) >= 0) != (side(two) >= 0):
                share = side(one) / (side(one) - side(two))
                kept.append(tuple(a + share * (b - a) for a, b in zip(one, two)))
        outline = kept
    return outline


def glass(): return [(0, 0), (width(), 0), (width(), HEIGHT), (0, HEIGHT)]


DISC = "M0 50 C0 22.39 22.39 0 50 0 C77.61 0 100 22.39 100 50 C100 77.61 77.61 100 50 100 C22.39 100 0 77.61 0 50 Z"
OFF = when("l<=0")
LIFTED = "min(100,level+nod*9)"            # a nod is a small pull: lamp, light and street go with it
LIGHT = {"l": eased(LIFTED, 900, "ease-in-out")}                      # lands under a finger, travels on a tap
GLOBE_LIGHT = {"t": eased("globe", 380)}
HANDLED = {**LIGHT, "say": eased("held-nod", 420, "overshoot")}      # a hand weighs on it, a nod lifts it


# ---- the street
def house(tone, left, wide, eave, rise, roof, chimney):
    foot = plan["window"][3]
    shapes = [box(tone, left, eave, min(left + wide, plan["window"][1]) - left, foot - eave)]
    if roof == "side":
        shapes.append(polygon("moonlit", (left - 3, eave), (left + rise / 2, eave - rise), (left + wide - rise / 2, eave - rise), (left + wide + 3, eave)))
        for course in range(1, 3 if rise > 20 else 2):       # its tiles, where the moon shows them
            share = course / (3 if rise > 20 else 2)
            inset = (rise / 2 + 3) * share - 3
            shapes.append(box("sky", left + inset, round(eave - rise * share), wide - 2 * inset, 1))
        if chimney:                       # and the shadow it throws down the roof
            x, slant = left + wide * chimney, rise * 0.45
            shapes += [polygon(tone, (x, eave - slant), (x + 12, eave - slant), (x - slant + 12, eave), (x - slant, eave)),
                       box(tone, x, eave - rise - 13, 12, rise * 0.55 + 13), box("moonlit", x + 9, eave - rise - 13, 3, rise * 0.55 + 13)]
        return shapes
    steps, right = 2 if tone == "far" else 3, left + wide             # a stepped gable, the moon on each tread
    tread, riser, limit = round(wide / 2 / (steps + 0.7)), (rise + 8) / steps, plan["window"][1]
    for step in range(steps):
        one, two, top = left + step * tread, right - step * tread, eave - (step + 1) * riser
        shapes.append(box(tone, one, round(top), min(two, limit) - one, round(riser) + 1))
        reach = two - one if step == steps - 1 else tread
        if two - reach < limit: shapes.append(box("moonlit", two - reach, round(top) - 3, min(limit, two + 1) - two + reach, 3))
        if step and two <= limit and tone != "far": shapes.append(box("moonlit", two - 1, round(top) - 3, 2, round(riser) + 1))
    return shapes


# The score. Both groups read g.uptime, so they ease their names even under a finger; the room's groups land with it.
SCORE = {
    "quick": eased(LIFTED, 380),                            # does as you do, a breath later
    "touch": eased("held", 240),                                   # the friend feels your hand on the lamp
    "slow": eased("level", 1700),
    "late": eased("level", 1100, "ease-in-out"),                   # starts over at each step of yours: it moves once you've stopped
    "lantern": eased("globe", 1100, "step-end"),
}
STARTLED = {
    "before": eased("level", 1300),
    "nerves": eased("level-before>40&&g.uptime>=0?1:0", 2000),      # your hand was quicker than the street; it takes a while to forget
}
VOICES = {"over": "clamp(quick+0.6*(quick-slow),0,112)"}           # goes past you and comes back
THINGS = {       # outline, width, height and place in the window
    "plant": ("M34 100 L30 66 L70 66 L66 100 Z M50 68 C14 60 6 26 14 8 C34 18 48 38 50 60 C54 30 68 6 90 0 C96 34 80 58 50 68 Z", 0.15, 0.34, 0.29),
    "books": ("M0 0 L20 0 L20 100 L0 100 Z M24 18 L42 18 L42 100 L24 100 Z M46 6 L62 6 L62 100 L46 100 Z M66 24 L82 16 L100 96 L84 100 Z", 0.24, 0.26, 0.7),
}


def answer(order, x, y, wide, tall, joins, voice, tone, thing=None):
    """One window: its lamp hangs as high as its voice says, and lights what is under it."""
    if voice == "television": return [box("{wrap(floor(g.uptime/200)*7,10)<4?'screen_a':'screen_b'}", x, y + tall * 0.35, wide, tall * 0.65)], []
    voice = VOICES.get(voice, voice)
    centre, foot, across = x + wide / 2, y + tall, width() / 100
    level = "(max(quick,26)-touch*8)" if joins < 0 else f"{voice}*min(1,({voice}-{joins})/9)"
    dark = {} if joins < 0 else when(f"{voice}<={joins}")
    pixel = 1 / (tall * 0.0058)                  # so much level lifts this lamp one pixel; less would only repaint it
    level = f"floor({level}*{number(1 / pixel, 3)}+{number(order * 0.37 % 1)})"
    if wide > 12:
        rim, slope, hang, climb = max(3.5, wide * 0.17), 1.35, tall * 0.14, 1        # the rim stands hang + climb x level over the sill
        reach = number(wide / 2 / across) if wide < 24 else f"min({number(wide / 2 / across)},{number((rim + hang * slope) / across)}+{number(climb * slope / across, 4)}*{level})"
        edge = f"{{{number(foot / 4.8)}-max(0,{number((hang - (wide / 2 - rim) / slope) / 4.8)}+{number(climb / 4.8, 4)}*{level})}}"
        hangs = lambda up=0: f"{{{number((foot - hang - up) / 4.8)}-{number(climb / 4.8, 4)}*{level}}}"
        middle, low = number(centre / across), place(foot, HEIGHT)
        side = lambda sign: f"{{{middle}{sign}{reach}}}" if wide >= 24 else px(centre + (wide if sign == '+' else -wide) / 2)
        whole = lambda paint, points: {"type": "polygon", "class": paint, "width": "100%", "height": "100%", "points": points, **dark}
        px = lambda value: place(value, width())
        shapes = [whole(tone, [[px(centre - rim), hangs()], [px(centre + rim), hangs()], [side("+"), edge], [side("+"), low],
                               [side("-"), low], [side("-"), edge]])]
        if thing:
            outline, share, high, along = THINGS[thing]
            shapes.append(path("pane", outline, wide * share, tall * high, x + wide * along, foot - tall * high / 2, **dark))
        shapes.append(whole("shade", [[px(centre - rim * 0.3), hangs(rim)], [px(centre + rim * 0.3), hangs(rim)], [px(centre + rim), hangs()], [px(centre - rim), hangs()]]))
    else:
        lit = f"min({number(tall * 0.3)}+{level},{tall})"
        shapes = [box(tone, x, f"{number(foot)}-{lit}", wide, lit, **dark)]
    left, right = plan["window"][:2]
    timid = round(0.09 + 0.2 * (centre - left) / (right - left) + 0.02 * (order // 5 % 2), 3)      # the blinds fall from your side of the street to the far one
    drop = f"{number(tall * 0.62 if joins < 0 else tall - 3)}*clamp((nerves-{timid})*25,0,1)"      # the friend is too curious to shut it
    slats = max(3, round(tall * (0.62 if joins < 0 else 1) / 7))      # dark, a hair of the lamplight between them, and a line of it left at the foot
    outline = " ".join(f"M0 {number(100 * slat / slats, 1)} L100 {number(100 * slat / slats, 1)} L100 {number(100 * (slat + 0.93) / slats, 1)} L0 {number(100 * (slat + 0.93) / slats, 1)} Z" for slat in range(slats))
    return shapes, [path("blind", outline, wide, drop, centre, f"{number(y)}+{drop}/2", **when(f"nerves<={timid}"))]


def street():
    left, right, top, foot = plan["window"]
    start, crest = plan["hill"]
    side, corner, edge = plan["near"]
    ridge = [(x, crest - 98 * math.sin(max(0, min(1, (x - start) / 250)) * math.pi / 2) ** 1.2 + max(0, x - start - 250) ** 1.6 * 0.03) for x in [*range(start, right, 28), right]]
    still = [box("sky", left, top, right - left, foot - top), path("moon", DISC, 38, 38, *plan["moon"]), curve("hill", [(start, foot), *ridge, (right, foot)])]
    for item in plan["houses"]: still += house(*item)
    still += [box("near", side, top, corner - side, foot - top), box("moonlit", corner, top, edge - corner, foot - top),
              polygon("near", (corner, 236), (edge, 206), (edge, foot), (corner, foot))]
    answers, blinds, clusters = [], [], [sorted(windows, key=lambda item: item[4]) for windows in plan["windows"].values()]
    for order in range(max(map(len, clusters))):      # one window of each cluster in turn: a group repaints in four areas, which so stay small
        for item in (windows[order] for windows in clusters if order < len(windows)):
            still.append(box("pane", *item[:4]))
            shapes, blind = answer(len(answers), *item)
            answers, blinds = answers + shapes, blinds + blind
    answers.append(box("glow", *plan["lantern"], 6, 6, hidden="{lantern<1}", style={"border-radius": 3}))      # the house on the hill answers the ball on your sill
    return [group("street", still), group("answers", answers, SCORE), group("blinds", blinds, STARTLED)]


# ---- the room
def bulb(less=0, name="l"): return f"{number(BULB_LOW - less, 4)}+{name}*{number(BULB_RISE, 5)}"
def rim(down=0): return f"{number(RIM_LOW + down)}-l*{number(RISE, 4)}+5*say"
def far_from_lamp(x): return math.hypot((x - plan["lamp"]) / WALL_SCALE * 0.96, WALL - LAMP_Z)
def on_wall(down=0): return f"{number(HORIZON + WALL_SCALE * (EYE - BULB_LOW) + down)}-l*{number(WALL_SCALE * BULB_RISE, 4)}"
def light_edge(x): return WALL_SCALE * far_from_lamp(x) / SPREAD         # pixels the light's edge lies under the bulb, on the wall


def table_shadow(x):
    """Where the table's edge cuts the light off on the wall."""
    steep = far_from_lamp(x) / TABLE_RADIUS
    return HORIZON + WALL_SCALE * (EYE - TABLE_TOP * steep - (1 - steep) * BULB_LOW), -WALL_SCALE * (1 - steep) * BULB_RISE


def light_on_wall():
    """The lamp's cone cut by the wall, one outline that only rises, under its half shade. Two frames show it, left of the window
    and below the sill, so that a pull never repaints the street. In each the holder is larger than the screen because a
    computed place is held inside its group."""
    left, foot, holder, apex = plan["window"][0] - 9, plan["window"][3] + 9, 1600, light_edge(plan["lamp"])
    pieces = []
    for side, first, last, top in (("left", -2, left + left % 2, 0), ("right", left, width(), foot)):
        middle, tall, shift = (first + last) / 2, HEIGHT - top, holder / 2 - top - (HEIGHT - top) / 2
        across = lambda x: round((x - middle + holder / 2) * 100 / holder, 2)
        down = lambda y: "{(%s)/%s}" % (y, holder // 100)
        reach = [*range(first - 2, last - 16, 32)] if side == "left" else [*range(first - 2, 440, 40), *range(440, last - 40, 90)]
        reach.append(last + 2)                # past the frame, which cuts it
        low = math.ceil(max(light_edge(x) for x in reach) - apex) + 3 if side == "left" else 400
        outline = lambda soft: [(first - 2, low), *((x, light_edge(x) / soft - apex) for x in reach), (last + 2, low)]
        shapes = [curve("wall_half", outline(SOFT), **OFF), curve("wall", outline(1), **OFF)]
        for shape in shapes: shape["at"] = {"x": across(first - 2 + shape["width"] / 2), "y": down(on_wall(apex + shape["at"]["y"] * HEIGHT / 100 + shift))}
        if side == "left":                    # a short path over a box: a box that grows repaints only the strip it gains
            edge, floor = on_wall(apex + low - 2 + shift), number(HEIGHT + shift)
            shapes.append({"type": "box", "class": "wall", "width": last - first, "height": f"{{max(1,{floor}-({edge}))}}", "at": {"x": across(middle), "y": f"{{({edge}+{floor})/{holder // 50}}}"}, **OFF})
        else:                                 # and the table's shadow
            beyond = [*(x for x in (plan["lamp"] + step for step in (172, 242, 312, 392, 492)) if x < last), last]
            line = lambda x: down("min(%s,%s%+.4f*l)" % (number(HEIGHT + 4 + shift), number(table_shadow(x)[0] + shift), table_shadow(x)[1]))
            shapes.append({"type": "polygon", "class": "ink", "width": "100%", "height": "100%", **OFF,
                           "points": [*([across(x), line(x)] for x in beyond), [across(last), round((HEIGHT + 8 + shift) * 100 / holder, 2)], [across(beyond[0]), round((HEIGHT + 8 + shift) * 100 / holder, 2)]]})
        light = {**group(f"wall_{side}", shapes, LIGHT), "width": holder, "height": holder, "at": [50, 50]}
        pieces.append({"type": "box", "width": last - first, "height": tall, "at": [place(middle, width()), place(top + tall / 2, HEIGHT)], "children": [light]})
    return pieces


def light_beside_window():
    """The ball's light on the wall right of the window, cut off by the frame and the sill."""
    edge, foot = plan["window"][1] + 9, plan["window"][3] + 8
    if edge >= width(): return []
    across = lambda turn: f"max({edge},{plan['globe']}+{number(95 * math.cos(turn), 1)}*t)"
    arc = [(across(turn), f"min({foot},{foot - 23}-{number(95 * math.sin(turn), 1)}*t)") for turn in (math.radians(66 - step * 4) for step in range(21))]
    return [polygon("wall", *arc, (edge, foot), hidden=f"{{t*95<{edge - plan['globe']}}}")]


def boards():
    """The wall's panelling under its rail: ink on ink until the light comes past."""
    left, right = plan["window"][:2]
    rail = 262
    top = lambda x: rail if x < left or x > right else plan["window"][3]
    return [box("ink", 0, rail, left, 2), box("ink", 0, rail + 5, left, 1), *(box("ink", x, top(x), 1, HEIGHT - top(x)) for x in range((plan["lamp"] - 30) % 74, width(), 74))]


def window():
    """The top of the frame and the sill, which the lamp's light runs along."""
    left, right, top, foot = plan["window"]

    lip = min(width(), right + 16)
    shapes = [box("ink", left - 9, 0, right - left + 18 if right < width() else width() - left + 9, top)]
    return shapes + [
        box("ink", left, foot - 4, min(width(), right + 9) - left, 17), polygon("table_moon", (left, foot - 4), (right, foot - 4), (lip, foot + 8), (left, foot + 8)),
        *(polygon(paint, (left, foot - 4), (f"clamp({on_sill(share)},{left},{right})", foot - 4), (f"clamp({on_sill(share * 1.03)},{left},{lip})", foot + 8), (left, foot + 8),
                  hidden=f"{{{on_sill(share)}<{left + 2}}}") for paint, share in (("top_half", SOFT), ("top", 1)))]


def uprights():
    """The window's frame, lit on its near side from the light's edge down."""
    left, right, top, foot = plan["window"]

    def upright(x, wide, foot=foot - 4):
        edge = f"clamp({on_wall(light_edge(x + wide / 2))},{top},{foot})"
        return [box("ink", x, top - 9, wide, foot - top + 9), box("frame", x, edge, wide, f"{foot}-{edge}", **when(f"l<=0||{on_wall(light_edge(x + wide / 2))}>={foot - 1}"))]

    return upright(left - 9, 9, foot + 9) + upright(plan["post"], 7) + (upright(right, 9) if right < width() else [])


def on_sill(share=1.0):
    """How far along the sill the light reaches."""
    return f"{plan['lamp']}+{number(WALL_SCALE * share)}*sqrt(max(0,pow({SPREAD}*({bulb(SILL)}),2)-{number((WALL - LAMP_Z) ** 2, 3)}))"


def reached(away):
    """The level at which the pool on the table reaches this far; it opens over the first four levels."""
    low, high = 0.0, 100.0
    for _ in range(30):
        level = (low + high) / 2
        low, high = (low, level) if SPREAD * min(1, level / 4) * (BULB_LOW - TABLE_TOP + level * BULB_RISE) >= away else (level, high)
    return number(high)


def core():
    """The bright middle, where level x height / distance cubed passes CORE. It is read in every frame of a pull, so its
    width, height and place are parabolas through three levels, 4 px off at most from level 16 up."""
    def ellipse(level):
        height = BULB_LOW - TABLE_TOP + level * BULB_RISE
        reach = math.sqrt((level * height / CORE) ** (2 / 3) - height ** 2)
        above, below = TABLE_DROP / (LAMP_Z - reach), TABLE_DROP / (LAMP_Z + reach)
        return 2 * FOCAL * reach / math.sqrt(LAMP_Z ** 2 - reach ** 2), above - below, HORIZON + (above + below) / 2

    def parabola(one, two, three):
        bend = (one - 2 * two + three) / 3200
        slope = (three - one) / 80 - bend * 120
        return f"({number(two - slope * 60 - bend * 3600, 1)}+l*({number(slope, 3)}{bend:+.5f}*l))"

    wide, tall, y = (parabola(*side) for side in zip(ellipse(20), ellipse(60), ellipse(100)))
    return path("core", DISC, f"clamp((l-3)/9,0,1)*{wide}", f"clamp((l-3)/9,0,1)*{tall}", plan["lamp"], y, **when("l<4"))


def on_table(x, z, height=TABLE_TOP): return plan["lamp"] + FOCAL * x / z, HORIZON + FOCAL * (EYE - height) / z


def table():
    near, far = TABLE_DROP / (LAMP_Z - TABLE_RADIUS), TABLE_DROP / (LAMP_Z + TABLE_RADIUS)
    wide, foot = FOCAL * TABLE_RADIUS / math.sqrt(LAMP_Z ** 2 - TABLE_RADIUS ** 2), HORIZON + (near + far) / 2
    edge = [(plan["lamp"] + wide * math.cos(step * math.pi / 90), foot + (near - far) / 2 * math.sin(step * math.pi / 90)) for step in range(0, 180, 2)]
    covered = when(f"l>={reached(TABLE_RADIUS)}")      # what the light lies over is not drawn
    shapes = [curve("ink", cut(edge, glass()), **covered)]
    left, right = plan["window"][:2]
    for one, two in ((left, plan["post"]), (plan["post"] + 7, right)):      # the moon through each pane, laid on the table
        metres = [(x - plan["lamp"]) / WALL_SCALE for x in (one, two)]
        fall = lambda x, height: on_table(x - 0.34 * (height - TABLE_TOP) - 0.05, WALL - 0.86 * (height - TABLE_TOP))
        patch = cut(cut(edge, [fall(metres[0], 1.96), fall(metres[0], SILL), fall(metres[1], SILL), fall(metres[1], 1.96)]), glass())
        if len(patch) > 2: shapes.append(curve("table_moon", patch, **covered))
    rim = number(TABLE_RADIUS + 0.003, 3)

    def pool(paint, reach, **more):
        above, below = f"{number(TABLE_DROP)}/({LAMP_Z}-{reach})", f"{number(TABLE_DROP)}/({LAMP_Z}+{reach})"
        return path(paint, DISC, f"{number(2 * FOCAL)}*{reach}/sqrt({number(LAMP_Z ** 2, 4)}-{reach}*{reach})", f"{above}-{below}", plan["lamp"], f"{number(HORIZON)}+({above}+{below})/2", **more)

    shapes += [pool("top_half", f"min(r*min(1,l/4)*{SOFT},{rim})", **when(f"l<=0||l>={reached(TABLE_RADIUS)}")), pool("top", f"min(r*min(1,l/4),{rim})", **OFF), core()]
    for step in range(1, 8):                 # the planks: ink on ink until a light shows them
        z = LAMP_Z + TABLE_RADIUS - step * 0.17
        y = round(HORIZON + TABLE_DROP / z)
        if y >= HEIGHT or z <= LAMP_Z - TABLE_RADIUS: continue
        half_width = math.sqrt(TABLE_RADIUS ** 2 - (z - LAMP_Z) ** 2) * FOCAL / z
        ends = max(0, round(plan["lamp"] - half_width)), min(width(), round(plan["lamp"] + half_width))
        shapes.append(box("ink", ends[0], y, ends[1] - ends[0], 1))
    return shapes + cup(*plan["cup"]) + book(*plan["book"])


def cup(x, z):
    (across, down), round_, tall = on_table(x, z), 15, 33
    away, scale, chord = math.hypot(x, z - LAMP_Z), FOCAL / z, math.sqrt(TABLE_RADIUS ** 2 - (z - LAMP_Z) ** 2)
    shadow = f"clamp({number(scale * x * 0.095)}/max({bulb(TABLE_TOP + 0.095)},0.02),0,max(0,(min(r,{number(chord)})-{number(away)})*{number(scale)}))"
    risen, dark = f"{tall + 3}*clamp((r-{number(away - 0.08)})*12,0,1)", when(f"l<{reached(away)}")
    square = "M0 0 L100 0 L100 100 L0 100 Z"
    return [path("ink", square, f"{round_}+{shadow}", 9, across, down - 1.5, rotate=0, anchor=[0, 50], **dark),      # level: a moving slant would show steps
            path("ink", DISC, 2 * round_, 8, across, down), box("ink", across - round_, down - tall, 2 * round_, tall),
            path("ink", "M0 0 L40 0 C110 6 110 80 20 100 L20 70 C70 60 70 30 0 30 Z", 11, 20, across + round_ + 4, down - tall / 2 - 1), box("table_moon", across + round_ - 3, down - tall, 3, tall),
            path("paper", "M0 0 L100 0 L100 100 C60 100 20 92 0 84 Z", round_ + 3, risen, across - round_ + (round_ + 3) / 2, down + 3, rotate=0, anchor=[50, 100], hidden=f"{{l<{reached(away - 0.08)}}}"),
            path("ink", DISC, 2 * round_, 8, across, down - tall, hidden=f"{{l>={reached(away)}}}"), path("paper", DISC, 2 * round_, 8, across, down - tall, **dark), path("coffee", DISC, 2 * round_ - 5, 5, across, down - tall + 0.5, **dark)]


def book(x, z):
    """Open where you left it; its pages take the light strip by strip as the edge crosses them."""
    turn, wide, deep = math.radians(-9), 0.17, 0.105
    page = lambda u, v: on_table(x + u * math.cos(turn) - v * math.sin(turn), z + u * math.sin(turn) + v * math.cos(turn), TABLE_TOP + 0.014 * (1 - ((abs(u) - 0.08) / 0.1) ** 2))
    cover = [(-1, 1), (0, 1), (1, 1), (1, -1), (-1, -1)]
    full = reached(0.5)                                # the light lies over all of it: its strips are one sheet a page
    shapes = [curve("ink", cut([page(side * (wide + 0.012), end * (deep + 0.01)) for side, end in cover], glass()))]
    for step in range(10):
        start = wide * (step / 5 - 1)
        stop = start + wide / 5 + (0 if step == 9 else 0.012)
        away = math.hypot(x + (start + stop) / 2 * math.cos(turn), z - LAMP_Z + (start + stop) / 2 * math.sin(turn))
        strip = [page(start + (stop - start) * part / 4, deep) for part in range(5)] + [page(stop - (stop - start) * part / 4, -deep) for part in range(5)]
        lit, moonlit = ("fold", "fold_moon") if step == 4 else ("paper", "page_moon")
        shapes.append(curve(f"{{l>{reached(away)}?'{lit}':'{moonlit}'}}", cut(strip, glass()), **when(f"l>={full}||l<=0")))
    for one, two, lit, moonlit in ((0, 10, "paper", "page_moon"), (4, 5, "fold", "fold_moon")):
        start, stop = wide * (one / 5 - 1), wide * (two / 5 - 1) + (0 if two == 10 else 0.012)
        parts = 8 if two == 10 else 1
        sheet = [page(start + (stop - start) * part / parts, deep) for part in range(parts + 1)] + [page(stop - (stop - start) * part / parts, -deep) for part in range(parts + 1)]
        shapes.append(curve(f"{{l>0?'{lit}':'{moonlit}'}}", cut(sheet, glass()), **when(f"l<{full}&&l>0")))
    lines = []
    for side in (-1, 1):
        for row in range(3):
            v, near, far = deep * (0.56 - row * 0.5), wide * 0.26, wide * 0.86
            start, stop = (near, far) if row < 2 else (near, wide * 0.55) if side > 0 else (wide * 0.5, far)
            along = [side * (start + (stop - start) * part / 2) for part in range(3)]
            seam = [page(u, v + 0.004) for u in along] + [page(u, v - 0.004) for u in along[::-1]]
            if side < 0: seam = seam[::-1]
            if seam := cut(seam, glass()): lines.append(seam)
    left, top = (math.floor(min(p[axis] for line in lines for p in line)) for axis in (0, 1))
    across, down = (math.ceil(max(p[axis] for line in lines for p in line) - low) for axis, low in ((0, left), (1, top)))
    across, down = across + across % 2, down + down % 2
    outline = " ".join("M" + " L".join(f"{number(x - left, 1)} {number(y - top, 1)}" for x, y in line) + " Z" for line in lines)
    return shapes + [{**path("print", outline, across, down, left + across / 2, top + down / 2), "view": [0, 0, across, down]}]


def chair():
    """Nobody's, across the table: dark until the light behind it draws it, its ends lit from below up."""
    depth, away = 1.25, 0.95
    edge = f"{number(HORIZON + FOCAL / depth * (EYE - BULB_LOW + away / SPREAD))}-l*{number(FOCAL / depth * BULB_RISE, 4)}"
    dark = when(f"{edge}>{HEIGHT - 1}")
    shapes = []
    for x, wide in ((620, 10), (730, 9)):
        reach = f"clamp({edge},350,{HEIGHT})"
        shapes += [box("ink", x + 3, 350, wide - 3, HEIGHT - 350), box("frame", x, reach, 3, f"{HEIGHT}-{reach}", **dark)]
    for left, top, wide, tall in ((620, 404, 119, 17), (620, 342, 119, 32)):
        reach = f"clamp({edge},{top},{top + tall})"
        shapes += [box("ink", left, top, wide, tall), box("faint", left, top, wide, 2), box("frame", left - 2, reach, 7, f"{top + tall}-{reach}", **dark)]
    return shapes


def lamp():
    tall, cap, x = 58, 17, plan["lamp"]
    red, dark = "{online==0?'shade_out':'shade'}", "{online==0?'shade_out_dark':'shade_dark'}"
    mouth = f"max(3,abs({rim(-HORIZON)})*{number(2 * SHADE / FOCAL * 0.95, 3)})"      # its height on the glass: a line at eye level
    return [box("table_moon", x, 0, 1, rim(-tall - 10)), path(dark, DISC, 2 * SHADE, mouth, x, rim()),
            polygon(red, (x - 3, rim(-tall)), (x + cap, rim(-tall)), (x + SHADE, rim()), (x - 20, rim())), polygon(dark, (x - cap, rim(-tall)), (x - 2, rim(-tall)), (x - 19, rim()), (x - SHADE, rim())),
            path(red, "M37 0 L100 0 C96 26 72 46 44 46 L40 46 Z", 2 * SHADE, mouth, x, f"{rim(-1.5)}+{mouth}/2", hidden=f"{{{rim()}<{HORIZON + 6}}}"),
            box(red, x - 9, rim(-tall - 12), 18, 13), box(dark, x - 9, rim(-tall - 12), 7, 13),
            path("{l>0?'glow':'coffee'}", DISC, 2 * SHADE - 8, f"max(2,{mouth}-3)", x, rim(), hidden=f"{{{rim()}>{HORIZON - 3}}}")]


COLUMNS = {"hundreds": "{level>=99.5?1:0}", "tens": "{level<9.5?-1:floor(round(level)/10)%10}", "ones": "{round(level)%10}"}


def figures():
    """How high the lamp hangs, said beside its cord, above the finger; and the fingertip that shows the pull once. `say` is
    1 for the figures and -1 for the fingertip."""
    tall, foot = plan["figures"], rim(-52)
    wide, right = tall * 224 / 330, plan["lamp"] - 34
    unit = tall * 324 / 330
    shapes = []
    for column, name in enumerate(COLUMNS):
        x = right - unit - tall * 0.16 - (2.5 - column) * wide
        shapes += [{**path("cream", outline, wide, f"max(0,{number(tall)}*say)", x, f"{foot}-{number(tall / 2)}*say", hidden=f"{{say<0.03||{name}!={figure}}}"), "view": [0, 0, 224, 330]}
                   for figure, outline in enumerate(FIGURES) if column or figure == 1]
    shapes.append({**path("cream", PER_CENT, unit, f"max(0,{number(tall)}*say)", right - unit / 2, f"{foot}-{number(tall / 2)}*say", hidden="{say<0.03}"), "view": [0, 0, 324, 330]})
    return shapes + [path("fingertip", DISC, "max(0,-38*say)", "max(0,-38*say)", plan["lamp"] + 34, rim(-20), hidden="{say>-0.03}")]


def globe():
    """The second light, a ball on the sill: a small moon until it is lit, then its light opens from the middle."""
    x, radius, (_, right, _, foot) = plan["globe"], 19, plan["window"]
    y, lip = foot - 23, min(width(), right + 16)
    return [polygon("top", (f"{x}-t*52", foot - 4), (f"min({right},{x}+t*52)", foot - 4), (f"min({lip},{x}+t*64)", foot + 8), (f"{x}-t*64", foot + 8), hidden="{t<0.02}"),
            box("ink", x - 9, foot - 7, 18, 5), path("faint", DISC, 2 * radius, 2 * radius, x, y), path("moonlit", "M50 0 C78 0 100 22 100 50 C100 78 78 100 50 100 C74 90 84 70 84 50 C84 30 74 10 50 0 Z", 2 * radius, 2 * radius, x, y),
            path("glow", DISC, f"{2 * radius}*t", f"{2 * radius}*t", x, y, hidden="{t<0.02}")]


# ---- the document
def document(shape):
    global plan
    plan = shape
    left, right, top, foot = plan["window"]
    classes = {name: {"fill-color": colour, "background-color": colour} for name, colour in COLOURS.items()}
    classes["fingertip"] = {"fill-color": COLOURS["glow"], "opacity": 60}
    classes["print"] = {"fill-color": COLOURS["ink"], "opacity": 45}
    travel = f"{number((RIM_LOW - RIM_HIGH) * 25.4 / plan['dpi'], 1)}mm"
    pull = {"type": "box", "id": "lamp", "width": "100%", "height": "100%", "at": [50, 50], **when("online==0"),
            "drag": {"mode": "relative", "slop": "0.4mm", "pressed": "held", "y": {"set": "level", "min": 0, "max": 100, "step": 1, "direction": "to-top", "travel": travel}},
            "on": {"drag": "lamp.level", "drag-end": "lamp.level"},
            # a press that stays within 2 mm is a tap: off, and on again at the height it had
            "children": [{"type": "box", "id": "switch", "width": 2 * SHADE + 12, "height": 96, "at": {"x": place(plan["lamp"], width()), "y": place(f"{number(RIM_LOW - 28)}-level*{number(RISE, 4)}", HEIGHT)},
                          "on": {"tap": {"set": {"level": "{level>0?0:before}", "before": "{level>0?level:before}"}, "emit": "lamp.level"}},
                          # the shade's mouth glows under a press, as the globe does; the rim sits 28 px under the switch's middle
                          "children": [{"type": "box", "width": 2 * SHADE - 8, "height": 30, "at": [50, round(100 * (48 + 28) / 96, 1)], "style": {
                              "background-color": COLOURS["glow"], "border-radius": 15, "opacity": 0, "while": [{"state": "pressed", "opacity": 50, "duration": [0, 200]}]}}]}]}
    ball = {"type": "box", "id": "globe", "width": 68, "height": 80, "at": [place(min(plan["globe"], width() - 34), width()), place(foot - 23, HEIGHT)],
            "on": {"tap": {"set": {"globe": "{globe>0?0:1}"}, "emit": "globe.set"}},
            "children": [{"type": "box", "width": 38, "height": 38, "at": [place(plan["globe"] - min(plan["globe"], width() - 34) + 34, 68), 50], "style": {
                "background-color": COLOURS["glow"], "border-radius": 19, "opacity": 0, "while": [{"state": "pressed", "opacity": 50, "duration": [0, 200]}]}}]}
    silent = {"type": "box", "id": "silent", "width": 172, "height": 66, "style": {"background-color": COLOURS["page_moon"], "border-radius": 3}, **when("online==1"),      # a tag on the cord
              "at": {"x": place(plan["lamp"], width()), "y": place(f"max(35,{number(RIM_LOW - 110)}-level*{number(RISE, 4)})", HEIGHT)},
              "children": [{"type": "label", "text": "{note}", "max-lines": 2, "text-align": "center", "width": 168, "at": [50, 50], "style": {"font": "title", "color": COLOURS["ink"]}}]}
    height = f"({bulb(TABLE_TOP, LIFTED)})"
    reach = eased(f"{SPREAD}*{height}", 900, "ease-in-out")
    children = [*light_on_wall(), *street(), group("window", [*boards(), *light_beside_window(), *window(), *globe()], {**LIGHT, **GLOBE_LIGHT}),
                on_a_deeper_sheet(lambda: group("table", [*table(), *(chair() if plan["chair"] else [])], {**LIGHT, "r": reach})), group("pendant", [*uprights(), *lamp(), *figures()], {**HANDLED, **COLUMNS}), silent, pull, ball]
    root = {"type": "box", "id": "room", "width": "100%", "height": "100%", "class": "ink", "children": children}
    return _common.tidy({"lumilang": 1, "id": "street_answers", "classes": classes, "root": root})


def main():
    state = {"level": 38, "before": 38, "globe": 0, "online": 1, "held": 0, "nod": 0, "note": "The lamp doesn't answer"}
    case = lambda **change: {**state, **change}
    return _common.main(__file__, lambda: document(WIDE), state=state, docs={"square": lambda: document(SQUARE)}, extra={
        "street_answers-off.state.json": case(level=0), "street_answers-low.state.json": case(level=3), "street_answers-full.state.json": case(level=100),
        "street_answers-both.state.json": case(level=62, globe=1), "street_answers-away.state.json": case(level=0, online=0)})


if __name__ == "__main__": sys.exit(main())
