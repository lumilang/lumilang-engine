"""The kit the watch faces share: shapes helpers, windows, the moon, and hands that cast soft shadows.

A shadow is the hand's own polygon with `shadow-*` keys: LumiLang's kernel draws the soft shadow from the polygon's shape, offset
along the lamp's direction (LIGHT) in the panel's frame, so it is not turned with the hand.
"""

import json
import math

PANEL = 240  # pixels; the weave's phase is pixel exact, so the kernel boxes are sized in pixels
UNIT = PANEL / 100  # pixels in one percent of the panel
LIGHT = 315  # degrees clockwise from twelve: upper left
CIRCLE = "60mm"
AWAY = [
    math.sin(math.radians(LIGHT + 180)),
    -math.cos(math.radians(LIGHT + 180)),
]  # the unit vector the shadows fall along

# the time and battery the documents show where a panel feeds none: a still 10:10:30, Monday 26 October 2026, 72 %
CLOCK = (
    10,
    10,
    30,
    2026,
    10,
    26,
    1,
    72,
    0,
)  # hour, minute, second, year, month, day, weekday, battery %, alert
WEEKDAYS = ["SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"]

# per hand: where its shadow lands (px along AWAY), the kernel's blur (px) and its opacity where densest (%)
LIFT = {
    "hour": (6, 4, 74),
    "minute": (9, 6, 80),
    "second": (11, 3, 85),
    "weight": (9, 6, 60),
    "cap": (2, 2, 60),
}


def to_hundredths(value):
    return round(value + 0.0, 2)


def around(at, radius, angle):
    turned = math.radians(angle)
    return [
        to_hundredths(at[0] + radius * math.sin(turned)),
        to_hundredths(at[1] - radius * math.cos(turned)),
    ]


def disc(at, diameter, style, **more):
    """A widget circle `diameter` pixels across."""
    size = int(round(diameter))
    return {
        "type": "box",
        "at": [to_hundredths(at[0]), to_hundredths(at[1])],
        "width": size,
        "height": size,
        "padding": 0,
        "style": {**style, "border-radius": CIRCLE},
        **more,
    }


def chip(at, width, height, style):
    """A box child of a shapes group: a record, not a widget."""
    return {
        "type": "box",
        "at": [to_hundredths(at[0]), to_hundredths(at[1])],
        "width": int(round(width)),
        "height": int(round(height)),
        "style": style,
    }


def group(children, **more):
    return {
        "type": "shapes",
        "width": "100%",
        "height": "100%",
        "at": [50, 50],
        "children": children,
        **more,
    }


def repeat(count, children, name=None):
    node = {"type": "repeat", "count": count, "children": children}
    if name:
        node["as"] = name
    return node


def sector(inner, outer, centre, span, color, opacity, at=(50, 50)):
    """A ring sector as one 16-point polygon; translucent polylines blend twice at every joint and bead."""
    edge = [around(at, outer, centre - span / 2 + span * step / 7) for step in range(8)]
    back = [around(at, inner, centre + span / 2 - span * step / 7) for step in range(8)]
    return {
        "type": "polygon",
        "points": edge + back,
        "style": {"fill-color": color, "opacity": opacity},
    }


def lobe(inner, outer, centre, widest, color, peak, steps=4):
    """Light fading out either side of `centre`: nested sectors each adding a visible share (5-6-5 rounds small blends green)."""
    each = round(100 * (1 - (1 - peak / 100) ** (1 / steps)))
    return [
        sector(inner, outer, centre, widest * (steps - step) / steps, color, each)
        for step in range(steps)
    ]


def ring(inner, outer, color, at=(50, 50)):
    """A flat ring (a border): nothing under the dial's interior, so nothing is repainted under a hand."""
    size = 2 * outer * UNIT
    return chip(
        at,
        size,
        size,
        {
            "border-width": round((outer - inner) * UNIT),
            "border-color": color,
            "border-radius": CIRCLE,
            "background-opacity": 0,
        },
    )


def recess(at, width, height, radius):
    """A window's recess: a 1 px lip on the side away from the lamp and a 1 px shadow toward it, covered by the window."""
    shift = 1 / UNIT
    return [
        chip(
            (at[0] + sign * AWAY[0] * shift, at[1] + sign * AWAY[1] * shift),
            width,
            height,
            {**style, "border-radius": radius},
        )
        for sign, style in (
            (1, {"background-color": "fg", "background-opacity": 45}),
            (-1, {"background-color": "bg"}),
        )
    ]


def window(at, width, height, radius, ground="bg"):
    """A clean window with its recess: a reading never sits on texture."""
    return [
        *recess(at, width, height, radius),
        chip(
            at,
            width,
            height,
            {
                "background-color": ground,
                "border-width": 1,
                "border-color": "outline",
                "border-radius": radius,
            },
        ),
    ]


def band_class(prefix):
    """The class for the battery's alert: critical `danger`, low `warn`, else the plain one."""
    return {
        "expr": "g.batt.alert > 1",
        "then": f"{prefix}_danger",
        "else": {"expr": "g.batt.alert > 0", "then": f"{prefix}_warn", "else": f"{prefix}_ok"},
    }


# ------------------------------------------------------------------ the moon

SEAS = ((-2.6, -2.4, 2.1), (1.9, -3.7, 1.4), (0.9, 2.5, 2.5), (-4.0, 2.7, 1.2), (3.6, 0.6, 1.1))


def moon_bindings():
    """The moon's age from the Julian day number of the synced date: days since the new moon of 2000-01-06 18:14."""
    return {
        "serial": {
            "expr": "367 * g.time.year - floor(7 * (g.time.year + floor((g.time.month + 9) / 12)) / 4) "
            "+ floor(275 * g.time.month / 9) + g.time.day"
        },
        "age": {"expr": "wrap(serial - 730536.26, 29.530588)"},
        "side": {"expr": "age < 14.765 ? 1 : -1"},
        "shape": {"expr": "cos(age * 12.1907)"},
    }


def moon_polygon(at, radius):
    """The lit part of the moon, one 16-point polygon: the limb on the lit side and the terminator back, a half ellipse
    whose width follows the phase. `side` is +1 waxing (lit on the right), -1 waning; `shape` is 1 at new moon, 0 at a
    quarter, -1 at full."""

    def edge(factor, degrees):
        cosine = to_hundredths(radius * math.cos(math.radians(degrees)))
        return {
            "x": {"expr": f"{at[0]} + side * {factor}{cosine}"},
            "y": to_hundredths(at[1] + radius * math.sin(math.radians(degrees))),
        }

    limb = [edge("", -90 + 22.5 * step) for step in range(9)]
    term = [edge("shape * ", 67.5 - 22.5 * step) for step in range(7)]
    return {"type": "polygon", "points": limb + term, "class": "moon_lit"}


def moon(at, radius):
    """The moon as shapes records: an unlit disc, the lit part, and a few maria (the dark seas)."""
    size = int(2 * radius * UNIT)
    seas = [
        chip(
            (at[0] + dx * radius / 8.4, at[1] + dy * radius / 8.4),
            2 * extent * UNIT * radius / 8.4,
            2 * extent * UNIT * radius / 8.4,
            {"background-color": "outline", "opacity": 40, "border-radius": CIRCLE},
        )
        for dx, dy, extent in SEAS
    ]
    return [
        chip(at, size, size, {"background-color": "surface-3", "border-radius": CIRCLE}),
        moon_polygon(at, radius),
        *seas,
    ]


# ------------------------------------------------------------------ the hands


def outline_points(outline, grow=0.0):
    """A hand pointing at twelve about (50, 50), in percent of the panel. `outline` is its right edge, tail to tip, as
    (along, across) pairs, the last at the tip (across 0); the left edge is its mirror. `grow` fattens it for a rim."""
    right = [(along, across + grow if across else across) for along, across in outline]
    right[0] = (right[0][0] - grow, right[0][1])
    right[-1] = (right[-1][0] + grow * 1.5, 0)
    return [[50 + across, 50 - along] for along, across in right] + [
        [50 - across, 50 - along] for along, across in reversed(right[:-1])
    ]


def lumilang_points(outline, side):
    """One half of a hand: its edge on `side` (+1 right, -1 left) from tail to tip, back along the ridge."""
    edge = [(along, side * across) for along, across in outline]
    return [
        [50 + across, 50 - along]
        for along, across in [*edge, (outline[-1][0], 0), (outline[0][0], 0)]
    ]


def cast(hand):
    """The `shadow-*` keys of `hand` (a LIFT name); the colour is the kernel's default, black, on either theme."""
    reach, blur, opacity = LIFT[hand]
    return {
        "shadow-x": round(reach * AWAY[0]),
        "shadow-y": round(reach * AWAY[1]),
        "shadow-blur": blur,
        "shadow-opacity": opacity,
    }


def body(parts, angle, layer, at=(50, 50)):
    """A hand's polygons, each `(points, LIFT name)` and casting that shadow; a rim, or a hand of one colour."""
    sheet = {"width": "100%", "height": "100%", "rotate": {"expr": angle}}
    return [
        {
            "type": "polygon",
            "at": list(at),
            **sheet,
            "points": part,
            "class": layer,
            "style": cast(hand),
        }
        for part, hand in parts
    ]


def angular(outline, angle, at=(50, 50)):
    """The two faces of a bevelled hand; the one facing within 90 degrees of the lamp is lit."""
    sheet = {"width": "100%", "height": "100%", "rotate": {"expr": angle}}
    left_lit = (
        f"cos({angle} - {LIGHT - 270}) > 0"  # the left lumilang faces 90 degrees left of the hand
    )
    return [
        {
            "type": "polygon",
            "at": list(at),
            **sheet,
            "points": lumilang_points(outline, side),
            "class": {"expr": left_lit, "then": lit, "else": dark},
        }
        for side, lit, dark in ((-1, "lumilang_lit", "lumilang_dark"), (1, "lumilang_dark", "lumilang_lit"))
    ]


def lumilanged_hand(outline, angle, hand, at=(50, 50)):
    """A hand with a rim, which casts its shadow, and two faces."""
    return [
        *body([(outline_points(outline, 0.55), hand)], angle, "hand_rim", at),
        *angular(outline, angle, at),
    ]


def cap(at, radius):
    """The pivot cap, whose shadow is the least: the cap is the lowest thing the hands turn on."""
    size = 2 * radius * UNIT
    return [
        disc(
            at,
            size,
            {
                "background-color": "surface-3",
                "border-width": 1,
                "border-color": "bg",
                **cast("cap"),
            },
        ),
        disc(at, size * 0.58, {"background-color": "fg"}),
    ]


def hand_classes():
    return {
        "hand_rim": {"fill-color": "bg", "opacity": 80},
        "lumilang_lit": {"fill-color": "fg"},
        "lumilang_dark": {"fill-color": "muted"},
        "second_blade": {"fill-color": "accent"},
        "moon_lit": {"fill-color": "muted"},
    }


def rounded(value):
    """Every float to two places: the schema refuses more."""
    if isinstance(value, float):
        return round(value + 0.0, 2)
    if isinstance(value, list):
        return [rounded(item) for item in value]
    if isinstance(value, dict):
        return {key: rounded(item) for key, item in value.items()}
    return value


def declared(now):
    """The globals' declared defaults: all a host with no clock feed can show."""
    return {
        "g.time.hour": now[0],
        "g.time.minute": now[1],
        "g.time.second": now[2],
        "g.time.year": now[3],
        "g.time.month": now[4],
        "g.time.day": now[5],
        "g.time.weekday": now[6],
        "g.time.valid": 1,
        "g.batt.present": 1,
        "g.batt.level": now[7],
        "g.batt.alert": now[8],
    }


def as_state_keys(doc):
    """The document reading each global as a state key (time_second, batt_level), and the state that feeds them: the
    comparison harness patches state, and a state key of a global's name is ignored. A patch costs the same."""
    out = json.loads(json.dumps(doc).replace("g.time.", "time_").replace("g.batt.", "batt_"))
    return out, out.pop("globals")


def stroke(points, layer, **more):
    """A polyline through points (percent of the panel), styled by a class."""
    return {
        "type": "line",
        "points": [[to_hundredths(x), to_hundredths(y)] for x, y in points],
        "class": layer,
        **more,
    }
