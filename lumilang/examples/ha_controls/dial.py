"""ha_controls on a round panel: everything by angle and radius. One band runs along the rim, an open arc that is the slider and five buttons as
wide as it; in the middle a disc says what the chosen device does. Angles are degrees clockwise from three o'clock, radii pixels of the 466 px glass."""
import json
import math
import re
from pathlib import Path

FIGURES = json.loads((Path(__file__).absolute().parent / "figures.json").read_text())   # Figtree Medium (OFL-1.1), 1000 units an em
SIZE, BAND, WIDE, DISC = 466, 185, 76, 252   # the glass, the band's middle and width, the disc
APART = 36   # degrees between two buttons: 9 mm at the band's middle
START, END = 191, 349   # the arc's two ends; its round caps stop as far from the outer buttons as the disc from the band
TOUCH = 117   # where the disc's touch ends and the band's begins: each is 9 mm deep
STEP = 2   # degrees of one slice of the lit part
LEVELS = ("ceiling", "floor", "blind")
GRIP = "M-16 -3.5L16 -3.5C20.6 -3.5 20.6 3.5 16 3.5L-16 3.5C-20.6 3.5 -20.6 -3.5 -16 -3.5Z"   # Home Assistant's white handle, along the radius
GLIDE = {"timing-function": "ease-out", "duration": 420}


def night(**look):
    return {"state": "{dark}", **look, "duration": 0}


def spot(radius, angle, size=SIZE):
    """A point of a box around the middle, in percent."""
    return [round(50 + 100 * radius * turn(math.radians(angle)) / size, 2) for turn in (math.cos, math.sin)]


def sector(start, end, inner, outer, size=SIZE, pieces=1, middle=(0, 0)):
    """A piece of the band as a touch area: convex slices, in percent of a box `size` wide whose centre is `middle`."""
    share = (end - start) / pieces

    def at(radius, angle):
        return [round(50 + 100 * (radius * turn(math.radians(angle)) - off) / size, 2) for turn, off in zip((math.cos, math.sin), middle)]
    return [{"shape": "poly", "points": [at(inner, start + share * piece), at(outer, start + share * piece), at(outer / math.cos(math.radians(share / 2)), start + share * (piece + 0.5)),
                                         at(outer, start + share * (piece + 1)), at(inner, start + share * (piece + 1))]} for piece in range(pieces)]


def mixed(first, second, share):
    """A colour `share` of the way from the first to the second."""
    return "#" + "".join(f"{round(int(first[at:at + 2], 16) * (1 - share) + int(second[at:at + 2], 16) * share):02x}" for at in (1, 3, 5))


def stroke(points, colour, width, **more):
    return {"type": "line", "points": points, "style": {"stroke-color": colour, "stroke-width": width}, **more}


def ring_path(start, end, width=WIDE, ends=False):
    """The outline of a piece of the band; `ends`: round ones. Curves, since only a path is drawn finer than whole pixels."""
    def at(radius, angle):
        return SIZE / 2 + radius * math.cos(math.radians(angle)), SIZE / 2 + radius * math.sin(math.radians(angle))

    def bow(radius, first, last, middle=None):
        """Cubic curves along a circle, none longer than a quarter."""
        count = math.ceil(abs(last - first) / 90)
        part, out = (last - first) / count, ""
        pull = 4 / 3 * math.tan(math.radians(part / 4)) * radius
        x0, y0 = middle or (SIZE / 2, SIZE / 2)
        for piece in range(count):
            (cos_a, sin_a), (cos_b, sin_b) = ((math.cos(math.radians(first + part * k)), math.sin(math.radians(first + part * k))) for k in (piece, piece + 1))
            points = ((x0 + radius * cos_a - pull * sin_a, y0 + radius * sin_a + pull * cos_a), (x0 + radius * cos_b + pull * sin_b, y0 + radius * sin_b - pull * cos_b), (x0 + radius * cos_b, y0 + radius * sin_b))
            out += "C" + " ".join(f"{x:.2f} {y:.2f}" for x, y in points)
        return out
    outer, inner = BAND + width / 2, BAND - width / 2
    x, y = at(outer, start)
    path = f"M{x:.2f} {y:.2f}" + bow(outer, start, end)
    if ends:
        path += bow(width / 2, end, end + 180, at(BAND, end)) + bow(inner, end, start) + bow(width / 2, start + 180, start + 360, at(BAND, start))
    else:
        x, y = at(inner, end)
        path += f"L{x:.2f} {y:.2f}" + bow(inner, end, start)
    return path + "Z"


def piece(start, end, **more):
    """`ring_path` in a box no larger than it needs, on whole pixels: what changes in it redraws only that box."""
    path = ring_path(start, end)
    numbers = [float(number) for number in re.findall(r"-?[\d.]+", path)]
    x, y = math.floor(min(numbers[::2])) - 1, math.floor(min(numbers[1::2])) - 1
    wide, high = (math.ceil(max(numbers[at::2])) + 1 - low for at, low in ((0, x), (1, y)))
    wide, high = wide + wide % 2, high + high % 2
    turns = iter(range(len(numbers)))
    path = re.sub(r"-?[\d.]+", lambda found: f"{float(found[0]) - (x, y)[next(turns) % 2]:.1f}".rstrip("0").rstrip("."), path)
    return {"type": "path", "view": [0, 0, wide, high], "width": wide, "height": high, "at": [round(100 * (x + wide / 2) / SIZE, 2), round(100 * (y + high / 2) / SIZE, 2)], "d": path, **more}


def beside(name):
    """Where the band's middle is `name` degrees from its start."""
    return {axis: f"{{50 + {100 * BAND / SIZE:.3f} * {turn}({START} + {name})}}" for axis, turn in (("x", "cos"), ("y", "sin"))}


def disc(colour, where, **more):
    return {"type": "box", "width": WIDE, "height": WIDE, "at": where, "style": {"background-color": colour, "border-radius": WIDE // 2}, **more}


def face(kit, dark, hue, lit, icon, looks=(), over=()):
    """A button's round: grey for off, a tint for on, darker or lighter under a finger, with the icon in the state's colour."""
    def layer(colour, style):
        return {"type": "shapes", "width": 40, "height": 40, "at": [50, 50], "style": style, "children": [{"type": "path", "view": [0, 0, 24, 24], "style": {"fill-color": colour}, **path} for path in icon]}

    def round_(style, **more):
        return {"type": "box", "width": WIDE, "height": WIDE, "at": [50, 50], "style": {"border-radius": WIDE // 2, **style}, **more}
    return [round_({"background-color": kit.REST[0], "while": [dark(**{"background-color": kit.REST[1]}), {"state": "checked", "background-color": hue, "background-opacity": 24, "duration": 220}, *looks]}, checked=lit),
            round_({"background-color": kit.GREY, "background-opacity": 0, "while": [{"state": "pressed", "background-opacity": 22, "duration": [0, 200]}]}),
            *([over[0]] if over else []), layer(kit.GREY, {"while": [{"state": lit, "opacity": 0, "duration": 220}]}), layer(hue, {"opacity": 0, "while": [{"state": lit, "opacity": 100, "duration": 220}]}),
            *([layer("#ffffff", over[1])] if over else [])]


def level_button(kit):
    """A device with a level: a thin arc shows it until the band is its own, then the button is solid. A plain share of amber turns olive at night, so a light has a ground of its own."""
    hue, mine = {"param": "hue"}, "/ring == number"
    looks = [{"state": "{/dark && v > 0 && number < 2}", "background-color": kit.EMBER, "background-opacity": 100, "duration": 220},
             {"state": f"{{{mine}}}", "background-color": kit.GREY, "background-opacity": 100, "duration": 220},
             {"state": f"{{{mine} && v > 0}}", "background-color": hue, "background-opacity": 100, "duration": 220}]
    gauge = {"type": "shapes", "width": WIDE, "height": WIDE, "at": [50, 50], "binding": {"far": {"expr": f"({mine} ? 0 : v) * 3.6", "ease": GLIDE}}, "children": [
        {"type": "repeat", "count": 24, "as": "k", "children": [stroke(
            [{"radius": 43, "angle": "{k * 15 - 90}"}, {"radius": 43, "angle": "{min(k * 15 + 15, far) - 90}"}], hue, 4, hidden="{far <= k * 15}")]}]}
    white = {"opacity": 0, "while": [{"state": f"{{{mine}}}", "opacity": 100, "duration": 220}]}
    icon = [{"d": {"param": "icon"}, "hidden": "{v < 1}"}, {"d": {"param": "closed"}, "hidden": "{v >= 1}"}]
    return {"params": {"number": 0, "hue": kit.AMBER, "icon": None, "closed": None, "act": {}, "touch": None}, "root": {
        "type": "box", "on": {"param": "act"}, "hit": {"param": "touch"}, "children": face(kit, kit.night, hue, "{v > 0}", icon, looks, (gauge, white))}}


def build(kit, words):
    """`kit`: the module generate.py, for its colours, icons and looks."""
    level = "(ring == 0 ? ceiling.v : ring == 1 ? floor.v : blind.v)"
    symbols = (("ceiling-light",), ("floor-lamp",), ("blinds-horizontal", "blinds-horizontal-closed"))

    def angle(value):
        return {"expr": f"{(END - START) / 100:g} * {value}", "ease": GLIDE}
    # The rail follows what is lit, a frame after the tap: both in one frame would be the dearest of all.
    amber, purple = "(dark ? 'rail_a_n' : 'rail_a')", "(dark ? 'rail_p_n' : 'rail_p')"
    rail = f"{{ring == 2 && purple > 0 ? {purple} : amber > 0 ? {amber} : purple > 0 ? {purple} : dark ? 'rail_n' : 'rail'}}"
    turn = {"type": "shapes", "width": SIZE, "height": SIZE, "at": [50, 50], "binding": {
        "amber": angle("(ring == 2 ? 0 : ring == 0 ? ceiling.v : floor.v)"), "purple": angle("(ring == 2 ? blind.v : 0)")}, "children": [
            {"type": "path", "view": [0, 0, SIZE, SIZE], "d": ring_path(START, END, ends=True), "class": rail},
            # Both colours at once while the arc goes from one device to another: the purple part lies over the amber one.
            disc(kit.AMBER, spot(BAND, START), hidden="{amber <= 0}"), disc(kit.PURPLE, spot(BAND, START), hidden="{purple <= 0}"),
            *(piece(START + STEP * k - 0.3, START + STEP * (k + 1) + 0.3, **{"class": f"{{purple > {STEP * k} ? 'purple' : 'amber'}}", "hidden": f"{{amber < {STEP * (k + 1)} && purple < {STEP * (k + 1)}}}"}) for k in range((END - START) // STEP)),
            *(part for name, colour, gone in (("amber", kit.AMBER, "amber <= purple"), ("purple", kit.PURPLE, "purple <= 0")) for part in (
                disc(colour, beside(name), hidden=f"{{{gone}}}"),
                {"type": "path", "view": [-26, -26, 52, 52], "width": 52, "height": 52, "at": beside(name), "rotate": f"{{{START} + {name}}}", "d": GRIP, "style": {"fill-color": "#ffffff"}, "hidden": f"{{{gone}}}"}))]}

    def button(place, **more):
        """Where a button is and what of the band a finger reaches it by."""
        where, box = 162 - APART * place, 2 * 66
        middle = (BAND * math.cos(math.radians(where)), BAND * math.sin(math.radians(where)))
        return {"at": spot(BAND, where), "hit": sector(where - APART / 2, where + APART / 2, TOUCH, SIZE / 2 + 6, box, 1, middle), "width": box, "height": box, **more}

    def switch(place, key, name, hue):
        lit = f"{{{key}.on}}"
        return button(place, type="box", id=f"{key}_button", on={"tap": {"set": {f"{key}.on": f"{{1 - {key}.on}}"}, "emit": f"{key}.toggle"}}, children=face(kit, night, hue, lit, [{"d": kit.ICONS[name]}]))

    def level_button(place, name, closed, hue):
        shape = button(place, type="level_button", id=LEVELS[place], number=place, hue=hue, icon=kit.ICONS[name], closed=kit.ICONS[closed], act={"tap": {"set": {"ring": place}}})
        return {"touch": shape.pop("hit"), **shape}
    buttons = [level_button(0, "ceiling-light", "ceiling-light", kit.AMBER), level_button(1, "floor-lamp", "floor-lamp", kit.AMBER),
               level_button(2, "blinds-horizontal", "blinds-horizontal-closed", kit.PURPLE), switch(3, "fan", "fan", kit.CYAN), switch(4, "tv", "television", kit.SKY)]

    # The figure: three places of ten numerals each, of which one shows; centred with its sign, whatever its length.
    high = 70
    em = high / FIGURES["cap"]
    digit, sign, room = FIGURES["advance"] * em, FIGURES["percent"] * em * 0.46, 252
    places = "(n >= 100 ? 3 : n >= 10 ? 2 : 1)"
    left = f"({room / 2} - ({places} * {digit:.2f} + {sign:.2f}) / 2)"
    ink = f"{{{level} == 0 ? 'faint' : dark ? 'inked_n' : 'inked'}}"
    figure = {"type": "shapes", "width": room, "height": high + 6, "at": [50, 50], "binding": {"n": f"{{round({level})}}"}, "children": [
        *({"type": "path", "view": [0, -14, FIGURES["advance"], FIGURES["cap"] + 28], "width": round(digit), "height": round(high * (1 + 28 / FIGURES["cap"])), "d": FIGURES["paths"][str(number)], "class": ink,
           "at": {"x": f"{{({left} + ({places} - {back} - 0.5) * {digit:.2f}) * {100 / room:.5f}}}", "y": 50},
           "hidden": f"{{floor(n / {10 ** back}) % 10 != {number}" + (f" || n < {10 ** back}" if back else "") + "}"}
          for back in range(3) for number in (range(10) if back < 2 else (1,))),
        {"type": "path", "view": [0, -14, FIGURES["percent"], FIGURES["cap"] + 28], "width": round(sign), "height": round(high * 0.46 * (1 + 28 / FIGURES["cap"])), "d": FIGURES["paths"]["%"], "class": ink,
         "at": {"x": f"{{({left} + {places} * {digit:.2f} + {sign / 2 + 2:.2f}) * {100 / room:.5f}}}", "y": 27}}]}
    names = "".join(f"{{ring == {place} ? '{words[key]}' : ''}}" for place, key in enumerate(LEVELS))
    states = f"{{ring == 2 ? (blind.v > 0 ? '{words['open']}' : '{words['closed']}') : {level} > 0 ? '{words['on']}' : '{words['off']}'}}"
    # `floor.was` is never 0: it only tells neighbours apart for the checker.
    warm = [{"state": f"{{ring < 2 && {'floor.was && ' if over in (20, 70) else ''}{level} > {over}{' && dark' if dark else ''}}}", "background-color": mixed(kit.CARD[dark], kit.WARM[dark], share), "duration": 220}
            for dark in (0, 1) for over, share in ((0, 0.25), (20, 0.5), (45, 0.75), (70, 1))]
    middle = {"type": "box", "width": DISC, "height": DISC, "at": [50, 50], "class": "round", "style": {"border-width": 1, "background-color": kit.CARD[0], "border-color": kit.EDGE[0], "while": [
        night(**{"background-color": kit.CARD[1], "border-color": kit.EDGE[1]}), *warm]}, "children": [
        {"type": "shapes", "width": 48, "height": 48, "at": [50, 21], "children": [
            {"type": "path", "view": [0, 0, 24, 24], "d": kit.ICONS[name], "class": f"{{{level} == 0 ? 'faint' : ring == 2 ? 'purple' : 'amber'}}", "hidden": f"{{ring != {place}" + (f" || blind.v {'>=' if number else '<'} 1" if place == 2 else "") + "}"}
            for place, group in enumerate(symbols) for number, name in enumerate(group)]},
        figure,
        {"type": "label", "at": [50, 74.5], "class": ["title", kit.themed("name", "dark")], "text": names},
        {"type": "label", "at": [50, 85.5], "class": ["line", kit.themed("note", "dark")], "text": states}]}

    def hands(place, key):
        """What a finger does with the device the ring belongs to: along the arc its level, on the disc on and off."""
        low = 0 if key == "blind" else 1
        return {"type": "box", "width": SIZE, "height": SIZE, "at": [50, 50], "hidden": f"{{ring != {place}}}", "children": [
            {"type": "box", "id": f"{key}_arc", "width": SIZE, "height": SIZE, "at": [50, 50], "hit": sector(180, 360, TOUCH, SIZE / 2 + 6, pieces=6),
             "drag": {"angle": {"set": f"{key}.v", "min": low, "max": 100, "step": 1, "gesture": "circle", "min-angle": round(START + (END - START) * low / 100, 2), "max-angle": END}, "start": "press"}, "on": {"drag-end": f"{key}.set"}},
            {"type": "box", "id": f"{key}_disc", "width": DISC - 2, "height": DISC - 2, "at": [50, 50], "hit": {"shape": "circle", "at": [50, 50], "radius": round(100 * TOUCH / (DISC - 2), 2)}, "class": "round",
             "style": {"background-color": kit.GREY, "background-opacity": 0, "while": [{"state": "pressed", "background-opacity": 16, "duration": [0, 200]}]},
             "on": {"tap": {"set": {f"{key}.v": f"{{{key}.v > 0 ? 0 : {key}.was}}", f"{key}.was": f"{{{key}.v > 0 ? {key}.v : {key}.was}}"}, "emit": f"{key}.toggle"}}}]}
    return {"type": "box", "width": "fill", "height": "fill", "padding": 0, "class": kit.themed("page", "dark"),
            "children": [turn, *buttons, middle, *(hands(place, key) for place, key in enumerate(LEVELS))]}


def classes(kit):
    mix = {"rail": kit.REST, "rail_a": ("#ffeebd", kit.EMBER), "rail_p": ("#e0d5ef", "#3b3148")}
    return {**{name + night: {"fill-color": colour} for name, both in mix.items() for night, colour in zip(("", "_n"), both)},
            "faint": {"fill-color": kit.GREY}, "amber": {"fill-color": kit.AMBER}, "purple": {"fill-color": kit.PURPLE}, "inked": {"fill-color": kit.INK[0]}, "inked_n": {"fill-color": kit.INK[1]},
            "round": {"border-radius": DISC // 2}}


def document(kit, words):
    return {"lumilang": 1, "id": "ha_controls_round", "classes": {**kit.classes(), **classes(kit)}, "components": {"level_button": level_button(kit)}, "root": build(kit, words)}
