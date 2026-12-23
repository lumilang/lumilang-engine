#!/usr/bin/env python3
"""Generate the aquarium: the panel is the front glass of a planted tank, and every reading stands beside its thing.

`lettering.json` holds the figures and words as outlines (Hanken Grotesk Medium, SIL Open Font License), in
hundredths of the em from the baseline.
"""
import json
import math
import random
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
from _common import main  # noqa: E402
from _instrument import inline_single_use  # noqa: E402

WIDTH, HEIGHT = 800, 480
LETTERS = json.loads((HERE / "lettering.json").read_text())
# The keys after `ty` are names the groups work out for themselves; a checker wants them declared.
STATE = {"temp": 24.6, "want": 24.5, "sun": 13.25, "oxy": 7.9, "pump": 60, "ph": 6.8, "level": 98, "days": 12, "fed": 810,
         "feeding": 0, "full": 0, "pull": 0, "online": 1, "here": 0, "tx": 45, "ty": 50,
         **{name: 0 for name in ("l1", "l2", "x1", "x2", "x3", "y1", "y2")}}

FILLED = {"wood": "#432826", "wood_lit": "#c07d4e", "wood_far": "#7c4a38", "sand": "#dcd9a2", "sand_far": "#8fae7f",
          "blade_far": "#1a7a5e", "blade": "#2f9a4a", "blade_lit": "#9ade58", "leaf_near": "#083f35", "leaf": "#13703f",
          "leaf_lit": "#5bcb66", "fish": "#ff5633", "fish_lit": "#ffc27a", "ink": "#f3ffe2", "wave": "#eaffdc",
          "rock": "#28564f", "rock_lit": "#8bb49c", "air": "#0b3a31", "off": "#5b7f74"}
BOXED = {"hood": "#04211c", "rail": "#0e3f35", "filter": "#0a3a32", "slot": "#062a25", "sponge": "#6fbf6a", "dirt": "#7a5a34"}
ROUNDED = {"float": ("#ff9d5c", 4), "cap": ("#fff0cf", 4), "flake": ("#ffd08a", 1), "eye": ("#0a1614", 2), "bubble": ("#d9f5cf", 8),
           "hot": ("#ff5633", 3), "acid": ("#f2d24a", 12), "good": ("#8fdc4e", 12), "base": ("#3a9bd8", 12), "mute": ("#5b7f74", 12)}
WATER = {"background-color": "#55c08e", "gradient-via": "#14634d", "gradient-via-at": 24, "gradient-to": "#0d5142", "gradient-direction": "to-bottom"}

# The day: hour, what lies over the tank and how much of it, the light's own colour.
DAY = [(6, "#0d2f52", 56, "#a8805a"), (8, "#b58a20", 17, "#ffdca0"), (10.5, "#c8f0a0", 2, "#fffbe0"), (16, "#c8f0a0", 2, "#fffbe0"),
       (18.5, "#c47c1e", 20, "#ffbf78"), (20.5, "#1c2f62", 46, "#e0805c"), (22, "#041838", 60, "#b4d2ff"), (23, "#03143a", 66, "#b4d2ff")]
STEPS = 20   # looks an hour, while the light changes: 6:00 to 10:30 and 16:00 to 22:00
HOURS = [6 + step / STEPS if step <= 4.5 * STEPS else 11.5 + step / STEPS for step in range(int(10.5 * STEPS) + 1)]
LOOK = "round((clamp(sun,6,10.5)+clamp(sun,16,22)-22)*%d)" % STEPS
STRENGTH = "{'o'}{round(sun<8?9+(sun-6)*2:sun<10.5?13+(sun-8):sun<16?16:min(18,16+(sun-16)*0.8)-max(0,sun-18.5)*0.8)}"
LAMP = "235+(sun-6)*29.1"
SURFACE = "(48+(100-lv)*2.4)"   # px from the top: the water sinks as it evaporates


def blend(first, second, share, first_weight=1, second_weight=1):
    a, b = (1 - share) * first_weight, share * second_weight
    return "#" + "".join(f"{round((int(first[k:k + 2], 16) * a + int(second[k:k + 2], 16) * b) / (a + b)):02x}" for k in (1, 3, 5))


def classes():
    found = {name: {"fill-color": color} for name, color in FILLED.items()}
    found |= {name: {"background-color": color} for name, color in BOXED.items()}
    found |= {name: {"background-color": color, "border-radius": radius} for name, (color, radius) in ROUNDED.items()}
    for step, hour in enumerate(HOURS):
        before, after = next((a, b) for a, b in zip(DAY, DAY[1:]) if hour <= b[0])
        share = (hour - before[0]) / (after[0] - before[0])
        found[f"n{step}"] = {"fill-color": blend(before[1], after[1], share, before[2], after[2]), "opacity": round(before[2] + (after[2] - before[2]) * share)}
        found[f"b{step}"] = {"fill-color": blend(before[3], after[3], share)}
    found |= {f"o{percent}": {"opacity": percent} for percent in range(9, 19)}
    return found | {
        "water": WATER, "say": {"color": "#f3ffe2", "font": "body"}, "veil": {"fill-color": "#0c2f2c", "opacity": 72},
        "tube": {"background-color": "#eafff0", "opacity": 26, "border-radius": 8}, "bulb": {"background-color": "#eafff0", "opacity": 34, "border-radius": 17},
        "mark": {"background-color": "#eaffdc", "opacity": 30}, "sheet": {"background-color": "#d8ffc0", "opacity": 16},
        "ring": {"background-opacity": 0, "border-color": "#f3ffe2", "border-width": 2, "border-radius": 60},
        "wash": {"background-color": "#f3ffe2", "background-opacity": 0, "while": [{"state": "pressed", "background-opacity": 18}]}}


# ---- outlines in screen pixels, each written as a path no larger than itself

def number(value, places=1):
    text = f"{value:.{places}f}".rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


def at(x, y):
    return [round(x * 100 / WIDTH, 2), round(y * 100 / HEIGHT, 2)]


def straight(points):
    return [(point, None, None, points[(k + 1) % len(points)]) for k, point in enumerate(points)]


def smooth(points, sharp=()):
    """A closed curve through `points`; the ones in `sharp` stay corners."""
    count = len(points)

    def lean(k):
        if k % count in sharp:
            return 0, 0
        (x0, y0), (x1, y1) = points[(k - 1) % count], points[(k + 1) % count]
        return (x1 - x0) / 3, (y1 - y0) / 3
    pieces = []
    for k in range(count):
        (x0, y0), (x1, y1), (a, b), (c, d) = points[k], points[(k + 1) % count], lean(k), lean(k + 1)
        pieces.append(((x0, y0), (x0 + a, y0 + b), (x1 - c, y1 - d), (x1, y1)))
    return pieces


def along(piece, share):
    start, first, second, end = piece
    if first is None:
        return tuple(a + (b - a) * share for a, b in zip(start, end))
    rest = 1 - share
    return tuple(rest ** 3 * a + 3 * rest * rest * share * b + 3 * rest * share * share * c + share ** 3 * d for a, b, c, d in zip(start, first, second, end))


def path(paint, *curves, **keys):
    reached = [along(piece, step / 10) for curve in curves for piece in curve for step in range(11)]
    left, top = (math.floor(max(min(p[axis] for p in reached), 0)) for axis in (0, 1))
    wide, high = (math.ceil(min(max(p[axis] for p in reached), side)) - start for axis, side, start in ((0, WIDTH, left), (1, HEIGHT, top)))
    wide, high = wide + wide % 2, high + high % 2

    def put(point):
        x, y = number(point[0] - left), number(point[1] - top)
        return x + ("" if y[0] == "-" else " ") + y
    drawn = ""
    for curve in curves:
        drawn += "M" + put(curve[0][0])
        for start, first, second, end in curve[:-1] if curve[-1][1] is None else curve:
            drawn += "L" + put(end) if first is None else "C" + " ".join((put(first), put(second), put(end)))
        drawn += "Z"
    return {"type": "path", "class": paint, "d": drawn, "view": [0, 0, wide, high], "width": wide, "height": high, "at": at(left + wide / 2, top + high / 2), **keys}


def blade(x, y, height, width, bend, curl=0):
    """A blade of grass from its root: the whole, and its lit half."""
    left, right, middle = [], [], []
    for step in range(6):
        share = step / 5
        centre, half = x + bend * share * share + curl * math.sin(share * math.pi), width / 2 * (1 - share ** 2.2 * .94)
        left.append((centre - half, y - height * share))
        right.append((centre + half, y - height * share))
        middle.append((centre + half * .1, y - height * share))
    return [smooth(left + other[::-1], (0, 5, 6, 11)) for other in (right, middle)]


def leaf(x, y, length, width, angle):
    """A leaf from its stalk: the whole, and its upper, lit half."""
    cosine, sine = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    top = [(0, 0), (length * .3, -width * .5), (length * .68, -width * .42), (length, 0)]
    return [smooth([(x + u * cosine - v * sine, y + u * sine + v * cosine) for u, v in top + under], (0, 3))
            for under in ([(length * .7, width * .36), (length * .3, width * .42)], [(length * .5, -width * .04)])]


def plants(shape, paint, lit, items):
    drawn = [shape(*item) for item in items]
    return [path(paint, *[whole for whole, _ in drawn])] + ([path(lit, *[half for _, half in drawn])] if lit else [])


def box(paint, x, y, width, height, **keys):
    return {"type": "box", "class": paint, "width": width, "height": height, "at": at(x + width / 2, y + height / 2), **keys}


def shapes(name, children, **keys):
    return {"type": "shapes", "id": name, "width": "100%", "height": "100%", "children": children, **keys}


def eased(expression, duration, curve="linear"):
    return {"expr": expression, "ease": {"duration": duration, "timing-function": curve}}


# ---- what stands still, drawn once into the scene's copy

def scene():
    dice = random.Random(4)

    def roll(low, high):
        return round(dice.uniform(low, high), 1)
    drawn = plants(blade, "blade_far", None, [(560 + k * 17 + roll(-5, 5), 446, roll(240, 350), roll(12, 17), roll(-60, 30), roll(-10, 14)) for k in range(9)])
    drawn += plants(blade, "blade", "blade_lit", [(640 + k * 15, 446, roll(150, 250), 14, roll(-60, 10), 8) for k in range(5)])
    drawn += [path("sand_far", smooth([(-20, 440), (160, 428), (330, 438), (520, 422), (700, 408), (820, 402), (820, 500), (-20, 500)], (0, 5, 6, 7)))]
    used = "94*clamp((30-days)/30,0,1)"   # the sponge browns from below, 30 days a wash
    drawn += [box("filter", 712, 96, 88, 344), box("slot", 724, 184, 64, 102), box("sponge", 728, 188, 56, 94),
              {"type": "box", "class": "dirt", "width": 56, "height": f"{{{used}}}", "at": [94.5, f"{{(282-{used}/2)/4.8}}"]}]
    drawn += [box("slot", 728, y, 56, 5) for y in range(204, 276, 19)]
    drawn += [path("wood", smooth([(800, 346), (720, 338), (650, 312), (590, 266), (540, 206), (500, 180), (440, 172), (404, 152), (446, 186), (496, 198), (520, 228),
                                   (486, 234), (430, 264), (380, 270), (440, 282), (504, 260), (545, 264), (570, 302), (560, 352), (520, 402), (478, 448), (560, 442),
                                   (600, 398), (640, 376), (700, 390), (760, 424), (800, 434)], (0, 7, 13, 20, 26))),
              path("wood_lit", smooth([(800, 346), (720, 338), (650, 312), (590, 266), (540, 206), (500, 180), (440, 172), (404, 152), (440, 179), (498, 188), (536, 218),
                                       (584, 278), (644, 326), (716, 352), (800, 362)], (0, 7, 14))),
              path("wood_far", smooth([(380, 270), (430, 264), (486, 234), (520, 228), (530, 242), (490, 250), (436, 274)], (0,)))]
    drawn += plants(leaf, "leaf", "leaf_lit", [(600, 270, 74, 34, -120), (604, 272, 82, 36, -75), (612, 276, 78, 34, -30),
                                               (500, 184, 46, 22, -140), (504, 184, 50, 24, -85), (508, 188, 46, 22, -35)])
    drawn += plants(leaf, "blade", "blade_lit", [(462 + k * 9, 462, 64 - abs(k - 3) * 8, 13, -90 + (k - 3) * 13) for k in range(7)])
    for outline, lit in (([(424, 462), (434, 436), (462, 428), (492, 442), (500, 462)], (460, 446)), ([(330, 456), (346, 412), (384, 396), (424, 414), (446, 456)], (380, 420))):
        drawn += [path("rock", smooth(outline, (0, 1, 2, 4))), path("rock_lit", smooth(outline[1:4] + [lit], (0, 1, 2)))]
    drawn.append(path("sand", smooth([(-20, 456), (120, 442), (300, 450), (420, 456), (560, 444), (640, 456), (420, 478), (200, 496), (-20, 500)], (0, 8))))   # over every foot, so that all of it stands in the sand
    drawn += plants(leaf, "leaf_near", None, [(800, 476, 150, 44, -150), (790, 486, 130, 40, -120), (740, 492, 120, 36, -165), (690, 496, 110, 34, -140), (812, 436, 120, 40, -165)])
    drawn += plants(blade, "leaf_near", None, [(-6 + k * 13, 486, roll(60, 120) - k * 8, 14, 22 - k * 3, 4) for k in range(6)])
    drawn.append({"type": "box", "class": "sheet", "width": "100%", "height": 44, "at": [50, f"{{({SURFACE}+22)/4.8}}"]})
    return {"type": "box", "id": "scene", "class": "water", "cache": True, "width": "100%", "height": "100%", "at": [50, 50],
            "children": [shapes("still", drawn, binding={"lv": "{level}"})]}


# ---- the shoal: three fish and two, each a place of its own round one point that swims

FISH_WIDE, FISH_HIGH, FISH_LONG = 104, 60, 36
GASP, SPREAD = "clamp(4.4-oxy*0.8,0,1)", "clamp(temp*0.35-6.9,0.3,1)"   # at the surface under 5.5 mg/l; close together under 22 degrees
CALLED = "min(1,(here||feeding)+250*l2)"   # 1 while a finger or food calls, then fading: l1 and l2 remember it for some seconds
DEGREES = "g.uptime*0.0128571*(1-i%3*0.111111)+i*137.5+TURNED"
SIDE = f"clamp((x2-x3+s*0.75*cos({DEGREES}))*1.7,-1,1)"   # the side a fish shows, from its speed: 1 swims right, 0 head on, -1 left
BELLY = [(1, .03), (.7, -.1), (.2, -.16), (-.35, -.1), (-.8, -.02), (-.8, .06), (-.4, .22), (.1, .34), (.55, .27), (.86, .13)]
BACK = [(1, .03), (.82, -.14), (.5, -.28), (.05, -.33), (-.4, -.2), (-.8, -.06), (-1.3, -.34), (-1.14, .02), (-1.26, .38), (-.8, .06), (-.35, -.02), (.2, -.09), (.7, -.02)]


def fish_point(along_body, across, way):
    x, y = round(50 + way * along_body * FISH_LONG * 100 / FISH_WIDE, 1), round(50 + across * FISH_LONG * 100 / FISH_HIGH, 1)
    return [f"{{{x}+{2.6 * way}*sin(g.uptime*0.42+x3*16)}}" if along_body < -1 else x, y]   # the tail beats, faster as it swims


def shoal(which):
    binding = {"l1": eased("here||feeding", 2000), "l2": eased("l1", 2000),
               "x1": eased(f"(1-{CALLED})*(38-6*{GASP}+(17-10*{GASP})*sin(g.uptime*0.0085714))+{CALLED}*clamp(tx,14,72)", 420),
               "x2": eased("x1", 420), "x3": eased("x2", 420),
               "y1": eased(f"58-42*{GASP}+22*(online==0)+{CALLED}*(clamp(ty,20,84)-58+42*{GASP})", 600), "y2": eased("y1", 600),
               "s": f"{{{SPREAD}+min(1,l2*80)*(0.6-{SPREAD})}}"}
    across, down = (("i*15-19", "(i%2*17-13)"), ("i*13-8", "(12-i%2*13)"))[which]
    size = "(0.84+(i+3)%4*0.08)" if which else "(0.84+i%4*0.08)"
    x, y = f"x3+s*({across}+5*sin({DEGREES}))", f"y2+s*({down}*min(1,y2*0.03-0.2)+3*cos(g.uptime*0.01+i*137.5))"
    each = [{"type": "polygon", "class": paint, "at": [f"{{{x}}}", f"{{{y}}}"], "width": f"{{{FISH_WIDE}*{size}*max(0.13,{sign}{SIDE})}}", "height": f"{{{FISH_HIGH}*{size}}}",
             "rotate": f"{{{SIDE}*(clamp((y1-y2)*7,-28,28)-max(0,24-y2)*2.6)}}", "points": [fish_point(*point, way) for point in outline], "hidden": f"{{{SIDE}{unseen}}}"}
            for way, sign, unseen in ((1, "", "<0"), (-1, "-", ">=0")) for paint, outline in (("fish", BELLY), ("fish_lit", BACK))]
    each.append({"type": "box", "class": "eye", "width": 4, "height": 5, "at": [f"{{{x}+2.79*{SIDE}}}", f"{{{y}-0.5+abs({SIDE})*(clamp((y1-y2)*0.56,-2.2,2.2)-max(0,24-y2)*0.21)}}"]})
    text = json.dumps(each).replace("+TURNED", "+52.5" if which else "")
    return shapes(f"shoal{which}", [{"type": "repeat", "count": 3 - which, "children": json.loads(text)}], binding=binding)


# ---- light, bubbles, surface, food

def plane(left, right, foot_left, foot_right, sway, phase):
    """A plane of light from the lamp to the sand; where the lamp stands leans it."""
    top = [[f"{{(lx+{x})/8}}", f"{{{SURFACE}/4.8}}"] for x in (left, right)]
    foot = [[f"{{(lx+{x}+(lx-400)*-0.45+{sway}*sin(g.uptime*0.003+{phase}))/8}}", 100] for x in (foot_right, foot_left)]
    return {"type": "polygon", "class": [f"{{'b'}}{{{LOOK}}}", STRENGTH], "points": top + foot}


def moving():
    risen = "wrap(g.uptime/(3000+(i%4==1)*360+(i%4==2)*600+(i%4==3)*1200)+i*0.618,1)"
    whole = [[0, 10], [100, 10], [100, 100], [0, 100]]   # a polygon blends the whole glass cheaper than a box
    wave = {"repeat": {"count": 13, "period": 1000, "x": "{i/(total-1)*100}",
                       "y": f"{{({SURFACE}+1.6*sin(floor(g.uptime/120)*7+i*95)+1.2*sin(floor(g.uptime/120)*5-i*70))/4.8}}"}}
    water = [[100, f"{{{SURFACE}/4.8}}"], [0, f"{{{SURFACE}/4.8}}"]]
    level = {"lv": "{level}"}
    food = {"type": "box", "class": "flake", "height": 4}
    return [
        shapes("bubbles", [{"type": "repeat", "count": 5, "children": [
            {"type": "box", "class": "bubble", "width": "{5+i%3*2}", "height": "{5+i%3*2}", "hidden": "{i>=n}",
             "at": ["{(688+6*sin(g.uptime*0.2+i*77))/8}", f"{{(432-{risen}*(432-{SURFACE}))/4.8}}"]}]}], binding={**level, "n": "{online*pump*0.05}"}),
        shoal(0), shoal(1),
        shapes("day", [{"type": "polygon", "points": whole, "class": [f"{{'n'}}{{{LOOK}}}"], "hidden": "{sun>10.4&&sun<16.1}"},
                       {"type": "polygon", "points": whole, "class": "veil", "hidden": "{online==1}"}]),
        shapes("light", [plane(-60, -14, -190, 10, 0, 0), plane(34, 88, 180, 350, 17, 170)],
               binding={**level, "lx": f"{{{LAMP}}}"}, hidden="{online==0}"),
        shapes("surface", [{"type": "polygon", "class": "air", "points": [[0, 0], [100, 0], *water]},
                           {"type": "polygon", "class": "wave", "points": [wave, *([x, y.replace("/4.8", "/4.8+0.63")] for x, y in water)]}], binding=level),
        shapes("food", [{"type": "box", "class": "float", "width": 60, "height": 9, "at": [41.25, f"{{({SURFACE}+1)/4.8}}"]},
                        {"type": "box", "class": "cap", "width": 44, "height": 9, "at": [41.25, f"{{({SURFACE}-6+pull*0.1)/4.8}}"], "hidden": "{full==0}"},
                        {"type": "repeat", "count": 6, "children": [{**food, "width": "{6+i%2*2}", "hidden": "{feeding||full}",
                            "at": ["{(330+(i%3-1)*7+(i>2)*4)/8}", f"{{({SURFACE}-3-(i>2)*3+pull*1.3+(i%2)*pull*0.06)/4.8}}"]}]},
                        {"type": "repeat", "count": 9, "children": [{**food, "width": "{5+i%3*2}", "hidden": "{feeding==0||sunk>0.5+i%5*0.08+i*0.015}",
                            "at": ["{(330+(i-4)*(3+sunk*11)+5*sin(sunk*500+i*90))/8}", f"{{({SURFACE}+56+sunk*(80+(i*5) % 4*24))/4.8}}"]}]}],
               binding={**level, "sunk": eased("feeding+0*g.uptime", 2000)}),
        shapes("hood", [box("mark", 0, 53, 800, 1), box("hood", 0, 0, 800, 30), box("rail", 226, 17, 524, 3),
                        {**path([f"{{online?'b':'off'}}{{online?{LOOK}:''}}"], straight([(12, 0), (132, 0), (144, 12), (0, 12)])), "at": [f"{{({LAMP})/8}}", 5]}])]


# ---- readings and touch

PLACE, POINT = 56, 26   # a figure's width and a point's, hundredths of the em
FOUR = 4 * PLACE + POINT


def figure():
    """Four places from the right, each showing one of ten outlines; `dot` 1 is a decimal point, 2 a colon."""
    places = [{"type": "repeat", "count": 4, "children": [
        {"type": "path", "class": "ink", "d": outline, "view": [0, -80, wide, 100], "width": f"{wide * 100 / FOUR:.2f}%", "height": "100%",
         "at": [f"{{({FOUR - PLACE / 2:g}-i*{PLACE}-(i>=dot)*(dot>0)*{POINT})*{100 / FOUR:g}}}", 50],
         "hidden": f"{{/online==0||(i>least&&v<pow(10,i))||floor(v/pow(10,i))%10!={digit}}}"}]} for digit, (outline, wide) in enumerate(LETTERS["digits"])]
    marks = [{"type": "path", "class": "ink", "hidden": f"{{dot!={after}||/online==0}}", "d": LETTERS[mark], "view": [0, -80, POINT, 100], "width": f"{POINT * 100 / FOUR:.2f}%",
              "height": "100%", "at": [round((FOUR - after * PLACE - POINT / 2) * 100 / FOUR, 2), 50]} for after, mark in ((1, "."), (2, ":"))]
    return {"params": {"v": None, "dot": 0, "least": 0}, "root": {"type": "shapes", "children": places + marks}}


def reading(name, value, right, baseline, size, dot=0, **keys):
    wide = round(FOUR * size / 100)
    return {"type": "figure", "id": name, "v": value, "dot": dot, "least": dot, "width": wide, "height": size, "at": at(right - wide / 2, baseline - .3 * size), **keys}


def word(text, x, baseline, size, end=False):
    advance, parts = LETTERS["words"][text]
    em, left = size / 100, x - advance * size / 100 if end else x
    return [{"type": "path", "class": "ink", "hidden": "{online==0}", "d": outline, "view": [-6, -96, wide, 122], "width": round(wide * em), "height": round(122 * em),
             "at": at(left + (start + wide / 2) * em, baseline - 35 * em)} for outline, start, wide in parts]


def readings(says):
    warm = "(clamp(temp,20,28)-20)*16"
    fault = "{online==0?1:full&&pull>1?2:oxy<5?3:temp<22?4:temp>27.5?5:level<90?6:days<=0?7:0}"
    words = [("°", 220, 166, 84), ("pH", 156, 400, 18), ("mg/l O", 779, 166, 17, True), ("2", 780, 170, 12), (says["days"], 788, 322, 17, True),
             (says["fed"], 441, 45, 18, True), ("%", 790, 45, 18, True), (says["water"], 738, 45, 18, True)]
    return [
        shapes("heater", [box("tube", 27, 206, 14, 150), {"type": "box", "class": "hot", "width": 6, "hidden": "{online==0}", "height": f"{{8+{warm}}}", "at": [4.25, f"{{(346-{warm}/2)/4.8}}"]},
                          {"type": "box", "class": "cap", "width": 28, "height": 9, "at": [4.25, "{(346-(want-20)*16)/4.8}"]}]),
        shapes("drop", [box("bulb", 62, 372, 34, 34), box(["{online==0?'mute':ph<6.2?'acid':ph>7.4?'base':'good'}"], 67, 377, 24, 24)]),
        shapes("ripple", [{"type": "box", "class": "ring", "width": "{18+r*50}", "height": "{18+r*50}", "at": ["{tx}", "{ty}"], "hidden": "{r<0.02}"}],
               binding={"r": eased("here+0*g.uptime", 420, "ease-out")}),
        shapes("words", [part for item in words for part in word(*item)]),
        shapes("say", [{"type": "label", "class": "say", "text": text, "anchor": [0, 50], "at": [7.75, 39.79], "hidden": f"{{m!={k + 1}}}"} for k, text in enumerate(says["faults"])],
               binding={"m": fault}),
        reading("f_temp", "{round(temp*10)}", 222, 166, 84, 1), reading("f_clock", "{floor(sun)*100+floor((sun%1)*60+0.01)}", 128, 24, 24, 2),
        reading("f_oxy", "{round(oxy*10)}", 788, 146, 36, 1), reading("f_level", "{round(level)}", 771, 45, 18), reading("f_ph", "{round(ph*10)}", 150, 400, 34, 1),
        reading("f_days", "{max(days,0)}", 746, 322, 26), reading("f_fed", "{fed}", 490, 45, 18, 2),
        {**reading("f_want", "{round(want*10)}", 106, 0, 26, 1), "at": [9.19, "{(353-(want-20)*16)/4.8}"], "hidden": "{abs(want-temp)<0.3||online==0}"}]


def touch(name, x, y, width, height, drag, on=None):
    return {"type": "box", "id": name, "width": width, "height": height, "at": at(x + width / 2, y + height / 2), "drag": drag, **({"on": on} if on else {})}


def controls():
    return [
        touch("glass", 0, 0, 800, 480, {"x": {"set": "tx", "min": 0, "max": 100, "step": 1}, "y": {"set": "ty", "min": 0, "max": 100, "step": 1}, "start": "press", "pressed": "here"}),
        touch("t_heat", 0, 218, 62, 128, {"y": {"set": "want", "min": 20, "max": 28, "step": .5, "direction": "to-top"}, "mode": "relative"}, {"drag-end": "heat.set"}),
        touch("t_light", 160, 0, 640, 42, {"x": {"set": "sun", "min": 6, "max": 23, "step": .05, "travel": "93.8mm"}, "mode": "relative"}, {"drag": "light.set", "drag-end": "light.set"}),
        touch("t_food", 270, 40, 120, 66, {"y": {"set": "pull", "min": 0, "max": 100, "step": 1, "travel": "24.6mm", "threshold": 45, "rest": 0,
                                                 "ease": {"duration": 900, "timing-function": "ease-out"}}, "mode": "relative", "release": "spring"},
              {"threshold": {"set": {"feeding": "{full?0:1}", "tx": 46, "ty": 47}, "emit": "feed.give"}}),
        touch("t_pump", 656, 96, 60, 340, {"y": {"set": "pump", "min": 0, "max": 100, "step": 10, "direction": "to-top"}, "mode": "relative"}, {"drag-end": "pump.set"}),
        {"type": "box", "id": "t_filter", "class": "wash", "width": 88, "height": 240, "at": at(756, 216), "disabled": "{days>0}", "on": {"tap": "filter.washed"}}]


ENGLISH = {"days": "days", "fed": "fed", "water": "water", "faults": [
    "The tank does not answer", "That was enough for today", "Too little air. Pull the bubbles up", "Too cold for them", "Too warm for them",
    "Time to top up the water", "Wash the filter, then tap it"]}
GERMAN = {"days": "Tage", "fed": "gefüttert", "water": "Wasser", "faults": [
    "Das Becken antwortet nicht", "Das war genug für heute", "Zu wenig Luft. Zieh die Blasen hoch", "Zu kalt für sie", "Zu warm für sie",
    "Zeit, Wasser nachzufüllen", "Filter waschen, dann antippen"]}


def build(says=ENGLISH):
    return inline_single_use({"lumilang": 1, "id": "aquarium", "classes": classes(), "components": {"figure": figure()},
            "root": {"type": "box", "id": "tank", "width": "100%", "height": "100%", "children": [scene(), *moving(), *readings(says), *controls()]}})


if __name__ == "__main__":
    sys.exit(main(__file__, build, STATE, docs={"de": lambda: build(GERMAN)}))
