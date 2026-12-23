#!/usr/bin/env python3
"""Generate evening_lamp.lumi.json (wide) and evening_lamp-square.lumi.json - a dark living room that a finger lights.

The pendant is a rise-and-fall lamp: `level`, 0 to 100, is both how far it is pulled down and how bright it is. Everything
else follows that one number: the light on the wall, each face of the furniture, the moonlight that gives way, the view that
sinks into the night, the lamp's reflection in the pane, and the shadow that a side table, a jug and two branches throw on
the wall, which is the same outline drawn larger. `globe`, 0 or 1, is the second light. `online` 0 is a lamp that does not
answer; `note` is what the server says then.

Coordinates are stage pixels (800x480 and 480x480), written as percent of the stage.
"""
import itertools
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))

CUT = -2.0          # where a shape hanging over the left edge is cut
STEPS = 25          # a lit colour has 26 steps: one is at most one RGB565 level, so a slow drag shows none
WALL, FLOOR = "#141d3a", "#0c1328"
NIGHT = "#070b1a"


def r2(value):
    return round(value + 0.0, 2)


def mix(near, far, share):
    return "#" + "".join(f"{round(int(near[i:i + 2], 16) * (1 - share) + int(far[i:i + 2], 16) * share):02x}" for i in (1, 3, 5))


def oklab(red, green, blue):
    linear = [(c / 255 / 12.92 if c <= 10 else ((c / 255 + 0.055) / 1.055) ** 2.4) for c in (red, green, blue)]
    cone = [sum(w * c for w, c in zip(row, linear)) ** (1 / 3) for row in
            ((0.4122, 0.5363, 0.0515), (0.2119, 0.6807, 0.1074), (0.0883, 0.2817, 0.6300))]
    return [sum(w * c for w, c in zip(row, cone)) for row in
            ((0.2105, 0.7936, -0.0041), (1.9780, -2.4286, 0.4506), (0.0259, 0.7828, -0.8087))]


def panel_colour(colour):
    """The RGB565 colour nearest in hue: rounded channel by channel, a dimming brown would flicker between olive and red."""
    aim = oklab(*(int(colour[i:i + 2], 16) for i in (1, 3, 5)))
    best = None
    for spots in itertools.product(*[(math.floor(v), min(math.floor(v) + 1, top)) for v, top in
                                     ((int(colour[i:i + 2], 16) / 255 * top, top) for i, top in ((1, 31), (3, 63), (5, 31)))]):
        shown = (spots[0] << 3 | spots[0] >> 2, spots[1] << 2 | spots[1] >> 4, spots[2] << 3 | spots[2] >> 2)
        light, green_red, blue_yellow = (a - b for a, b in zip(oklab(*shown), aim))
        miss = light ** 2 + 6 * (green_red ** 2 + blue_yellow ** 2)
        if best is None or miss < best[0]:
            best = (miss, shown)
    return "#%02x%02x%02x" % best[1]


def ramp(*stops):
    """One colour per step along (level, colour) stops, level 0 to 1."""
    colours = []
    for step in range(STEPS + 1):
        level = step / STEPS
        for (low, near), (high, far) in zip(stops, stops[1:]):
            if level <= high:
                colours.append(panel_colour(mix(near, far, (level - low) / (high - low))))
                break
    return colours


# What each light does as the lamp comes down. A light's colour is mixed here and drawn opaque: the soft light dithers only
# at full opacity, a faded one shows rings.
RAMPS = {
    "wide": ramp((0, WALL), (0.12, "#2f2340"), (0.45, "#542c46"), (1, "#7a3c4a")),
    "warm": ramp((0, WALL), (0.12, "#542e3a"), (0.45, "#984f33"), (1, "#cc6c3e")),
    "near": ramp((0, WALL), (0.12, "#7c4430"), (0.45, "#d1823c"), (1, "#ffc672")),
    "pool": ramp((0, FLOOR), (0.12, "#2a1a26"), (0.45, "#75402c"), (1, "#c97a3c")),
    "spot": ramp((0, FLOOR), (0.12, "#462a28"), (0.45, "#a86434"), (1, "#f7b765")),
    "bulb": ramp((0, "#8a4326"), (0.12, "#eb9440"), (0.45, "#ffd185"), (1, "#fff3cf")),
    "clay": ramp((0, "#1d2745"), (0.12, "#3b2f42"), (0.45, "#b08a68"), (1, "#f6e2b8")),
    "hood": ramp((0, "#1b2341"), (0.12, "#54303a"), (0.45, "#a04c32"), (1, "#d8662f")),
}


FACES = {}          # (night colour, lit colour) -> its ramp's name


def surface(dark, bright):
    """The class ramp of a surface that is `dark` at level 0 and `bright` at 100."""
    if (dark, bright) not in FACES:
        FACES[dark, bright] = "f" + "abcdefghijklmnopqrstuvwxyz"[len(FACES)]
        RAMPS[FACES[dark, bright]] = [panel_colour(mix(dark, bright, (step / STEPS) ** 0.75)) for step in range(STEPS + 1)]
    return lit(FACES[dark, bright])


def lit(name):
    return "{'" + name + "{round(l*25)}'}"


def faded(expression):
    return "{'o{round((" + expression + ")*25)*4}'}"


PAINT = {"background-color", "background-opacity", "fill-color", "fill-glow", "opacity", "gradient-via", "gradient-via-at", "gradient-to",
         "gradient-direction", "fill-dither", "font", "color", "border-radius", "border-width", "border-color"}


def styled(node):
    """Paint is read from a node's `style`."""
    paint = {key: node.pop(key) for key in list(node) if key in PAINT}
    if paint:
        node["style"] = paint
    for child in node.get("children", []):
        styled(child)
    return node


def share(percent):
    return f"{percent}%" if percent <= 100 else f"{{{percent}*1%}}"


class Stage:
    """A shapes group's children, drawn back to front."""

    def __init__(self, width, height):
        self.width, self.height, self.children = width, height, []

    def across(self, pixels):
        return r2(pixels / self.width * 100)

    def down(self, pixels):
        return r2(pixels / self.height * 100)

    def add(self, kind, box, paint, at=None, size=None, **rest):
        left, top, width, height = box
        node = {"type": kind,
                "at": at or [self.across(left + width / 2), self.down(top + height / 2)],
                "width": size[0] if size else share(self.across(width)), "height": size[1] if size else share(self.down(height)), **rest}
        if paint.get("class"):
            node["class"] = paint["class"]
        node.update({key: value for key, value in paint.items() if key != "class"})
        self.children.append(node)
        return node

    def path(self, outline, paint, place=(0, 0, 1), at=None, size=None):
        """`outline` in stage pixels, or in its own at `place` (x, y, scale); its box is its own bounds."""
        x0, y0, scale = place
        commands = [(command, [(x0 + float(x) * scale, y0 + float(y) * scale)
                               for x, y in zip(*[iter(re.findall(r"-?\d+\.?\d*", numbers))] * 2)])
                    for command, numbers in re.findall(r"([MLCZ])([^MLCZ]*)", outline)]
        points = [point for _, some in commands for point in some]
        if min(x for x, _ in points) < 0:   # `at` is held at the stage's edge, so what hangs over the left one is cut there
            commands = cut_left(commands)
            points = [point for _, some in commands for point in some]
            if not points:
                return None
        left, top = min(x for x, _ in points), min(y for _, y in points)
        width, height = max(max(x for x, _ in points) - left, 1), max(max(y for _, y in points) - top, 1)

        def short(value):
            return f"{value:.1f}".removesuffix(".0")
        drawn = "".join(command + " ".join(f"{short(x - left)} {short(y - top)}" for x, y in some) for command, some in commands)
        self.bounds = (left, top, width, height)
        return self.add("path", self.bounds, paint, at, size, view=[0, 0, r2(width), r2(height)], d=drawn)

    def face(self, outline, dark, bright, rose=0.0, place=(0, 0, 1)):
        """A surface: its colour at night, what the lamp makes of it, what the globe adds."""
        self.path(outline, {"class": surface(dark, bright)}, place)
        if rose:
            self.path(outline, {"fill-color": "#e2597c", "class": faded(f"{rose}*g")}, place)

    def light(self, x, y, width, height, paint, at=None, size=None):
        if "background-color" in paint:
            paint = {**paint, "fill-glow": 100}
        return self.add("box", (x - width / 2, y - height / 2, width, height), paint, at, size)


def cut_left(commands):
    """The outline's part right of the stage's left edge, its curves as eight straight pieces each."""
    contours = []
    for command, some in commands:
        if command == "M":
            contours.append(list(some))
        elif command == "L":
            contours[-1] += some
        elif command == "C":
            for start in range(0, len(some), 3):
                p0, (p1, p2, p3) = contours[-1][-1], some[start:start + 3]
                for step in range(1, 9):
                    t = step / 8
                    contours[-1].append(tuple((1 - t) ** 3 * a + 3 * (1 - t) ** 2 * t * b + 3 * (1 - t) * t * t * c + t ** 3 * d
                                              for a, b, c, d in zip(p0, p1, p2, p3)))
    out = []
    for contour in contours:
        kept = []
        for near, far in zip(contour, contour[1:] + contour[:1]):
            if near[0] >= CUT:
                kept.append(near)
            if (near[0] >= CUT) != (far[0] >= CUT):
                kept.append((CUT, near[1] + (far[1] - near[1]) * (near[0] - CUT) / (near[0] - far[0])))
        if len(kept) > 2:
            out += [("M", kept[:1]), ("L", kept[1:]), ("Z", [])]
    return out


def rounded(x, y, width, height, *radii):
    a, b, c, d = radii * 4 if len(radii) == 1 else radii
    k = 0.45
    return (f"M{x + a} {y}L{x + width - b} {y}C{x + width - b * k} {y} {x + width} {y + b * k} {x + width} {y + b}"
            f"L{x + width} {y + height - c}C{x + width} {y + height - c * k} {x + width - c * k} {y + height} {x + width - c} {y + height}"
            f"L{x + d} {y + height}C{x + d * k} {y + height} {x} {y + height - d * k} {x} {y + height - d}"
            f"L{x} {y + a}C{x} {y + a * k} {x + a * k} {y} {x + a} {y}Z")


def oval(x, y, across, down):
    k = 0.5523
    return (f"M{x - across} {y}C{x - across} {y - down * k} {x - across * k} {y - down} {x} {y - down}"
            f"C{x + across * k} {y - down} {x + across} {y - down * k} {x + across} {y}"
            f"C{x + across} {y + down * k} {x + across * k} {y + down} {x} {y + down}"
            f"C{x - across * k} {y + down} {x - across} {y + down * k} {x - across} {y}Z")


def twig(points, thick, thin):
    """A branch along `points`, tapering."""
    left, right = [], []
    for index, (x, y) in enumerate(points):
        before, after = points[max(index - 1, 0)], points[min(index + 1, len(points) - 1)]
        dx, dy = after[0] - before[0], after[1] - before[1]
        length = math.hypot(dx, dy)
        half = (thick + (thin - thick) * index / (len(points) - 1)) / 2
        left.append((x + dy / length * half, y - dx / length * half))
        right.append((x - dy / length * half, y + dx / length * half))

    def smooth(line):
        text = ""
        for index in range(len(line) - 1):
            p0, p1, p2, p3 = line[max(index - 1, 0)], line[index], line[index + 1], line[min(index + 2, len(line) - 1)]
            text += (f"C{p1[0] + (p2[0] - p0[0]) / 6:.1f} {p1[1] + (p2[1] - p0[1]) / 6:.1f}"
                     f" {p2[0] - (p3[0] - p1[0]) / 6:.1f} {p2[1] - (p3[1] - p1[1]) / 6:.1f} {p2[0]:.1f} {p2[1]:.1f}")
        return text
    right.reverse()
    return (f"M{left[0][0]:.1f} {left[0][1]:.1f}" + smooth(left) + f"L{right[0][0]:.1f} {right[0][1]:.1f}" + smooth(right) + "Z")


# The still life: a side table, a jug on it, two branches. Its feet stand at y = 0 and it faces the lamp.
LEGS = ("M15 -84L31 -84L25 0L20 0ZM37 -84L49 -84L43 0L38 0ZM110 -84L122 -84L126 0L121 0ZM129 -84L146 -84L145 0L140 0Z")
CHEST = rounded(9, -121, 141, 42, 12, 15, 16, 12)
JUG = ("M17 -119C11 -134 14 -150 22 -163C25 -168 24 -171 19 -173L-6 -178C-13 -180 -13 -186 -6 -187L12 -192C24 -195 36 -196 47 -194"
       "C48 -186 46 -178 47 -171C50 -156 60 -140 54 -119Z")
HANDLE = ("M47 -183C60 -186 69 -178 68 -166C67 -154 60 -147 53 -143L52 -148C58 -152 62 -158 63 -167C63 -175 57 -180 47 -178Z")
GLAZE = "M17 -119C13 -129 13 -139 16 -149C29 -145 43 -145 56 -148C58 -139 57 -129 54 -119Z"
MOUTH = "M-6 -186C6 -191 28 -195 46 -193C38 -189 12 -186 -6 -186Z"
LEAF = "M42 -192C49 -200 62 -204 70 -199C65 -190 54 -184 44 -184Z"
BRANCHES = "".join([
    twig([(35, -188), (43, -211), (57, -231), (63, -255), (55, -282)], 6, 2.2), twig([(45, -213), (31, -226), (25, -245)], 4.4, 1.8),
    twig([(58, -233), (77, -245), (86, -264)], 4.4, 1.8), twig([(62, -254), (47, -265), (41, -281)], 3.8, 1.8),
    twig([(27, -188), (20, -211), (4, -226), (-6, -249), (-2, -276)], 6, 2.2), twig([(16, -214), (23, -231), (19, -248)], 4.2, 1.8),
    twig([(0, -232), (-20, -240), (-31, -255)], 4.2, 1.8)])
OUTLINE = LEGS + CHEST + JUG + HANDLE + LEAF + BRANCHES

HOOD = "M-66 0C-65 -32 -40 -50 -12 -53L-8 -62L8 -62L12 -53C40 -50 65 -32 66 0Z"

WIDE = {"name": "evening_lamp", "size": (800, 480), "floor": 370, "lamp": 352, "top": 100, "travel": 176,
        "window": (56, 60, 188, 178), "sofa": (92, 0), "globe": (44, 392, 34), "still": (516, 408, 0.8),
        "shadow": (546, 0.8, 44, 0.33), "table": (352, 428, 92), "moon": "M150 480L214 370L322 370L292 480Z", "grab": 46}
SQUARE = {"name": "evening_lamp_square", "size": (480, 480), "floor": 366, "lamp": 200, "top": 104, "travel": 168,
          "window": (22, 56, 98, 172), "sofa": (-146, 6), "globe": (444, 400, 30), "still": (272, 408, 0.74),
          "shadow": (292, 0.76, 20, 0.27), "table": (200, 434, 80), "moon": "M70 480L120 366L200 366L190 480Z", "grab": 72}


def room(plan):
    width, height = plan["size"]
    floor, lamp, top, travel = plan["floor"], plan["lamp"], plan["top"], plan["travel"]
    across, down = Stage(width, height).across, Stage(width, height).down

    def beside(x, y):
        """A place that travels with the lamp."""
        return [across(x), f"{{{down(y)}+{down(travel)}*y}}"]

    # ---- the wall and what falls on it
    wall = Stage(width, height)
    for name, size, drop in (("wide", 1180, 60), ("warm", 730, 50), ("near", 400, 34)):
        wall.light(0, 0, 10, 10, {"class": ["light", lit(name)]}, at=beside(lamp, top + drop),
                   size=[f"{{{across(size)}*(0.6+0.4*l)*1%}}", f"{{{down(size)}*(0.6+0.4*l)*1%}}"])
    globe_x, globe_y, globe_r = plan["globe"]
    wall.light(globe_x, globe_y - 40, 560, 500, {"background-color": "#a92f66", "class": faded("0.92*g")})
    wall.light(globe_x, globe_y - 10, 230, 220, {"background-color": "#ff8d9c", "class": faded("0.9*g")})
    # the shadow stands up as the lamp comes down
    sx, small, shift, grow = plan["shadow"]
    ghost = Stage(width, height)
    ghost.path(OUTLINE, {}, (100, 0, 1))
    left, up, wide_, tall = ghost.bounds[0] - 100, *ghost.bounds[1:]
    k = f"({small}+{grow}*l)"
    wall.path(OUTLINE, {"fill-color": "#33112c", "class": faded("clamp((l-0.2)*1.4,0,1)*0.7")},
              at=[f"{{{across(sx)}+{across(shift)}*l+{r2((left + wide_ / 2) / width * 100)}*{k}}}",
                  f"{{{down(floor + 2)}+{r2((up + tall / 2) / height * 100)}*{k}}}"],
              size=[f"{{{across(wide_)}*{k}*1%}}", f"{{{down(tall)}*{k}*1%}}"], place=(100, 0, 1))

    # ---- the window: a real evening, lighter than the room until the lamp is up
    wx, wy, ww, wh = plan["window"]
    frame = rounded(wx - 9, wy - 9, ww + 18, wh + 18, 3)
    wall.face(frame, "#0d142b", "#8b674e", 0.3)
    sky = {"type": "box", "at": [across(wx + ww / 2), down(wy + wh / 2)], "width": f"{across(ww)}%", "height": f"{down(wh)}%",
           "background-color": "#1b3672", "gradient-via": "#6070ae", "gradient-via-at": 58, "gradient-to": "#f3a679",
           "gradient-direction": "to-bottom", "fill-dither": True}
    view = Stage(width, height)
    end, low = wx + ww, wy + wh
    view.path(f"M{wx} {low}L{wx} {low - 40}C{wx + ww * .16} {low - 60} {wx + ww * .3} {low - 54} {wx + ww * .46} {low - 40}"
              f"C{wx + ww * .6} {low - 54} {wx + ww * .8} {low - 66} {end} {low - 50}L{end} {low}Z", {"fill-color": "#3a4679"})
    view.path(f"M{wx} {low}L{wx} {low - 22}C{wx + ww * .25} {low - 30} {wx + ww * .45} {low - 12} {wx + ww * .66} {low - 20}"
              f"C{wx + ww * .8} {low - 26} {wx + ww * .9} {low - 28} {end} {low - 24}L{end} {low}Z", {"fill-color": "#1a2450"})
    hx, hy = wx + ww * .72, low - 22
    view.path(f"M{hx - 8} {hy + 3}L{hx - 8} {hy - 8}L{hx - 11} {hy - 8}L{hx} {hy - 17}L{hx + 11} {hy - 8}L{hx + 8} {hy - 8}L{hx + 8} {hy + 3}Z", {"fill-color": "#0f1638"})
    view.path(oval(wx + ww * .2, wy + 34, 8, 8), {"fill-color": "#fbeed6"})
    view.path(rounded(wx - 1, wy - 1, ww + 2, wh + 2, 0), {"fill-color": "#0a1030", "class": faded("0.56*r")})
    view.path(f"M{hx - 3} {hy - 5}L{hx + 3} {hy - 5}L{hx + 3} {hy + 1}L{hx - 3} {hy + 1}Z", {"fill-color": "#ffc873"})
    # the lamp again, in the pane
    for outline, colour, strength in ((HOOD, "#d8662f", 0.42), (oval(0, 0, 66, 9), "#ffe2a4", 0.75)):
        view.path(outline, {"fill-color": colour, "class": faded(f"{strength}*r")}, (wx + ww * .77, wy + 44, 0.3))
        view.children[-1]["at"][1] = f"{{{view.children[-1]['at'][1]}+{down(travel * 0.42)}*y}}"
    bar = wx + ww * .5
    view.face(f"M{bar - 3} {wy}L{bar + 3} {wy}L{bar + 3} {low}L{bar - 3} {low}Z", "#0d142b", "#8b674e", 0.3)
    view.face(rounded(wx - 16, low + 7, ww + 32, 8, 2), "#111a35", "#bf9368", 0.5)

    # ---- the floor
    view.face(rounded(0, floor - 4, width, height - floor + 4, 0), FLOOR, "#4a2a2e")
    table_x, table_y, table_r = plan["table"]
    view.light(lamp, floor + 66, 1100, 230, {"class": ["light", lit("pool")]})
    view.light(lamp, floor + 72, 520, 104, {"class": ["light", lit("spot")]})
    view.light(globe_x, globe_y + 18, 430, 120, {"background-color": "#c8406f", "class": faded("0.9*g")})
    view.path(plan["moon"], {"fill-color": "#5f7fd6", "class": faded("0.3*(1-r)")})
    view.face(rounded(0, floor - 7, width, 7, 0), "#0f1730", "#784638", 0)

    # ---- the globe on the floor
    view.path(oval(globe_x, globe_y + globe_r, globe_r * .9, 6), {"fill-color": NIGHT, "opacity": 70})
    view.face(oval(globe_x, globe_y, globe_r, globe_r), "#2a3557", "#805e5a")
    view.path(oval(globe_x, globe_y, globe_r, globe_r), {"fill-color": "#ff9aa0", "class": faded("g")})
    view.light(globe_x, globe_y, globe_r * 1.9, globe_r * 1.9, {"background-color": "#fff0e4", "class": faded("g")})

    # ---- the sofa
    x, y = plan["sofa"]
    view.path(oval(x + 114, y + 433, 142, 8), {"fill-color": NIGHT, "opacity": 70})
    view.face(f"M{x + 6} {y + 414}L{x + 16} {y + 414}L{x + 13} {y + 434}L{x + 9} {y + 434}Z"
              f"M{x + 236} {y + 414}L{x + 246} {y + 414}L{x + 243} {y + 434}L{x + 239} {y + 434}Z", "#0a1022", "#6f3a29")
    view.face(rounded(x + 14, y + 276, 113, 96, 18, 12, 4, 4), "#1b2b52", "#277378", 0.42)
    view.face(rounded(x + 125, y + 276, 113, 96, 12, 18, 4, 4), "#1b2b52", "#2e8884", 0.16)
    view.face(rounded(x + 22, y + 336, 104, 34, 9, 9, 3, 3), "#21335f", "#56a999", 0.4)
    view.face(rounded(x + 127, y + 336, 104, 34, 9, 9, 3, 3), "#21335f", "#7ac6a7", 0.12)
    view.face(rounded(x + 12, y + 367, 228, 49, 4), "#15213f", "#1c5b64", 0.22)
    view.face(rounded(x - 6, y + 320, 33, 97, 15, 15, 7, 7), "#1a294c", "#21656d", 0.72)
    view.face(rounded(x + 225, y + 320, 33, 97, 15, 15, 7, 7), "#1a294c", "#45a794", 0)

    # ---- the still life
    still = plan["still"]
    view.path(oval(still[0] + 80 * still[2] + 14, still[1], 92 * still[2], 7), {"fill-color": NIGHT, "opacity": 70})
    view.face(BRANCHES, "#111a33", "#7c472b", 0, still)
    view.face(LEAF, "#14203c", "#7b9549", 0, still)
    view.face(LEGS, "#0f1730", "#85482c", 0, still)
    view.face(CHEST, "#152040", "#c47f4a", 0, still)
    view.face(rounded(22, -112, 54, 25, 3) + rounded(82, -112, 54, 25, 3), "#121b38", "#ab683a", 0, still)
    view.face(oval(49, -99, 3, 3) + oval(109, -99, 3, 3), "#1f2b50", "#f8d38e", 0, still)
    view.path(JUG + HANDLE, {"class": lit("clay")}, still)
    view.face(GLAZE, "#1a2340", "#bd5f3c", 0, still)
    view.face(MOUTH, "#131a33", "#764834", 0, still)

    # ---- the low table: its top is the first thing the light lands on
    view.face(f"M{table_x - 52} {table_y}L{table_x - 44} {table_y}L{table_x - 58} {table_y + 38}L{table_x - 63} {table_y + 38}Z"
              f"M{table_x + 44} {table_y}L{table_x + 52} {table_y}L{table_x + 63} {table_y + 38}L{table_x + 58} {table_y + 38}Z", "#0a1022", "#653324")
    view.face(oval(table_x, table_y + 4, table_r, 13), "#0c1329", "#85482c")
    view.path(oval(table_x, table_y, table_r, 13), {"class": lit("clay")})

    # ---- the lamp
    cord = down(top - 60)
    view.add("box", (0, 0, 2, 2), {"background-color": "#080c1c"}, at=[across(lamp), f"{{({cord}+{down(travel)}*y)/2}}"],
             size=[2, f"{{({cord}+{down(travel)}*y)*1%}}"])
    for outline, paint in ((HOOD, {"class": lit("hood")}), (oval(0, 0, 66, 9), {"fill-color": "#111834"}),
                           (oval(0, 0, 66, 9), {"class": [lit("bulb"), faded("clamp(l*10,0,1)")]}),   # the filament glows before it lights anything
                           ("M-1 4L1 4L1 24L-1 24Z", {"fill-color": "#7d5a3a"})):
        view.path(outline, paint, (lamp, top, 1))
        view.children[-1]["at"] = beside(lamp, view.bounds[1] + view.bounds[3] / 2)

    group = {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "binding": {
        "y": {"expr": "level/100", "ease": {"timing-function": "ease-out", "duration": 520}},
        "l": {"expr": "level*online/100", "ease": {"timing-function": "ease-out", "duration": 420}},
        "r": {"expr": "pow(level*online/100,0.75)", "ease": {"timing-function": "ease-out", "duration": 520}},
        "g": {"expr": "globe", "ease": {"timing-function": "ease-out", "duration": 360}}}}
    # ---- what a finger can do
    motion = {"timing-function": "ease-out", "duration": 520}
    glow = {"background-opacity": 38, "duration": [90, 420]}
    grab = {"type": "box", "id": "pull", "at": [across(lamp), down(top - 9 + travel / 2)], "width": f"{plan['grab']}%", "height": f"{down(travel)}%",
            "disabled": "{online == 0}",
            "drag": {"mode": "relative", "slop": "2mm", "start": "press", "pressed": "held", "zone": {"pad": "12mm"},
                     "y": {"set": "level", "min": 0, "max": 100, "step": 1}},
            "on": {"drag": "lamp.level", "drag-end": "lamp.level"},   # beside the lamp it moves at once; on it a tap is told apart first
            "children": [
                {"type": "box", "id": "lamp", "at": [50, {"expr": "level", "ease": motion}], "width": 136, "height": 110, "zone": {"pad": "8mm"},
                 "on": {"tap": {"set": {"level": "{level > 0 ? 0 : 70}"}, "emit": "lamp.level"}},
                 "children": [{"type": "box", "at": [50, 50], "width": 122, "height": 3, "border-radius": 1, "background-color": "#ffd890", "background-opacity": 0,
                               "while": [{"state": "pressed", "background-opacity": 40, "duration": [60, 420]}]}]}]}
    # above the shade, where the finger does not cover it; a node of its own, as the grab box cuts its children
    reading = {"type": "label", "id": "reading", "at": [across(lamp + 48), {"expr": f"{down(top - 74)}+{down(travel / 100)}*level", "ease": motion}],
               "text": "{round(level)} %", "reserve": "100 %", "font": "title", "color": "#fff3dc", "opacity": 0,
               "while": [{"state": "{held == 1}", "opacity": 100, "duration": [90, 420]}]}
    held = {"at": [across(lamp), {"expr": f"{down(top + 29)}+{down(travel / 100)}*level", "ease": motion}]}
    halo = {"type": "box", **held, "width": 32, "height": 32, "border-radius": 16, "background-color": "#fff3cf", "background-opacity": 0,
            "while": [{"state": "{held == 1}", **glow}]}
    knob = {"type": "box", "id": "knob", **held, "width": 15, "height": 15, "border-radius": 8, "background-color": "#e3a552",
            "border-width": 2, "border-color": "#7d5a3a",
            "while": [{"state": "{held == 1}", "background-color": "#fff3cf", "duration": [60, 420]},
                      {"state": "{online == 0}", "background-color": "#33406a", "border-color": "#26304f"}]}
    touch = {"type": "box", "id": "globe", "at": [across(max(globe_x, 40)), down(globe_y)], "width": "12mm", "height": "12mm", "border-radius": "6mm",
             "while": [{"state": "pressed", "background-color": "#ffd9d0", "background-opacity": 22, "duration": [0, 240]}],
             "background-color": "#ffd9d0", "background-opacity": 0,
             "on": {"tap": {"set": {"globe": "{globe == 1 ? 0 : 1}"}, "emit": "globe.set"}}}
    note = {"type": "label", "at": [across(lamp), f"{{{down(top + 56)}+{down(travel)}*level/100}}"], "text": "{note}", "font": "body", "color": "#aebbe6",
            "opacity": 0, "while": [{"state": "{online == 0}", "opacity": 100, "duration": [420, 200]}]}
    classes = {"light": {"background-color": WALL, "fill-glow": 100}}
    classes |= {f"o{step * 4}": {"opacity": step * 4} for step in range(STEPS + 1)}
    drawn = str(wall.children + view.children)
    for name, colours in RAMPS.items():
        if f"'{name}{{" not in drawn:
            continue
        for step, colour in enumerate(colours):
            key = "background-color" if name in ("wide", "warm", "near", "pool", "spot") else "fill-color"
            classes[f"{name}{step}"] = {key: colour}
    return {"lumilang": 1, "id": plan["name"], "classes": classes,
            "root": styled({"type": "box", "width": "fill", "height": "fill", "padding": 0, "background-color": WALL, "children": [
                {**group, "children": wall.children}, sky, {**group, "children": view.children}, halo, knob, reading, note, grab, touch]})}


STATE = {"level": 12, "globe": 0, "online": 1, "held": 0, "note": "No answer from the lamp"}

if __name__ == "__main__":
    from _common import main  # noqa: E402
    main(__file__, lambda: room(WIDE), STATE, docs={"square": lambda: room(SQUARE)}, extra={
        "evening_lamp-off.state.json": {**STATE, "level": 0},
        "evening_lamp-full.state.json": {**STATE, "level": 100},
        "evening_lamp-both.state.json": {**STATE, "level": 60, "globe": 1},
        "evening_lamp-away.state.json": {**STATE, "level": 60, "online": 0}})
