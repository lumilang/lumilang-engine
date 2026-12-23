#!/usr/bin/env python3
"""Generate thermostat_glass.lumi.json - a thermostat that is one surface of warmth. Its height at the rim is the room, its
height in the middle is the wish, and a finger lifts one away from the other. Level means the room is right. A goal under
16 degrees asks for off. One file, three compositions; the wide one has room for the night, a valley with the moon in it,
which a finger pulls up or down like the hill.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

INK, GLOW, EMBER, ASH = "#26040E", "#FFE3C2", "#D98C8C", "#A5696B"
RESTING, HEATING = ("#F28C7C", "#DE4A4C", "#AE2146"), ("#FFD3BA", "#FFA184", "#F0475A")
DUSK = ("#6E2038", "#380F20", "#0C0408")             # off, or no word from the room: the warmth has drained away

# A temperature is a height: 16 degrees stands at 70 % from the top, 26 at 24 %, 4.6 % a degree.
ROOM = "(known ? room : on ? goal : wake)"
SEEN = f"clamp({ROOM}, 16, 27)"
SLEEPS = "(on == 0 && wake <= room)"                    # off, and no finger has pulled it above the room
WISH = f"(on ? max(goal, 16) : max(wake, {SEEN}))"            # off keeps the goal: a tap brings it back, a pull starts at the room
LOW = f"max(min({ROOM}, on ? goal : 99), 16)"                   # where the glass is thinnest: the room's figure fits below it
NIGHT = "max(min(night, goal - 1), 16)"                # the night stays a degree under the day; the server keeps it there
COLDEST = f"min({NIGHT}, {ROOM})"                       # the valley's floor: a night over the room is level with it
LULL = "clamp(1 - on * 9 - (wake - room) / 3, 0, 1)"        # how deep it sleeps: a pull wakes it over three degrees
DARK = "known == 0 || on == 0"                         # it lights up when the finger lets go: before, it is not on
WIDE = "w > h * 1.3"

# Hanken Grotesk Medium (SIL Open Font License 1.1): 0 to 3, 4 to 7, and 8, 9 and 0 again, one under the other in cells
# of 224 x 330. Three strips and not one: past 1,024 edges the panel cuts a path's curves coarser.
FIGURES = [(
    "M113 308C190 308 205 231 205 165C205 100 190 22 112 22C31 22 19 103 19 165C19 227 32 308 113 308ZM113 271C69 271"
    " 59 221 59 166C59 108 69 60 112 60C153 60 165 105 165 166C165 225 153 271 113 271ZM114 635L153 635L153 356L114 3"
    "56L114 376C114 394 105 400 88 400L42 400L42 431L126 431L114 412ZM18 934L18 965L206 965L206 929L60 929L50 943C125"
    " 903 195 843 195 769C195 717 160 683 110 683C50 683 17 730 17 782L56 785C56 750 72 721 109 721C140 721 157 742 1"
    "57 771C157 840 64 899 18 934ZM110 1298C170 1298 211 1263 211 1212C211 1173 183 1152 152 1144C176 1135 195 1117 1"
    "95 1087C195 1043 160 1013 111 1013C59 1013 22 1046 22 1093L60 1095C60 1069 79 1050 110 1050C137 1050 156 1066 15"
    "6 1091C156 1123 127 1133 95 1133L95 1164C139 1164 172 1175 172 1211C172 1242 149 1261 111 1261C73 1261 48 1240 4"
    "8 1207L9 1209C9 1263 49 1298 110 1298Z"), (
    "M135 305L174 305L174 239L219 239L219 202L174 202L174 26L139 26L5 208L5 239L135 239ZM37 216L140 72L135 68L135 202"
    "L35 202ZM111 639C169 639 210 592 210 539C210 488 172 445 118 445C96 445 73 453 52 477L64 479L83 376L62 393L198 3"
    "93L198 356L48 356L21 501L59 511C71 493 89 482 112 482C150 482 169 508 169 539C169 571 148 601 110 601C76 601 56 "
    "577 51 549L13 556C21 604 61 639 111 639ZM150 686L106 686L22 823C12 838 7 856 7 874C7 928 52 969 106 969C160 969 "
    "204 928 204 874C204 822 164 781 111 781C99 781 86 785 75 791L80 797ZM106 815C138 815 164 840 164 873C164 907 138"
    " 931 106 931C73 931 47 907 47 874C47 839 74 815 106 815ZM39 1295L83 1295L212 1046L212 1016L11 1016L11 1053L184 1"
    "053L173 1038Z"), (
    "M112 309C164 309 211 280 211 224C211 192 195 166 166 153C185 143 197 125 197 99C197 52 158 23 112 23C69 23 27 51"
    " 27 99C27 124 39 143 58 153C29 166 13 192 13 224C13 280 61 309 112 309ZM112 271C80 271 52 254 52 220C52 188 77 1"
    "69 112 169C147 169 172 189 172 220C172 254 145 271 112 271ZM113 142C85 142 66 126 66 101C66 75 87 60 112 60C140 "
    "60 158 77 158 102C158 126 139 142 113 142ZM67 635L112 635L195 499C205 483 210 465 210 447C210 393 166 353 112 35"
    "3C58 353 13 393 13 447C13 499 54 540 106 540C118 540 131 537 142 530L137 524ZM112 506C79 506 53 481 53 448C53 41"
    "4 79 390 112 390C144 390 170 414 170 447C170 482 144 506 112 506ZM113 968C190 968 205 891 205 825C205 760 190 68"
    "2 112 682C31 682 19 763 19 825C19 887 32 968 113 968ZM113 931C69 931 59 881 59 826C59 768 69 720 112 720C153 720"
    " 165 765 165 826C165 885 153 931 113 931Z")]
# The decimal point and the degree sign, at their places in a reading of 1104 x 330.
MARKS = (
    "M642 305L686 305L686 257L642 257ZM1000 117C1026 117 1047 96 1047 70C1047 44 1026 23 1000 23C974 23 953 44 953 70"
    "C953 96 974 117 1000 117ZM1000 92C988 92 978 82 978 70C978 58 988 48 1000 48C1012 48 1022 58 1022 70C1022 82 101"
    "2 92 1000 92Z")
# An open ring and a bar, 100 x 100: off.
POWER = (
    "M78 18C94 30 100 50 93 69C87 88 70 100 50 100C30 100 13 88 7 69C0 50 6 30 22 18L27 30C17 40 14 54 19 66C24 7"
    "9 37 87 50 87C63 87 76 79 81 66C86 54 83 40 73 30ZM43.5 0L56.5 0L56.5 50L43.5 50Z")


def eased(expression, duration, curve="ease-out"):
    return {"expr": expression, "ease": {"timing-function": curve, "duration": duration}}


# The surface is drawn from what is above it, black. Each form is one curve, stretched to the size it has just now: the
# first and the last run on to the glass's edges, the middle one only cuts down. One unit across is half a form's width.
HILL = {"view": [-2.4, 0, 4.8, 1], "d": "M-2.4 0L-2.4 1L-1 1C-.35 1 -.25 0 0 0C.25 0 .35 1 1 1L2.4 1L2.4 0Z"}
DIP = {"view": [-1, 0, 2, 1], "d": "M-1 0C-.5 0 -.4 1 0 1C.4 1 .5 0 1 0Z"}
RING = {"view": [-3, 0, 6, 1.5], "d": "M-3 0L-3 1L-1 1C-.85 1 -.75 0 -.6 0C-.4 0 -.3 1.5 0 1.5C.3 1.5 .4 0 .6 0"
                                      "C.75 0 .85 1 1 1L3 1L3 0Z"}
GAPS = "".join(f"M{x} 0L{x + 2} 0L{x + 2} 1L{x} 1Z" for x in range(1, 96, 4))

# The line of light and the heights are whole pixels, so that forms meet.
LINE = "floor(h / 100 + 0.5)"
HILL_UP = "floor(max(rise + lit, 0))"
RING_UP = "(floor(flat * 7 * sin(clamp(calm / 6 - 60, 0, 180))) * 2)"
HOME = f"(held == 0 && on && known && {ROOM} == {WISH})"


def above(paint, lower, taper, tall):
    """Everything above the surface in one paint. Glow lies `lower` than black, its hills are narrower and its valleys
    wider by `taper` a degree: what is left of it is a line, as thick on a slope as on the level."""
    def form(shape, x, half, up, height):               # `rotate` makes a path that changes size repaint whole
        return {"type": "path", "class": paint, **shape, "rotate": 0, "anchor": [50, 0],
                "at": [x, f"{{level + ({lower} - {up}) * 100 / h}}"],
                "width": f"{{({half}) * {shape['view'][2]} * 1%}}", "height": f"{{{height}}}"}
    return [
        {"type": "box", "class": paint, "height": tall, "anchor": [50, 100],
         "at": [50, f"{{level + ({lower} - max({HILL_UP}, {RING_UP})) * 100 / h}}"]},
        form(HILL, "{peak}", f"reach - rise * {taper} / 21.7", HILL_UP, f"{HILL_UP} * ({RING_UP} == 0)"),
        form(DIP, "{peak}", f"34 - rise * {taper} / 21.7", 0, "max(0 - rise - lit, 0)"),
        form(DIP, 18, f"16 + ({ROOM} - {COLDEST}) * {taper}", 0, "deep"),
        form(RING, "{peak}", "reach * (0.6 + calm / 3600)", RING_UP, f"{RING_UP} * 1.5")]


SURFACE = {
    "type": "shapes", "width": "fill", "height": "fill",
    "binding": {
        "level": eased(f"143.6 - clamp({ROOM}, 16, 27) * 4.6", 900, "overshoot"),
        "rise": eased(f"({WISH} - clamp({ROOM}, 16, 27)) * h * 0.046", 900, "overshoot"),
        # A finger and the heating swell the hill a little. Every five seconds it beats, or invites who has not touched it.
        "lit": eased("((heating || held) + (g.time.second % 5 == 2) * (new ? 3.5 : heating)) * h / 100"
                     " + g.uptime * 0", 500, "ease-in-out"),
        "deep": eased(f"{WIDE} && on ? ({ROOM} - {COLDEST}) * h * 0.046 : 0", 900, "overshoot"),
        "reach": f"{{{WIDE} ? 34 : 38 + max({WISH} - {ROOM}, 0) * 3}}",      # half a hill's width
        "peak": f"{{{WIDE} ? 68 + lean / 4 : (w > 50mm ? 69 : 50) + lean}}",
        "flat": "{on && goal == room && held == 0}",
        "calm": eased(f"{HOME} * 1440", 1500, "linear")},
    "children": [
        *above("glow", LINE, 0.1, "2%"), *above("air", 0, 0, "100%"),
        # the room is there: the wish has sunk in, and one drop jumps
        {"type": "box", "class": "glow", "border-radius": "16mm", "width": 15,
         "height": "{15 * (flat && calm > 320 && calm < 1040)}",
         "at": ["{peak}", "{level - 15 * sin(clamp(calm / 4 - 80, 0, 180))}"]}]}


# While it sleeps a button lies on the surface, the last warmth there is, and the wish waits over it. In a hot room both keep
# clear of the top of the glass and the button lies in the surface.
HEAD = f"max(11, 134.1 - {WISH} * 4.6 - max(0, room - goal) * on * known * 2.1 - {LULL} * 25)"
COAL = f"max(31.5, 129.6 - {SEEN} * 4.6)"
FOOT_Y, COAL_Y = 93.3, "{coal + (1 - asleep) * half * 100 / h}"
WELL = {"background-color": "#7A1635"}
COAL_PAINT = {"background-color": "#F28C7C", "gradient-to": "#C22E4C", "gradient-direction": "to-bottom"}


def sign(size, y, back, ink):
    """The sign for off and on, on a round of its own painted `back`; `size` is half that round's width."""
    return [
        {"type": "box", "style": back, "border-radius": "16mm", "width": f"{{{size} * 2}}", "height": f"{{{size} * 2}}",
         "at": ["{foot}", y]},
        {"type": "path", "class": ink, "rotate": 0, "view": [0, 0, 100, 100], "d": POWER, "width": f"{{{size}}}",
         "height": f"{{{size}}}", "at": ["{foot}", y]}]


SIGNS = {
    "type": "shapes", "width": "fill", "height": "fill",
    "binding": {
        "level": f"{{143.6 - {SEEN} * 4.6}}", "coal": f"{{{COAL}}}",
        "half": "{(w > 50mm ? 0.085 : 0.125) * h}",              # 9 mm across on the small round glass, more on the others
        "foot": "{w > 50mm ? 69 : 50}",
        "asleep": eased(LULL, 650, "ease-in-out"),
        "lost": eased("known == 0", 1800, "linear")},
    "children": [
        # no word from the room: its line breaks into dashes
        {"type": "path", "class": "air", "view": [0, 0, 96, 1], "rotate": 0, "d": GAPS,
         "at": [50, "{level + 0.5}"], "height": "{(known == 0) * max(0, lost * 6 - 5) * 1.8 * 1%}"},
        *sign("half * 0.42 * (1 - asleep)", FOOT_Y, WELL, "glow"), *sign("half * asleep", COAL_Y, COAL_PAINT, "ink")]}


def glass(paint, state=None):
    """The whole block of glass; a second one with a state lies over the first while that holds."""
    near, middle, far = paint
    look = {"opacity": 0, "while": [{"state": f"{{{state}}}", "opacity": 100, "duration": 500,
                                     "timing-function": "ease-in-out"}]} if state else {}
    return {"type": "box", "width": "fill", "height": "82%", "at": [50, 59], "background-color": near,
            "gradient-via": middle, "gradient-via-at": 40, "gradient-to": far, "gradient-direction": "to-bottom", **look}


def place(side, share, child):
    """A square as tall as the glass, so that figures keep their proportions. Only its place differs between the shapes."""
    inner = {"type": "box", "width": f"{{{round(10000 / share, 2):g}%}}", "height": "100%", "at": [50, 50],
             "when": {"round": {"width": "100%"}, "wide": {"width": "96.77%"}}, "children": [child]}
    outer = {"type": "box", "width": f"{share}%", "height": "100%",
             "when": {"round": {"width": "100%"}, "wide": {"width": "62%"}}, "children": [inner]}
    return {"type": "row", "width": "fill", "height": "fill", "justify": side, "when": {"wide": {"justify": "end"}},
            "children": [outer]}


HERE = place("start", 80, {
    "type": "box", "width": "60.2%", "height": "18%",
    "at": {"x": 50, "y": eased(f"max(128.8 - {LOW} * 3.11, {SLEEPS} * 55)", 900, "overshoot")}, "children": [
        {"type": "reading", "id": "here", "dark": f"{{{DARK}}}", "value": "{room}", "width": "100%", "height": "100%",
         "hidden": "{known == 0}"},
        {"type": "box", "class": "ember", "border-radius": "16mm", "width": "20%", "height": "12%", "at": [50, 50],
         "hidden": "{known}"}]})


WANTED = place("end", 64, {
    "type": "box", "width": "39.8%", "height": "11.9%",
    "at": {"x": "{50 + lean * 0.6}", "y": eased(HEAD, 900, "overshoot")},
    "children": [
        {"type": "box", "width": "100%", "height": "{200%}",              # a window the temperature sinks out of
         "at": [50, eased("held || on == 0 || goal != room || known == 0 ? 0 : 100", 400, "ease-in-out")],
         "children": [
            {"type": "reading", "id": "wish", "dark": f"{{2 + {SLEEPS}}}", "width": "100%", "height": "50%", "at": [50, 75],
             "value": "{on || wake <= room ? (floor(goal * 2) + clamp(goal * 2 % 1 * 3 - 1, 0, 1)) / 2 : floor(wake * 2 + 0.5) / 2}"}]}]})
# The night, on the wide glass only and only while it is on: the moon floats over the night's height, in the valley or, for a
# night as warm as the room, over the level; its figure lies under the valley's floor.
AWAKE_WIDE = {"wide": {"hidden": "{on == 0}"}}
MOON = {
    "type": "shapes", "width": "7.5%", "height": "12.5%", "at": [18, f"{{129.4 - {NIGHT} * 4.6}}"],
    "hidden": True, "when": AWAKE_WIDE, "children": [
        {"type": "box", "class": "ember", "border-radius": "16mm"},
        {"type": "box", "class": "air", "border-radius": "16mm", "at": [27, 42]}]}
COLDEST_HOUR = {
    "type": "reading", "id": "low", "dark": f"{{{DARK}}}", "value": f"{{{NIGHT}}}", "width": "23.9%", "height": "11.9%",
    "at": [18, f"{{154.4 - {COLDEST} * 4.6}}"], "hidden": True, "when": AWAKE_WIDE}
# A finger on the night's third of the wide glass pulls the valley as the hand pulls the hill, a degree for each 4.6 % of the glass.
# Its box stands as high as the hand's, so the nearer centre gives a press left of 34 % to the night and the rest to the day.
DUSK_HAND = {
    "type": "box", "id": "night", "hidden": True, "when": AWAKE_WIDE, "width": "32%", "height": "46%", "at": [18, 49.3],
    "drag": {"mode": "relative", "start": "press", "zone": {"pad": "7mm"},
             "y": {"set": "night", "min": 16, "max": 26, "step": 0.5, "direction": "to-top",
                   "ease": {"timing-function": "ease-out", "duration": 350}}},
    "on": {"drag-end": "climate.set_night"}}


def hand(name, key, hidden):
    """A finger anywhere on the surface lifts it, one degree for each 4.6 % of the glass: the crest stays under the finger."""
    return {
        "type": "box", "id": name, "hidden": hidden, "width": "100%", "height": "46%", "at": [50, 49.3],
        "hit": {"shape": "poly", "points": [[10, 0], [90, 0], [90, 100], [10, 100]]},
        "drag": {"mode": "relative", "start": "press", "pressed": "held",
                 "y": {"set": key, "min": 16, "max": 26, "step": 0.5, "direction": "to-top",
                       "ease": {"timing-function": "ease-out", "duration": 350}},
                 "x": {"set": "lean", "min": -22, "max": 22, "step": 22,
                       "ease": {"timing-function": "overshoot", "duration": 400}}},
        "on": {"drag-end": "climate.set"}}


PRESSED = {"class": "glow", "border-radius": "16mm", "opacity": 0, "while": [{"state": "pressed", "opacity": 25, "duration": 80}]}
ON_BUTTON = {"width": "17%", "height": "17%", "at": [50, f"{{{COAL}}}"], "when": {"round": {"width": "25%", "height": "25%"}}}


def power(name, on, look=PRESSED, **where):
    """A tap that switches: it writes `on` at once and reports climate.power with it."""
    return {"type": "box", "id": name, "hidden": "{on}" if on else "{on == 0}", **where, **look,
            "on": {"tap": {"set": {"on": on}, "emit": "climate.power"}}}


HANDS = [hand("hand", "goal", "{on == 0}"), hand("wake", "wake", "{on}")]
SWITCHES = [
    # asleep, a tap beside the button wakes it too, and the button lights as if it were pressed
    power("anywhere", 1, {"children": [place("end", 64, {"type": "box", **PRESSED, **ON_BUTTON})]}, width="100%", height="100%", at=[50, 50]),
    place("end", 64, power("on", 1, **ON_BUTTON)),
    place("end", 64, power("off", 0, width="17%", height="17%", at=[50, 93.3],
                           when={"round": {"width": "25%", "height": "25%"}}))]


# Three wheels: tens, ones, tenths. Each carries over while the one after it passes 9.
PLACE = "turned / pow(10, 1 - i)"
TURN = f"(floor({PLACE}) + max(0, ({PLACE} % 1 - 1) * pow(10, 2 - i) + 1)) % 10"
# Their ink changes while the glass behind it is neither light nor dark. The wish, at 2, stands on black.
INK_NOW = "{dusk > 2.5 ? 'ash' : dusk > 1.5 ? 'glow' : dusk > 0.5 ? 'ember' : 'ink'}"


def strip(first, cells, outlines):
    """`cells` figures from `first` on, behind a window one cell high."""
    return {"type": "path", "class": INK_NOW, "view": [0, 0, 224, 330 * cells], "width": "20.29%",
            "height": f"{{cell * {cells}}}", "anchor": [50, 0], "rotate": 0,
            "at": ["{i == 2 ? 74.64 : 25.36 + i * 20.29}", f"{{({first} - {TURN}) * 100}}"], "d": outlines}


READING = {
    "params": {"value": None, "dark": None},
    "classes": {"ink": {"fill-color": INK}, "ash": {"fill-color": ASH}},
    "root": {
        "type": "shapes", "binding": {
            "turned": eased("value", 450, "overshoot"), "cell": "{h * 1}",
            "dusk": eased("dark + g.uptime * 0", 500, "ease-in-out")}, "children": [
            {"type": "repeat", "count": 3, "children": [
                strip(0, 4, FIGURES[0]), strip(4, 4, FIGURES[1]), strip(8, 3, FIGURES[2])]},
            {"type": "path", "class": INK_NOW, "view": [0, 0, 1104, 330], "d": MARKS}]}}


def build_doc():
    return {
        "lumilang": 1,
        "id": "thermostat_glass",
        "globals": {"g.time.second": 0},
        "classes": {
            "air": {"fill-color": "#000000", "background-color": "#000000"},
            "glow": {"fill-color": GLOW, "background-color": GLOW},
            "ember": {"fill-color": EMBER, "background-color": EMBER},
            "ink": {"fill-color": INK},
        },
        "root": {"type": "box", "width": "fill", "height": "fill", "background-color": "#000000", "children": [
            glass(RESTING),
            glass(HEATING, "heating"),
            glass(DUSK, DARK),
            HERE,
            SURFACE,
            SIGNS,
            WANTED,
            MOON,
            COLDEST_HOUR,
            *HANDS,
            DUSK_HAND,
            *SWITCHES,
        ]},
        "components": {"reading": READING},
    }


STATE = {"room": 19, "goal": 22.5, "heating": 1, "on": 1, "known": 1, "night": 17, "new": 1, "held": 0, "lean": 0, "wake": 19}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
