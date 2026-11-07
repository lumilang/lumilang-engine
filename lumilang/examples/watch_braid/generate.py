#!/usr/bin/env python3
"""Generate the watch_braid documents: one watch, its hands' shadows and its complications, on three dials.

The wall (bezel, rehaut, the dial's material, plates) is one cached box and never changes; the complications and the hands
are `shapes` groups above it, outside the cache, the hands last. Light comes from LIGHT: bezel, rehaut, the dials' pools of
light, hand faces and shadows. The braided dial is built here; the guilloche and satin sunray dials are in `_backdrops.py`.
"""

import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main, tidy  # noqa: E402
from _backdrops import BACKDROPS  # noqa: E402
from _watch import (  # noqa: E402
    CIRCLE,
    CLOCK,
    LIGHT,
    PANEL,
    UNIT,
    WEEKDAYS,
    around,
    as_state_keys,
    band_class,
    body,
    lumilanged_hand,
    cap,
    chip,
    declared,
    disc,
    group,
    hand_classes,
    lobe,
    moon,
    moon_bindings,
    repeat,
    ring,
    rounded,
    sector,
    to_hundredths,
    window,
)

PITCH = 8  # weave period in pixels
WANDER = 14  # strands stray from an even pitch, as hand-woven wire does
WEAVE_PX = 176  # a multiple of the pitch, so the lit pools can share the base's phase
WEAVE_RADIUS = WEAVE_PX / 2 / UNIT

SUBDIAL_RADIUS = 10.5
MOON_AT, DATE_AT, GAUGE_AT, NAME_AT = (26.5, 50), (72.2, 50), (50, 73.5), (50, 27.5)
DATE_WIDTH = 68
PLASMA_AT, PLASMA_RADIUS = (50, 72.5), 12.5
FILAMENTS = 12
KINK = 2.9  # how far a filament strays from straight, in percent of the panel
FLICKER = {
    "live": "floor(g.uptime / 33)",
    "fast": "floor(g.uptime / 125)",
    "slow": "floor(g.uptime / 250)",
    "second": "g.time.second",
    "still": "g.batt.level",
}
CHIP = {"kernel": True}  # the esp32c3 draws no fill marks: its documents are built with this off
EXPERIMENT = {"hands": "all"}  # pricing only, never shipped


# ------------------------------------------------------------------ the wall: static, cached


def bezel():
    """Kernel: one conic lobe toward the light, seamless because its ends match, painted under the whole dial (the price of
    smooth steel on a board with no cache). Without it, nothing: the ring is flat and the lobes are shapes."""
    if CHIP["kernel"]:
        return [
            disc(
                [50, 50],
                PANEL,
                {
                    "background-color": "surface-3",
                    "gradient-to": "surface-3",
                    "gradient-via": "muted",
                    "gradient-via-at": int(round(LIGHT / 3.6)),
                    "gradient-shape": "conic",
                    "fill-dither": True,
                },
            )
        ]
    return []


def rims():
    """Bezel and rehaut rings with light on the sides facing the lamp, dark away from it, and a hairline of specular."""
    flat = [] if CHIP["kernel"] else [ring(44.5, 50, "outline")]
    return group(
        [
            *flat,
            ring(41, 44.5, "surface-3"),
            *lobe(45.0, 49.6, LIGHT, 150, "fg", 62),
            *lobe(45.0, 49.6, LIGHT + 180, 90, "fg", 22),
            *lobe(41.2, 44.6, LIGHT, 150, "fg", 70),
            *lobe(41.2, 44.6, LIGHT + 180, 130, "bg", 60),
            sector(44.3, 44.9, LIGHT, 90, "fg", 60),
            ring(WEAVE_RADIUS - 1.5, 41, "surface-1"),
        ]
    )


def weave_grid():
    return {
        "fill-pattern": "grid",
        "fill-angle": 45,
        "fill-pitch": PITCH,
        "fill-level": 35,
        "fill-blur": 70,
        "fill-jitter": WANDER,
    }


def lit_pool(centre_x, centre_y, diameter, style, opacity):
    """A glow at a point of the weave disc, in the disc's own pixels."""
    centre = [
        ((PANEL - WEAVE_PX) / 2 + centre_x) / UNIT,
        ((PANEL - WEAVE_PX) / 2 + centre_y) / UNIT,
    ]
    return disc(centre, diameter, {**style, "fill-glow": 100, "background-opacity": opacity})


def weave_kernel():
    """Two strand sets (the grid mark's / and \\), soft edged so each strand has a bright core, over a dim base. The light
    is a streak of glowing pools of the same weave in `fg`, across the dial at right angles to the lamp, and a dimmer
    one on the far side; each pool sits on a multiple of the pitch, so its strands continue the base's."""
    base = disc(
        [50, 50],
        WEAVE_PX,
        {
            "background-color": "surface-2",
            "gradient-to": "surface-1",
            "gradient-shape": "radial",
            "fill-dither": True,
            **weave_grid(),
            "fill-color": "muted",
            "fill-alpha": 42,
        },
    )
    lit = {"background-color": "surface-3", **weave_grid(), "fill-color": "fg", "fill-alpha": 100}
    # centres on multiples of the pitch; x + y constant is a line across the lamp
    return [
        base,
        *(lit_pool(x, 128 - x, 64, lit, 100) for x in (40, 56, 72, 88, 104)),
        *(lit_pool(x, 240 - x, 56, lit, 55) for x in (120, 136, 152)),
    ]


def weave_chords(pitch=12):
    """The esp32c3's weave: a ramp, written-out chords across the disc (shapes draw where marks do not) and the same pools
    as soft glows. Coarser, no strand highlight. Written out, not repeated: an expression per point costs more heap."""
    base = disc(
        [50, 50],
        WEAVE_PX,
        {
            "background-color": "surface-2",
            "gradient-to": "surface-1",
            "gradient-shape": "radial",
            "fill-dither": True,
        },
    )
    step = pitch / math.sqrt(2) / UNIT
    chords = []
    for sign in (1, -1):  # / and \
        reach = -WEAVE_RADIUS + step / 2
        while reach < WEAVE_RADIUS - 0.5:
            half = math.sqrt(WEAVE_RADIUS**2 - reach**2)
            ends = []
            for end in (-1, 1):
                along, across = end * half, reach
                ends.append(
                    [
                        to_hundredths(
                            50
                            + (
                                across * math.sin(math.radians(45))
                                + along * math.cos(math.radians(45))
                            )
                        ),
                        to_hundredths(
                            50
                            + sign
                            * (
                                across * math.cos(math.radians(45))
                                - along * math.sin(math.radians(45))
                            )
                        ),
                    ]
                )
            chords.append({"type": "line", "points": ends, "class": "strand"})
            reach += step
    glow = {"background-color": "fg"}
    return [
        base,
        group(chords),
        *(lit_pool(x, 128 - x, 64, glow, 38) for x in (40, 72, 104)),
        lit_pool(136, 104, 56, glow, 20),
    ]


def dial_marks():
    """The minute track and hour bars on the clean ring, and the windows that carry the readings."""
    ticks = repeat(
        60,
        [
            {
                "type": "line",
                "points": [[50, 50 - 40.2], [50, 50 - 38.6]],
                "rotate": {"expr": "i * 6"},
                "class": "tick",
            }
        ],
    )
    bars = repeat(
        12,
        [
            {
                "type": "polygon",
                "points": [
                    [49.3, 50 - 40.6],
                    [50.7, 50 - 40.6],
                    [50.7, 50 - 37.4],
                    [49.3, 50 - 37.4],
                ],
                "rotate": {"expr": "i * 30"},
                "class": "bar",
            }
        ],
    )
    pixels = int(round(2 * SUBDIAL_RADIUS * UNIT))
    windows = [
        *window(MOON_AT, pixels, pixels, CIRCLE),
        *window(NAME_AT, 52, 15, "0.4mm"),
    ]
    return [ticks, bars, *windows]


def gauge_marks():
    """Six ticks on the power sub-dial's 240 degree sweep, its low end in `danger`."""
    pixels = int(round(2 * SUBDIAL_RADIUS * UNIT))
    marks = [
        {
            "type": "line",
            "points": [
                around(GAUGE_AT, SUBDIAL_RADIUS * 0.72, -120 + 48 * index),
                around(GAUGE_AT, SUBDIAL_RADIUS * 0.9, -120 + 48 * index),
            ],
            "class": "mark_low" if index == 0 else "tick",
        }
        for index in range(6)
    ]
    return [*window(GAUGE_AT, pixels, pixels, CIRCLE), *marks]


def plasma_glass():
    """The globe's glass: a dark window with the lamp on its upper rim; the halo is a widget of its own."""
    pixels = int(round(2 * PLASMA_RADIUS * UNIT))
    return [
        *window(PLASMA_AT, pixels, pixels, CIRCLE),
        sector(PLASMA_RADIUS - 1.6, PLASMA_RADIUS - 0.6, LIGHT, 70, "fg", 55, PLASMA_AT),
    ]


def wall(plasma_on, backdrop="braid"):
    top = [*dial_marks(), *(plasma_glass() if plasma_on else gauge_marks())]
    if backdrop != "braid":
        weave = BACKDROPS[backdrop](CHIP["kernel"])
    else:
        weave = weave_kernel() if CHIP["kernel"] else weave_chords()
    return {
        "type": "box",
        "id": "wall",
        "width": "100%",
        "height": "100%",
        "at": [50, 50],
        "padding": 0,
        "cache": True,
        "style": {"background-color": "bg"},
        "children": [*bezel(), rims(), *weave, group(top)],
    }


# ------------------------------------------------------------------ the complications: live
def calendar():
    """The moon and the nameplate's lettering: both wait for a synced clock."""
    name = {"type": "label", "at": list(NAME_AT), "text": "BRAID", "class": "weekday"}
    return group(
        [*moon(MOON_AT, 8.4), name],
        binding=moon_bindings(),
        id="calendar",
        hidden={"expr": "g.time.valid == 0"},
    )


def readings(plasma_mode):
    """The date window and the battery reading, each a plate under the hands, so a hand passes over it. A plate is always
    there; its lettering waits for a synced clock (the date) or a battery (the level)."""
    date = []
    date += window(DATE_AT, DATE_WIDTH, 28, "0.6mm")
    for index, name in enumerate(WEEKDAYS):
        date.append(
            {
                "type": "label",
                "at": [DATE_AT[0] - 8.2, DATE_AT[1]],
                "text": name,
                "class": "weekday",
                "hidden": {"expr": f"(g.time.weekday + 1) * g.time.valid != {index + 1}"},
            }
        )
    waiting = {"expr": "g.time.valid == 0"}
    date.append(
        {
            "type": "label",
            "at": [DATE_AT[0] + 7.0, DATE_AT[1]],
            "text": {"$": "g.time.day"},
            "class": "day",
            "hidden": waiting,
        }
    )
    date.append(
        {
            "type": "line",
            "points": [[DATE_AT[0] - 1.8, DATE_AT[1] - 3.4], [DATE_AT[0] - 1.8, DATE_AT[1] + 3.4]],
            "class": "divider",
            "hidden": waiting,
        }
    )
    at = (PLASMA_AT[0], PLASMA_AT[1] + 8.6) if plasma_mode else (GAUGE_AT[0], GAUGE_AT[1] + 5.4)
    level = [
        chip(
            at,
            34,
            14,
            {
                "background-color": "bg",
                "border-width": 1,
                "border-color": "outline",
                "border-radius": "0.6mm",
            },
        ),
        {
            "type": "label",
            "at": list(at),
            "text": [{"$": "g.batt.level"}, "%"],
            "class": band_class("read"),
        },
    ]
    return [
        group(date, id="date"),
        group(level, id="level", hidden={"expr": "g.batt.present == 0"}),
    ]


def gauge():
    """The power sub-dial: a pointer over a 240 degree sweep and the level under the pivot; amber at the saver threshold,
    red at critical."""
    pointer = {
        "type": "polygon",
        "at": list(GAUGE_AT),
        "width": "100%",
        "height": "100%",
        "points": [[49.2, 51.2], [50.8, 51.2], [50.4, 42.2], [49.6, 42.2]],
        "rotate": {"expr": "-120 + g.batt.level * 2.4"},
        "class": band_class("gauge"),
    }
    pivot = chip(GAUGE_AT, 5, 5, {"background-color": "surface-3", "border-radius": CIRCLE})
    return group([pointer, pivot], id="power", hidden={"expr": "g.batt.present == 0"})


def plasma_halo():
    """The cold glow behind the filaments: a widget, so a low battery can turn it amber with a class (no fill key binds)."""
    node = disc(PLASMA_AT, 2 * PLASMA_RADIUS * UNIT - 2, {})
    node["class"] = band_class("halo")
    node["hidden"] = {"expr": "g.batt.present == 0"}
    return node


def plasma(flicker):
    """An energy core in place of the gauge. The battery level is the pattern: how many filaments burn, how far they reach
    and how large the core is. The seed moves every filament's kinks (`rand()` of seed, filament and joint, so every panel
    draws the same plasma at the same seed); `flicker` is how often it changes."""
    bindings = {
        "seed": {"expr": f"({FLICKER[flicker]}) * 29"},
        "level": {"expr": "g.batt.level / 100"},
        "burning": {"expr": "ceil(g.batt.level * 12 / 100)"},
        "reach": {"expr": f"{to_hundredths(PLASMA_RADIUS - 1.7)} * (0.42 + 0.58 * level)"},
    }
    sweep = 300  # degrees covered; the gap at six o'clock is where the reading sits
    angle = f"{-sweep // 2}+k*{to_hundredths(sweep / (FILAMENTS - 1))}"
    length = "reach*(0.72+0.28*rand(seed+k*7+1))"

    def joint(fraction, kink_seed):
        # a streamer bends one way (a random amount per filament, most at its middle) and jitters about the bend
        bend = f"(rand(seed+k*7+9)-0.5)*{to_hundredths(KINK * 2.2 * math.sin(math.pi * fraction))}"
        kink = (
            f"({bend}+(rand(seed+k*7+{kink_seed})-0.5)*{to_hundredths(KINK * 0.8)})"
            if kink_seed
            else "0"
        )
        return [
            {"expr": f"50+{fraction}*{length}*sin({angle})+{kink}*cos({angle})"},
            {"expr": f"50-{fraction}*{length}*cos({angle})+{kink}*sin({angle})"},
        ]

    points = [[50, 50], joint(0.25, 2), joint(0.5, 3), joint(0.75, 4), joint(1, 0)]
    hidden = {"expr": "(k * 5) % 12 >= burning"}
    filament = {
        "type": "line",
        "at": list(PLASMA_AT),
        "width": "100%",
        "height": "100%",
        "points": points,
        "hidden": hidden,
    }
    core = [
        {
            "type": "box",
            "at": list(PLASMA_AT),
            "width": {"expr": f"{to_hundredths(2 * UNIT)} * ({size})"},
            "height": {"expr": f"{to_hundredths(2 * UNIT)} * ({size})"},
            "class": band_class(layer),
        }
        for size, layer in (
            ("2.6 + 3.4 * level", "core_outer"),
            ("1.9 + 2.4 * level", "core_inner"),
        )
    ]
    core.append(
        {
            "type": "box",
            "at": list(PLASMA_AT),
            "width": {"expr": f"{to_hundredths(2 * UNIT)} * (1.1 + 1.4 * level)"},
            "height": {"expr": f"{to_hundredths(2 * UNIT)} * (1.1 + 1.4 * level)"},
            "class": "core_white",
        }
    )
    return group(
        [
            repeat(FILAMENTS, [{**filament, "class": band_class("glow")}], "k"),
            repeat(FILAMENTS, [{**filament, "class": band_class("arc")}], "k"),
            *core,
        ],
        binding=bindings,
        id="power",
        hidden={"expr": "g.batt.present == 0"},
    )


# ------------------------------------------------------------------ the hands

# right edge of a hand, tail to tip, as (along, across) in percent of the panel
HOUR = [(-6.0, 1.7), (9.0, 2.9), (25.0, 0)]
MINUTE = [(-7.0, 1.5), (14.0, 2.3), (34.6, 0)]
SECOND_BLADE = [[49.55, 59.5], [50.45, 59.5], [50.45, 50 - 36.2], [49.55, 50 - 36.2]]
SECOND_TAIL = [[48.9, 59.5], [51.1, 59.5], [51.1, 53.5], [48.9, 53.5]]
SECOND = [(SECOND_BLADE, "second"), (SECOND_TAIL, "weight")]  # each part and the shadow it casts


def hands():
    layers = [
        *lumilanged_hand(HOUR, "(g.time.hour % 12) * 30 + g.time.minute * 0.5", "hour"),
        *lumilanged_hand(MINUTE, "g.time.minute * 6", "minute"),
        *body(SECOND, "g.time.second * 6", "second_blade"),
    ]
    if EXPERIMENT["hands"] == "second":
        layers = body(SECOND, "g.time.second * 6", "second_blade")
    elif EXPERIMENT["hands"] == "none":
        layers = [
            {
                "type": "polygon",
                "points": [[0, 0], [1, 0], [1, 1]],
                "style": {"fill-color": "bg", "opacity": 1},
            }
        ]
    return [
        group(layers, id="hands", hidden={"expr": "g.time.valid == 0"}),
        *cap((50, 50), 2.6),
    ]


def classes():
    paint = {
        **hand_classes(),
        "strand": {"stroke-color": "muted", "stroke-width": 1, "opacity": 60},
        "tick": {"stroke-color": "muted", "stroke-width": 1},
        "mark_low": {"stroke-color": "danger", "stroke-width": 1},
        "bar": {"fill-color": "fg"},
        "divider": {"stroke-color": "outline", "stroke-width": 1},
        "weekday": {"font": "caption", "color": "muted"},
        "day": {"font": "body", "color": "fg"},
        "core_white": {"background-color": "fg", "border-radius": CIRCLE},
        "ray": {"stroke-color": "fg", "stroke-width": 1, "opacity": 12},
    }
    for tone, token in (("ok", None), ("warn", "warn"), ("danger", "danger")):
        paint[f"gauge_{tone}"] = {"fill-color": token or "fg"}
        paint[f"read_{tone}"] = {"font": "caption", "color": token or "fg"}
        paint[f"arc_{tone}"] = {"stroke-color": token or "fg", "stroke-width": 1}
        paint[f"glow_{tone}"] = {"stroke-color": token or "cool", "stroke-width": 3, "opacity": 34}
        paint[f"halo_{tone}"] = {
            "background-color": token or "cool",
            "fill-glow": 100,
            "background-opacity": 55,
        }
        paint[f"core_outer_{tone}"] = {
            "background-color": token or "cool",
            "opacity": 30,
            "border-radius": CIRCLE,
        }
        paint[f"core_inner_{tone}"] = {
            "background-color": token or "cool",
            "opacity": 60,
            "border-radius": CIRCLE,
        }
    return paint


def build_doc(kernel=True, plasma_flicker=None, clock=None, name="watch_braid", backdrop="braid"):
    """`clock` sets the declared defaults, all a host with no clock feed can show: a still 10:10:30 on a synced clock. A
    panel that feeds g.time.valid as 0 (no clock yet) hides the hands and the date, whatever the defaults say. Draw order,
    bottom to top: the wall, the complications with their plates, the three hands, the pivot cap."""
    CHIP["kernel"] = kernel
    drawn = hands()
    live = [
        calendar(),
        *([plasma_halo()] if plasma_flicker else []),
        plasma(plasma_flicker) if plasma_flicker else gauge(),
        *readings(plasma_flicker is not None),
        *drawn,
    ]
    root = {
        "type": "box",
        "width": "fill",
        "height": "fill",
        "style": {"padding": 0, "background-color": "bg"},
        "children": [wall(plasma_flicker is not None, backdrop), *live],
    }
    return tidy(
        rounded(
            {
                "lumilang": 1,
                "id": name,
                "globals": declared(clock or CLOCK),
                "classes": classes(),
                "root": root,
            }
        )
    )


def build_esp32c3():
    return build_doc(kernel=False, name="watch_braid_c3")


def build_plasma():
    return build_doc(plasma_flicker="fast", name="watch_braid_plasma")


def build_plasma_esp32c3():
    return build_doc(kernel=False, plasma_flicker="second", name="watch_braid_plasma_c3")


def command_line(arguments):
    """`--preview CLOCK [c3] [plasma=MODE]` prints one document with that clock set; `--measure[-state]` the state-key
    form for pricing, `hands=none|second` and `3,5` (wall children to leave out) to price a part."""
    mode, rest = arguments[0], arguments[1:]
    words = {word for word in rest if "," not in word and "=" not in word}
    option = {word.split("=")[0]: word.split("=")[1] for word in rest if "=" in word}
    numbers = next((word for word in rest if "," in word), None)
    EXPERIMENT["hands"] = option.get("hands", "all")
    kernel, plasma_mode = "c3" not in words, option.get("plasma")
    backdrop = option.get("backdrop", "braid")
    if mode == "--preview":
        clock = tuple(int(x) for x in numbers.split(","))
        print(
            json.dumps(
                build_doc(kernel=kernel, plasma_flicker=plasma_mode, clock=clock, backdrop=backdrop)
            )
        )
        return
    document, state = as_state_keys(
        build_doc(kernel=kernel, plasma_flicker=plasma_mode, clock=CLOCK, backdrop=backdrop)
    )
    if numbers:
        children = document["root"]["children"][0]["children"]
        document["root"]["children"][0]["children"] = [
            child
            for position, child in enumerate(children)
            if str(position) not in numbers.split(",")
        ]
    print(json.dumps(state if mode == "--measure-state" else document))


def backdrop_documents():
    """Each other dial material as a kernel document and a c3 one: file suffix -> builder."""
    docs = {}
    for backdrop in BACKDROPS:
        docs[backdrop] = lambda backdrop=backdrop: build_doc(
            kernel=True, name=f"watch_braid_{backdrop}", backdrop=backdrop
        )
        docs[f"{backdrop}-c3"] = lambda backdrop=backdrop: build_doc(
            kernel=False, name=f"watch_braid_{backdrop}_c3", backdrop=backdrop
        )
    return docs


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] in ("--preview", "--measure", "--measure-state"):
        command_line(sys.argv[1:])
        sys.exit(0)
    docs = {
        "c3": build_esp32c3,
        "plasma": build_plasma,
        "plasma-c3": build_plasma_esp32c3,
        **backdrop_documents(),
    }
    sys.exit(main(__file__, build_doc, None, docs=docs))
