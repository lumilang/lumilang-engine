"""Composite backdrops: two or three materials of _surfaces.py layered into one scene, one per real product. @req UI-131

A composite is a ground, a part-level material and a reading that colours them. The ground is `lift` or one state
wash (a tonal step, then a hue only as state) and is the page's one `cache` box. The part is a node of the layout, a
plate, band, platter, level or ring face, carrying a mark (the engraving, the brushing, the grille, the hatching), so
it sits where the layout puts it on any panel. The state is a `bands()` class on that node, outside the cache: a flip
repaints the part and what lies under it, not the wall. Text sits on a flat chip or on the ground, never on a mark
or a ramp that is not the ground's own, so a 1-bit panel (paper and ink, no ramp) keeps every reading.

Every composite is built twice: `marks=True` for a chip that draws the fill kernel's marks (fill level 2) and
`marks=False` for the esp32c3, which draws ramps only (fill level 1): the part keeps its ramp, rim and colour and
loses the mark alone. Colours are theme tokens, never hex. The base layout is the landscape rectangle's; a `round`
patch resizes or hides what the 240 round has no room for (a `when` patch cannot move a node, so a node that sits
elsewhere on a round is a second node, hidden on the other shape).
"""
import _surfaces as surfaces

MARK_KEYS = ("fill-pattern", "fill-color", "fill-alpha", "fill-level", "fill-pitch", "fill-angle", "fill-jitter",
             "fill-count")
RAMP_KEYS = ("gradient-to", "gradient-via", "gradient-via-at", "gradient-shape", "gradient-direction", "fill-dither")
GRAIN_KEYS = ("fill-grain", "fill-seed")
ROUND = "round"


def material(style, marks, tonal=False):
    """`style` as the chip draws it: a mark is fill level 2, so without `marks` the part keeps its ramp and grain. A
    `tonal` ramp (a part one shade lighter at its centre, a lit face) is the dearest pixel there is and the one nobody
    sees, so it is its near stop, flat, on every chip; a ramp that carries a state colour (a halo, a sky) stays."""
    skip = (() if marks else MARK_KEYS + GRAIN_KEYS) + (RAMP_KEYS if tonal else ())
    return {key: value for key, value in style.items() if key not in skip}


def ground(marks):
    """The page's one cache box: the lit face, or on the esp32c3 (no cache, every change repaints under it) one flat tone."""
    return surfaces.wall([], style=surfaces.lift(grain=2) if marks else {"background-color": "bg"})


def rim(radius=surfaces.CIRCLE, opacity=60, color="outline", width=1):
    """A hairline rehaut or edge: a transparent box whose border alone draws, over the part it frames."""
    return {"type": "box", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
            "style": {"background-opacity": 0, "border-width": width, "border-color": color, "border-radius": radius,
                      "opacity": opacity}}


def halo(tint, level, peak=70, base="surface-1"):
    """A lit ring: a radial wash that is the ground at the centre and at the rim and the tint at `peak` percent of the
    reach, so the colour sits around a flat chip and never under its text. The kernel's one ramp has three stops;
    a 1-bit panel drops the middle one, which leaves the ground."""
    return {"background-color": base, "gradient-via": tint, "gradient-via-at": peak, "gradient-to": base,
            "gradient-shape": "radial", "fill-dither": True, "background-opacity": level}


def chip(width, height, radius, children, **more):
    """The flat card a reading sits on: `surface-1`, a hairline that is the 1-bit panel's only edge, so text never lies
    on a dither, a mark or a wash on any display class."""
    node = {"type": "col", "width": width, "height": height, "align": "center", "justify": "center", "gap": 0,
            "style": {"background-color": "surface-1", "border-radius": radius, "border-width": 1,
                      "border-color": "outline"}, "children": children}
    node.update(more)
    return node


def text(content, role="label", color="fg", reserve=None, **more):
    """A label; a bound text names its widest value in `reserve`, so what stands beside it does not move."""
    node = {"type": "label", "text": content, "style": {"font": role, "color": color}, **more}
    if reserve:
        node.update(reserve=reserve)
        node.setdefault("text-align", "center")
    return node


def icon(name, tint="fg", description=None, **more):
    return {"type": "image", "src": name, "alt": description or name.split(":")[-1], "tint": tint, **more}


def on_round(node, **patch):
    """`patch` (a size, hidden) for the 240 round, which is `round` and `compact`."""
    return {**node, "when": {**node.get("when", {}), ROUND: {**node.get("when", {}).get(ROUND, {}), **patch}}}


def rectangle_only(node):
    return on_round(node, hidden=True)


def round_only(node):
    return on_round({**node, "hidden": True}, hidden=False)


def side_column(node_id, children, gap="2mm"):
    """A column of readings beside the part, centred in the layout's height (a column stretches to it)."""
    return {"type": "col", "id": node_id, "height": "fill", "gap": gap, "align": "center", "justify": "center",
            "children": children}


def screen(children, **more):
    """The foreground's layout: a row on a rectangle (a column on a round), centred, over the page's wall."""
    flowed = [{key: value for key, value in child.items() if key != "at"} for child in children]
    return {"type": "row", "id": "layout", "width": "fill", "height": "fill", "align": "center", "justify": "center",
            "gap": "3mm", "padding": "2mm", "children": flowed, **more}


def step_key(node_id, symbol, delta, key, low, high):
    """A step key: a flat lift platter (the press dims it, SPEC.md's look rule for a painted fill)."""
    return {"type": "row", "id": node_id, "width": "12mm", "height": "12mm", "class": "platter_off",
            "on": {"tap": {"set": {key: {"expr": f"clamp({key} {delta}, {low}, {high})"}}, "emit": f"thermostat.{key}"}},
            "children": [text(symbol, "title")]}


def key_look(marks, radius="3mm"):
    """The platter every composite's keys share: a flat lit step (a ramp, so a 1-bit panel draws it as paper with a
    hairline), the press dimming it, as `platter()` does. The esp32c3 draws it flat."""
    looks = surfaces.platter(material(surfaces.lift("surface-2", "surface-1", "to-bottom"), marks, True),
                             material({"background-color": "accent", "fill-grain": 2, "fill-seed": 7}, marks, True),
                             radius=radius)
    return {name: {**look, "align": "center", "justify": "center"} for name, look in looks.items()}


def by_code(key, pairs, default=None):
    """A class condition over a numeric code: `pairs` of (class, code), the rest `default` (or the first pair)."""
    picked = default or pairs[0][0]
    for name, code in reversed(pairs):
        picked = {"$": key, "eq": code, "then": name, "else": picked}
    return picked


# ------------------------------------------------------------------------------------------ thermostat

def thermostat(marks=True):
    """A machined dial under a state light, for a thermostat: lift ground, an engraved dial disc, and a lit ring of
    the call's colour (heat, cool, none) inside the setpoint arc, around a flat reading chip. The ring is the arc's
    own box, so it lies over the engraving and lets the rings through; the arc's stroke carries the same colour."""
    ring = {"track-color": "surface-3", "arc-width": "1.2mm", "arc-knob": False, "from": 135, "to": 45, "color": "fg"}
    classes = {**key_look(marks)}
    for name, tint, strength in (("ring_idle", "muted", 0), ("ring_heat", "heat", 45), ("ring_cool", "cool", 45)):
        classes[name] = surfaces.ring_face(halo(tint, strength) if strength else {}, {**ring, "arc-color": tint})
    call = surfaces.bands("hvac", [("ring_heat", {"gt": 0}), ("ring_cool", {"lt": 0}), ("ring_idle", None)])
    reading = chip("18mm", "18mm", surfaces.CIRCLE, [
        text({"$": "caption"}, "caption", "muted", reserve="Cooling to"),
        text({"$": "setpoint", "min": 16, "max": 30, "step": 0.5}, "numeral"),
        text({"$": "now_text"}, "caption", "muted", reserve="now 26.1°")], id="reading")
    ring_node = {"type": "arc", "id": "setpoint_ring", "class": call, "at": [50, 50], "width": "92%", "height": "92%",
                 "value": {"$": "setpoint", "min": 16, "max": 30}, "children": [reading]}
    dial = on_round(surfaces.plate(material(surfaces.engraved("rings", alpha=22, level=20, pitch="0.8mm"), marks, True), size="32mm",
                            children=[ring_node, rim()], id="dial"), width="30mm", height="30mm")
    dial.update(drag={"zone": {"ring": {"inner": "5mm"}}, "angle": {"set": "setpoint", "min": 16, "max": 30, "step": 0.5,
                                                                     "min-angle": 135, "max-angle": 45}},
                on={"drag-end": "thermostat.setpoint"})
    keys = rectangle_only(side_column("keys", [
        text("Living room", "label", "muted"),
        {"type": "row", "gap": "3mm", "children": [step_key("down", "-", "- 0.5", "setpoint", 16, 30),
                                                    step_key("up", "+", "+ 0.5", "setpoint", 16, 30)]},
        text({"$": "mode_text"}, "caption", "muted", reserve="Cool, auto")], "3mm"))
    return surfaces.document("thermostat", surfaces.Recipe(ground(marks), classes), screen([dial, keys]))


# ------------------------------------------------------------------------------------------ media controller

def media(marks=True):
    """A hi-fi front for a media controller: a brushed faceplate under the transport, a perforated speaker band at
    the edge that lights its holes while the music plays, and the play key lit by the same state. Lift ground."""
    classes = {**key_look(marks, "3.5mm")}
    for name, ink, alpha in (("speaker_idle", "outline", 25), ("speaker_lit", "accent", 25)):
        classes[name] = {**material(surfaces.grille(ink=ink, pitch="1.8mm", level=25, alpha=alpha, base="surface-2"), marks),
                         "border-width": 1, "border-color": "outline"}
    playing = {"$": "playing", "eq": 1, "then": "speaker_lit", "else": "speaker_idle"}
    side = {"type": "box", "id": "speaker_side", "at": [0, 50], "width": "40mm", "height": "100%", "padding": 0,
            "class": playing, "when": {ROUND: {"hidden": True}}}
    floor = {"type": "box", "id": "speaker_floor", "at": [50, 100], "width": "100%", "height": "14mm", "padding": 0,
             "class": playing, "hidden": True, "when": {ROUND: {"hidden": False}}}
    now_playing = [text({"$": "title"}, "label", reserve="Blue in Green"), text({"$": "artist"}, "caption", "muted", reserve="Miles Davis")]

    def transport(node_id, name, lit, size="10mm", round_size="7.5mm"):
        cls = {"$": "playing", "eq": 1, "then": "platter_on", "else": "platter_off"} if lit else "platter_off"
        tint = {"$": "playing", "eq": 1, "then": "on-accent", "else": "fg"} if lit else "fg"
        return {"type": "row", "id": node_id, "width": size, "height": size, "class": cls,
                "when": {ROUND: {"width": round_size, "height": round_size}},
                "on": {"tap": {"emit": f"media.{node_id}"}},
                "children": [icon(name, tint, description="play or pause" if lit else None)]}
    keys = {"type": "row", "id": "transport", "gap": "3mm", "align": "center", "justify": "center", "when": {ROUND: {"gap": "2mm"}},
            "children": [transport("previous", "mdi:skip-previous", False),
                         transport("play", {"$": "playing", "eq": 1, "then": "mdi:pause", "else": "mdi:play"}, True,
                                   "12mm", "9mm"),
                         transport("next", "mdi:skip-next", False)]}
    content = {"type": "col", "id": "faceplate_content", "width": "100%", "height": "100%", "at": [50, 50], "gap": "3mm",
               "align": "center", "justify": "center", "children": [
                   rectangle_only(chip("33mm", "10mm", "2mm", now_playing, id="now_playing")), keys]}
    plate = on_round(surfaces.plate(material(surfaces.brushed("to-right", depth=9, grain=4), marks, True), size=("46mm", "30mm"), radius="4mm",
                             id="faceplate", children=[content, rim("4mm", opacity=70)]), width="31mm", height="13mm")
    title = round_only({"type": "col", "id": "title_round", "gap": 0, "align": "center", "children": now_playing})
    # the rectangle leaves the speaker's 20 mm free; the round stacks the title over the plate and above its floor band
    spacer = rectangle_only({"type": "box", "id": "speaker_room", "width": "14mm", "height": "10mm", "padding": 0})
    floor_room = round_only({"type": "box", "id": "floor_room", "width": "10mm", "height": "6mm", "padding": 0})
    layout = screen([spacer, title, plate, floor_room], when={ROUND: {"type": "col", "gap": "2mm"}})
    return surfaces.document("media", surfaces.Recipe(ground(marks), classes), side, floor, layout)


# ------------------------------------------------------------------------------------------ lock

def lock(marks=True):
    """A smart lock's brushed backplate: the escutcheon (a pill on a rectangle, a disc on a round) brushed along its
    grain, a knurled thumb-turn on it, and a lit ring between them that is the lock's state (locked ok, unlocked
    warn, jammed danger). The ring and the thumb-turn's rim read one band rule."""
    thumb_grip = material(surfaces.engraved("spokes", alpha=25, level=25, count=24, base=("surface-3", "surface-2")), marks, True)
    classes = {}
    for name in ("ok", "warn", "danger"):
        classes[f"state_{name}"] = {**halo(name, 50, peak=75, base="surface-2"), "border-radius": surfaces.CIRCLE}
        classes[f"knob_{name}"] = {**thumb_grip, "border-radius": surfaces.CIRCLE, "border-width": 2, "border-color": name,
                                   "align": "center", "justify": "center", "while": [{"state": "pressed", "opacity": 60}]}
    ladder = [("danger", {"ge": 2}), ("warn", {"ge": 1}), ("ok", None)]
    state_ring = {"type": "box", "id": "state_ring", "at": [50, 36], "width": "20mm", "height": "20mm", "padding": 0,
                  "class": surfaces.bands("lock", [(f"state_{tone}", condition) for tone, condition in ladder])}
    knob = {"type": "row", "id": "thumb_turn", "at": [50, 36], "width": "12mm", "height": "12mm", "padding": 0,
            "class": surfaces.bands("lock", [(f"knob_{tone}", condition) for tone, condition in ladder]), "on": {"tap": {"emit": "lock.toggle"}},
            "children": [icon({"$": "lock_icon"}, "fg", description="lock state")]}
    reading_lines = [text({"$": "door"}, "caption", "muted", reserve="Front door"), text({"$": "lock_text"}, "title", reserve="Unlocked"),
                     text({"$": "battery_text"}, "caption", "muted", reserve="Battery 86 %")]
    reading_round = {**chip("21mm", "7.5mm", "2mm", reading_lines[1:2], id="reading_round"), "at": [50, 74], "hidden": True,
                     "when": {ROUND: {"hidden": False}}}
    plate = on_round(surfaces.plate(material(surfaces.brushed("to-bottom", depth=10, grain=4), marks, True), size=("22mm", "40mm"),
                             children=[state_ring, knob, reading_round, rim(opacity=70)], id="escutcheon"),
                     width="30mm", height="30mm")
    reading = rectangle_only(chip("26mm", "17mm", "2mm", reading_lines, id="reading"))
    return surfaces.document("lock", surfaces.Recipe(ground(marks), classes), screen([plate, reading]))


# ------------------------------------------------------------------------------------------ washing machine

def washer(marks=True):
    """A washing machine's door: an engraved chrome ring, a glass whose tint and mark follow the cycle (water and
    bubbles while washing, cool and bubbles rinsing, spokes spinning, ok when done), and the progress arc whose
    own box is that glass. The time reads on a pill over the glass; on a rectangle the text stands beside the door."""
    ring = {"track-color": "surface-3", "arc-width": "1.2mm", "arc-knob": False, "from": 270, "to": 270, "color": "fg"}
    drum = {"fill-pattern": "dots", "fill-color": "fg", "fill-alpha": 24, "fill-level": 14, "fill-pitch": "1.6mm"}
    blur = {"fill-pattern": "spokes", "fill-color": "fg", "fill-alpha": 18, "fill-level": 25, "fill-count": 24}
    classes = {**key_look(marks)}
    for name, tint, mark in (("wash", "water", drum), ("rinse", "cool", drum), ("spin", "muted", blur), ("done", "ok", {})):
        glass = {**surfaces.wash(tint, 60, "radial", to="surface-1"), **(material(mark, marks) if mark else {})}
        classes[f"glass_{name}"] = surfaces.ring_face(glass, {**ring, "arc-color": tint})
    cycle = surfaces.bands("phase", [("glass_done", {"ge": 4}), ("glass_spin", {"ge": 3}), ("glass_rinse", {"ge": 2}),
                              ("glass_wash", None)])
    glass = {"type": "arc", "id": "progress_ring", "class": cycle, "at": [50, 50], "width": "82%", "height": "82%",
             "value": {"$": "progress", "min": 0, "max": 100}}
    pill = {**chip("15mm", "9.5mm", "3mm", [text({"$": "phase_text"}, "caption", "muted", reserve="Rinse"),
                                           text({"$": "remaining_text"}, "title", reserve="0:38")], id="remaining"),
            "at": [50, 58], "hidden": True, "when": {ROUND: {"hidden": False}}}
    door = on_round(surfaces.plate(material(surfaces.engraved("rings", alpha=22, level=20, pitch="0.6mm", base=("surface-3", "surface-1")),
                                    marks, True), size="34mm", children=[glass, pill, rim()], id="door"),
                    width="30mm", height="30mm")
    side = rectangle_only(side_column("side", [
        text({"$": "program"}, "label", "muted", reserve="Cottons 40°"), text({"$": "remaining_text"}, "numeral", reserve="0:38"),
        text({"$": "phase_text"}, "caption", "muted", reserve="Rinse"),
        {"type": "row", "id": "pause", "width": "26mm", "height": "10mm", "class": "platter_off",
         "on": {"tap": {"emit": "washer.pause"}}, "children": [text("Pause", "label")]}]))
    return surfaces.document("washer", surfaces.Recipe(ground(marks), classes), screen([door, side]))


# ------------------------------------------------------------------------------------------ power

def power(marks=True, bars=6):
    """A home battery and solar view: the battery's charge as a ring whose lit face follows the charge band (danger,
    warn, ok), and beside it the day's hourly production as columns of liquid, solid where measured and hatched where
    forecast (the convention of an energy chart). The hatching is a mark in the column's own box; the esp32c3 draws the
    forecast as a translucent column instead."""
    ring = {"track-color": "surface-3", "arc-width": "1.2mm", "arc-knob": False, "from": 135, "to": 45, "color": "fg"}
    classes = {}
    for name in ("danger", "warn", "ok"):
        classes[f"soc_{name}"] = surfaces.ring_face(halo(name, 45, peak=72), {**ring, "arc-color": name})
    hatch = {"fill-pattern": "lines", "fill-color": "light", "fill-alpha": 100, "fill-level": 30, "fill-pitch": "1.2mm",
             "fill-angle": 45}
    # a mark needs a ground of another colour to show: the forecast is hatching on the trough's own tone, and the
    # esp32c3, which draws no mark, draws it as a translucent column instead
    forecast = ({"background-color": "surface-2", **hatch} if marks
                else {"background-color": "light", "background-opacity": 30})
    forecast.update(**{"border-width": 1}, **{"border-color": "light"})
    classes["column_measured"] = surfaces.wash("light", 100, "to-bottom", to="outline", hold=70)
    classes["column_forecast"] = forecast
    classes["trough"] = {"background-color": "surface-2", "border-width": 1, "border-color": "outline",
                         "border-radius": "1mm"}
    charge_bands = surfaces.bands("soc", [("soc_danger", {"lt": 15}), ("soc_warn", {"lt": 30}), ("soc_ok", None)])
    charge = on_round(chip("15mm", "15mm", surfaces.CIRCLE, [text({"$": "soc_text"}, "title", reserve="100%"),
                                                      text("Battery", "caption", "muted")], id="charge"),
                      width="13mm", height="13mm")
    dial = on_round({"type": "arc", "id": "charge_ring", "class": charge_bands, "width": "28mm", "height": "28mm",
                     "value": {"$": "soc", "min": 0, "max": 100}, "children": [charge]}, width="20mm", height="20mm")

    def production(node_id, hours, columns="4.5mm", **more):
        columns = [{**surfaces.level(f"p{hour}", f"{node_id}_{hour}", {"$": "hour", "ge": hour, "then": "column_measured",
                                                                  "else": "column_forecast"}),
                    "width": columns, "height": "fill"} for hour in range(hours)]
        return {"type": "row", "id": node_id, "gap": "1mm", "padding": "1mm", "children": columns,
                "style": {"background-color": "surface-1", "border-width": 1, "border-color": "outline",
                          "border-radius": "2mm"}, **more}
    side = rectangle_only(side_column("readings", [
        text("Solar", "caption", "muted"), text({"$": "solar_text"}, "numeral", reserve="3.2 kW"),
        production("production", bars, width="36mm", height="17mm"), text("Hatched: forecast", "caption", "muted")]))
    strip = round_only(production("production_round", 4, width="16mm", height="5.5mm", columns="2.8mm"))
    return surfaces.document("power", surfaces.Recipe(ground(marks), classes),
                      screen([dial, side, strip], when={ROUND: {"type": "col", "gap": "2mm"}}))


# ------------------------------------------------------------------------------------------ weather

CONDITIONS = (("clear", 0, "cool", None), ("cloud", 1, "muted", None), ("rain", 2, "water", "lines"), ("snow", 3, "fg", "dots"),
         ("fog", 4, "muted", "dither"))
PRECIPITATION = {
    "lines": {"fill-pattern": "lines", "fill-color": "water", "fill-alpha": 80, "fill-level": 24, "fill-pitch": "1.3mm",
              "fill-angle": 135},
    "dots": {"fill-pattern": "dots", "fill-color": "fg", "fill-alpha": 80, "fill-level": 18, "fill-pitch": "2mm"},
    "dither": {"fill-pattern": "dither", "fill-color": "fg", "fill-alpha": 40, "fill-level": 30}}


def weather(marks=True):
    """A weather card whose sky and precipitation are one condition: the wall is a state wash (the sky, a hue that is
    the condition and nothing else), and a band along the top carries the precipitation as a mark (rain hatches, snow
    dots, fog a halftone) on an opaque cloud deck, since a mark needs a ground of another colour to show. Text sits
    on the sky and on flat chips, never in the band. The esp32c3 draws the deck as a tinted strip."""
    wall = {**surfaces.wall([]), "class": by_code("sky", [(f"sky_{name}", code) for name, code, _, _ in CONDITIONS])}
    del wall["style"]   # a node's `style` beats its classes: the sky is the class
    # the sky is steep (a hue to the page over the whole height), so the esp32c3 draws it undithered
    classes = {f"sky_{name}": {**surfaces.wash(tint, 30 if name == "snow" else 52, "to-bottom", to="bg"),
                               **({} if marks else {"fill-dither": False})} for name, _, tint, _ in CONDITIONS}
    for name, _code, tint, mark in CONDITIONS:
        if mark:
            classes[f"deck_{name}"] = ({"background-color": "surface-1", **PRECIPITATION[mark]} if marks
                                       else {"background-color": tint, "background-opacity": 24})
    classes["deck_dry"] = {"background-opacity": 0}
    deck = by_code("sky", [(f"deck_{name}", code) for name, code, _, mark in CONDITIONS if mark], default="deck_dry")
    band = {"type": "box", "id": "precipitation", "at": [50, 0], "width": "100%", "height": "16mm", "padding": 0,
            "class": deck, "when": {ROUND: {"height": "14mm"}}}
    now = chip("34mm", "32mm", "8mm", [
        icon({"$": "sky_icon"}, {"$": "sky", "eq": 0, "then": "light", "else": "fg"}, description="weather"),
        {"type": "row", "gap": "0.5mm", "align": "start", "justify": "center", "width": "fill",
         "children": [text({"$": "temp_text"}, "display", reserve="-88°")]},
        text({"$": "sky_text"}, "title", reserve="Light rain"),
        rectangle_only(text({"$": "range_text"}, "caption", "muted", reserve="H 16°  L 9°"))], id="now",
        when={ROUND: {"width": "22mm", "height": "22mm"}})
    hours = rectangle_only(side_column("next_hours", [
        chip("20mm", "10mm", "2mm", [text({"$": f"h{slot}_hour"}, "caption", "muted", reserve="14h"),
                                     text({"$": f"h{slot}_temp"}, "label", reserve="14°")], id=f"hour_{slot}")
        for slot in range(3)]))
    return surfaces.document("weather", surfaces.Recipe(wall, classes), band, screen([now, hours]))
