#!/usr/bin/env python3
"""Generate ha_concepts: Home Assistant widget concepts native to two design languages, Material and Glass.

Material (drawn in the `enamel` direction): the tile is the control, tonal fills instead of shadows, a large value
over a small label, shape as state (a corner radius that changes between off, on and held). Glass (`lumen`):
tall capsules whose fill is the value, round toggles clustered on one platter, artwork bleeding into the glass,
big numerals, light that follows state. Each concept is its own document, `ha_concepts-<look>-<widget>`, drawing
the concept in several states side by side at its 3.5-inch grid cell size; four more compose a home page per
look at 480x320 and 800x480. ha_concepts.lumi.json is the Material home at 480x320. One state file serves every
document (each concept's keys carry its own prefix), and one theme message per look and mode goes beside them.
Tokens only: the look's colours come from the theme message.
"""
import base64
import importlib.util
import math
import pathlib
import sys

HERE = pathlib.Path(__file__).absolute().parent
sys.path.append(str(HERE.parent))
sys.path.append(str(HERE.parent.parent))
import _common  # noqa: E402
from _house import tidy  # noqa: E402  a class one node names becomes its style, an unused one goes
import theme  # noqa: E402  lumilang/theme.py: the theme messages are derived, never typed
from _values import calc, pick, read  # noqa: E402

_rg = importlib.util.spec_from_file_location("room_glass_gen", HERE.parent / "room_glass" / "generate.py")
_room_glass = importlib.util.module_from_spec(_rg)
_rg.loader.exec_module(_room_glass)
GLOW = _room_glass.glow_a8()   # room_glass's soft disc: one A8 picture, tinted and scaled per instance
C1 = (33.4, 13.4)     # one 3.5" grid cell, mm: 2 columns x 3 fixed rows, 2.5 mm inset, 2 mm gaps, no header
G = 2.0


def _art_px(n):
    """The sample album art, drawn from shapes so the bytes need no image library: dusk sky, sun, sea, hills."""
    hills = [(0, 1), (0.31, 0.646), (0.57, 0.833), (0.83, 0.604), (1, 0.75)]
    def ridge(u):
        for (u0, v0), (u1, v1) in zip(hills, hills[1:]):
            if u <= u1:
                return v0 + (v1 - v0) * (u - u0) / (u1 - u0)
        return hills[-1][1]
    px = []
    for y in range(n):
        v = (y + 0.5) / n
        for x in range(n):
            u = (x + 0.5) / n
            c = (250 * (1 - v) + 40 * v, 120 * (1 - v) + 30 * v, 90 * (1 - v) + 120 * v)
            if (u - 0.5) ** 2 + (v - 0.4) ** 2 < 0.21 ** 2:
                c = (255, 214, 120)
            for i in range(6):
                if 0.625 + i * 0.0625 <= v < 0.645 + i * 0.0625:
                    c = (30 + 8 * i, 20 + 6 * i, 80 + 10 * i)
            if v >= ridge(u):
                c = (25, 18, 60)
            px.append(tuple(round(ch) for ch in c))
    return px


def _rgb565(px):
    return b"".join((((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).to_bytes(2, "little") for r, g, b in px)


def _head(cf, w, h):
    return bytes([0x19, cf, 0, 0]) + w.to_bytes(2, "little") + h.to_bytes(2, "little") + (w * 2).to_bytes(2, "little") + bytes(2)


def art_rgb565(n):
    """The art as one RGB565 image at n x n, drawn 1:1 (a scaled picture loses its corner radius)."""
    return base64.b64encode(_head(0x12, n, n) + _rgb565(_art_px(n))).decode()


def _ambient(w=64, h=26, n=64):
    """The art's colours as a soft field the platter is lit by: RGB565A8, averaged and blurred, alpha falling to 0
    at every edge so the scaled picture's square corners never show inside the rounded platter."""
    art = _art_px(n)
    def at(x, y):
        return art[min(n - 1, max(0, y)) * n + min(n - 1, max(0, x))]
    rgb = []
    for y in range(h):
        for x in range(w):
            sx, sy = int((x + 0.5) * n / w), int((y + 0.5) * n / h)
            box = [at(sx + dx, sy + dy) for dx in range(-4, 5, 2) for dy in range(-6, 7, 3)]
            rgb.append(tuple(sum(c[i] for c in box) // len(box) for i in range(3)))
    alpha = bytes(round(230 * max(0.0, math.sin(math.pi * (y + 0.5) / h) ** 1.2 * math.sin(math.pi * (x + 0.5) / w) ** 0.9
                                  * (1 - 0.6 * (x + 0.5) / w))) for y in range(h) for x in range(w))
    return base64.b64encode(_head(0x14, w, h) + _rgb565(rgb) + alpha).decode()


AMBIENT = _ambient()
COMPONENTS = {"glow": {"params": {"tint": None},
                       "root": {"type": "image", "src": {"data": GLOW}, "alt": "glow", "fit": "fill", "tint": {"param": "tint"}}}}

def cells(w, h):
    if isinstance(w, float):
        return (w, h)
    return (round(C1[0] * w + G * (w - 1), 1), round(C1[1] * h + G * (h - 1), 1))


def mm(v):
    return f"{v}mm"


def L(text, font="label", color="fg", **kw):
    return {"type": "label", "text": text, "style": {"font": font, "color": color}, **kw}


def num(key, lo, hi, step=1, font="numeral", color="fg", reserve=False, **kw):
    b = {"$": key, "min": lo, "max": hi, "step": step} if reserve else read(key, step=step)
    return L(b, font, color, **kw)


def icon(name, tint="fg", **kw):
    n = {"type": "image", "src": name, "alt": name.split(":")[-1] if isinstance(name, str) else "play or pause", "tint": tint}
    n.update(kw)
    return n


def checked_on(k):
    return read(k, eq=1)   # write-back: checked


def on(k):
    return read(k, eq=1)


def off(k):
    return read(k, ne=1)


# ---------------------------------------------------------------- Material (enamel)
M_CLASSES = {
    # tonal elevation: surface-1 at rest, surface-2 lit; shape as state: 3 mm square-ish off, 8 mm soft on
    "m_tile": {"background-color": "surface-1", "border-radius": "3mm",
               "while": [{"state": "checked", "background-color": "surface-2", "border-radius": "8mm", "duration": 250},
                         {"state": "pressed", "background-color": "surface-3"}]},
    "m_card": {"background-color": "surface-1", "border-radius": "6mm", "padding": "2mm", "align": "start"},
    "m_icobtn": {"width": "9mm", "height": "9mm", "border-radius": "4.5mm", "align": "center", "justify": "center",
                 "background-color": "surface-3",
                 "while": [{"state": "checked", "background-color": "surface-1", "border-radius": "3mm", "duration": 250},
                           {"state": "pressed", "background-color": "outline", "border-radius": "2mm", "duration": 0}]},
    "m_seg": {"height": "9mm", "width": "fill", "border-radius": "2mm", "align": "center", "justify": "center",
              "background-color": "surface-3", "color": "fg",
              "while": [{"state": "checked", "background-color": "accent", "color": "on-accent", "border-radius": "4mm", "duration": 200},
                        {"state": "pressed", "background-color": "outline", "border-radius": "1mm", "duration": 0}]},
    "m_chip": {"height": "8mm", "border-radius": "2mm", "padding": "1.5mm", "gap": "1mm", "align": "center",
               "background-color": "surface-2", "border-width": 1, "border-color": "outline", "color": "fg",
               "while": [{"state": "checked", "background-color": "accent-container", "color": "on-accent-container",
                          "border-color": "accent-container", "border-radius": "4mm", "duration": 200},
                         {"state": "pressed", "background-color": "surface-3", "border-radius": "1mm", "duration": 0}]},
    "m_fab": {"background-color": "accent", "color": "on-accent", "border-radius": "4.75mm", "align": "center", "justify": "center",
              "while": [{"state": "checked", "border-radius": "3mm", "duration": 250},
                        {"state": "pressed", "background-color": "accent-container", "border-radius": "2mm", "duration": 0}]},
    "m_tonal": {"background-color": "surface-3", "border-radius": "4.5mm", "align": "center", "justify": "center",
                "while": [{"state": "pressed", "background-color": "outline", "border-radius": "2.5mm", "duration": 0}]},
}


def rise(lvl, on_, style):
    """A level standing on the box's floor, `lvl` percent high while `on_`: a polygon, so a `clip` box cuts it at its corners."""
    top = calc(f"100 - {lvl} * {on_}")
    return {"type": "polygon", "width": "100%", "height": "100%", "at": [50, 50],
            "points": [[0, 100], [0, top], [100, top], [100, 100]], "style": style}


def across(key, style):
    """A fill from the left edge to `key` percent: the value of a horizontal drag."""
    return {"type": "polygon", "width": "100%", "height": "100%", "at": [50, 50],
            "points": [[0, 0], [calc(key), 0], [calc(key), 100], [0, 100]], "style": style}


def m_level(p, name="Ceiling", ico="mdi:ceiling-light"):
    """Light, 1x2: the tile is the dimmer. A tonal level rises from the bottom, its top edge in the lamp's tone."""
    k = lambda s: f"{p}.{s}"
    return {"type": "box", "id": f"{p}_lv", "class": "m_tile", "checked": checked_on(k("on")),
            "width": "fill", "height": "fill",
            "drag": {"y": {"set": k("lvl"), "min": 1, "max": 100, "step": 1, "direction": "to-top", "travel": "24mm"},
                     "mode": "relative", "pressed": k("held")},
            "on": {"drag-end": k("lvl")},
            "style": {"clip": True, "while": [{"state": read(k("held"), eq=1), "border-radius": "5mm", "duration": 120}]},
            "children": [
                # the lamp's own tone, solid (a polygon's opacity is drawn only inside `shapes`, which is not clipped)
                rise(k("lvl"), k("on"), {"fill-color": "light"}),
                {"type": "col", "width": "100%", "height": "100%", "at": [50, 50], "padding": "2mm", "gap": "0.5mm", "align": "start",
                 "children": [
                     {"type": "row", "id": f"{p}_pw", "class": "m_icobtn", "checked": checked_on(k("on")),
                      "on": {"tap": {"set": {k("on"): calc(f"1 - {k('on')}")}, "emit": f"{p}.toggle"}},
                      "children": [icon(ico, "fg", style={"while": [{"state": "checked", "tint": "light"}]}, checked=checked_on(k("on")))]},
                     {"type": "spacer"},
                     # a tonal tag, so the reading stays legible whether the level is above or below it
                     {"type": "col", "gap": 0, "align": "start", "width": "hug", "style": {"background-color": "surface-1", "border-radius": "3mm", "padding": "1.5mm"}, "children": [
                         {"type": "row", "gap": "0.5mm", "align": "end", "hidden": off(k("on")), "children": [
                             num(k("lvl"), 0, 100, 1, "numeral", "fg"), L("%", "label", "fg")]},
                         L("Off", "title", "fg", hidden=on(k("on"))),
                         L(name, "label", "fg")]}]}]}


def m_seg_group(p, key, items, vertical=False):
    kids = []
    for i, (lab, glyph) in enumerate(items):
        content = [icon(glyph, "fg", style={"while": [{"state": "checked", "tint": "on-accent"}]}, checked=read(key, eq=i))] if glyph else []
        if lab:
            content.append({"type": "label", "text": lab, "style": {"font": "label"}})
        kids.append({"type": "row", "id": f"{p}_s{i}", "class": "m_seg", "gap": "1mm", "checked": read(key, eq=i),
                     "on": {"tap": {"set": {key: i}, "emit": f"{p}.mode"}}, "children": content})
    return {"type": "col" if vertical else "row", "width": "fill", "gap": "2mm",
            "height": "fill" if vertical else "hug", "children": kids}


def m_lighttone(p):
    """Light, 2x2: the level tile beside a tone group (Warm/Day/Cool) and colour chips that morph when picked."""
    k = lambda s: f"{p}.{s}"
    chips = []
    for i, tone in enumerate(["light", "heat", "cool"]):
        chips.append({"type": "box", "id": f"{p}_c{i}", "width": "8mm", "height": "8mm", "checked": read(k("hue"), eq=i),
                      "on": {"tap": {"set": {k("hue"): i}, "emit": f"{p}.colour"}},
                      "style": {"background-color": tone, "border-radius": "4mm", "border-color": "fg", "border-width": 0,
                                "while": [{"state": "checked", "border-radius": "2mm", "border-color": "fg", "duration": 200},
                                          {"state": "pressed", "border-radius": "1mm", "duration": 0}]}})
    return {"type": "row", "width": "fill", "height": "fill", "gap": "2mm", "children": [
        {"type": "col", "width": "45%", "height": "fill", "children": [m_level(p, "Living room", "mdi:floor-lamp")]},
        {"type": "col", "width": "fill", "height": "fill", "gap": "2mm", "class": "m_card", "children": [
            L("White", "caption", "fg"),
            m_seg_group(p + "t", k("ct"), [("Warm", None), ("Day", None), ("Cool", None)]),
            {"type": "row", "gap": "2mm", "children": chips}]}]}


def m_dial(p, compact=False):
    """Climate: a large dial whose thumb morphs from a rounded square to a circle while held; modes as a connected group."""
    k = lambda s: f"{p}.{s}"
    dial = {"type": "box", "id": f"{p}_dial", "width": "24mm", "height": "24mm",
            "drag": {"angle": {"set": k("sp"), "min": 16, "max": 28, "step": 0.5, "gesture": "circle", "min-angle": 135, "max-angle": 45},
                     "zone": {"ring": {"inner": "5mm"}}, "pressed": k("held")},
            "on": {"drag-end": k("sp")},
            "children": [
                {"type": "arc", "width": "90%", "height": "90%", "at": [50, 50], "value": {"$": k("sp"), "min": 16, "max": 28},
                 "style": {"arc-width": "2.2mm", "arc-color": "heat", "track-color": "surface-3", "from": 135, "to": 45, "arc-knob": False}},
                {"type": "box", "width": "4.6mm", "height": "4.6mm",
                 "at": {"radius": 40.4, "angle": calc(f"135 + ({k('sp')} - 16) / 12 * 270")},
                 "style": {"background-color": "fg", "border-radius": "1.6mm", "border-width": 2, "border-color": "surface-1",
                           "while": [{"state": read(k("held"), eq=1), "background-color": "heat", "border-radius": "2.3mm", "duration": 200}]}},
                {"type": "col", "at": [50, 60], "align": "center", "gap": 0, "children": [
                    {"type": "row", "gap": "0.5mm", "align": "start", "children": [
                        num(k("sp"), 16, 28, 0.5, "numeral", "fg", reserve=True), L("°", "label", "fg")]},
                    L(read(k("cur")), "caption", "fg")]}]}
    if compact:
        return {"type": "row", "width": "fill", "height": "fill", "class": "m_card", "justify": "center", "children": [dial]}
    return {"type": "row", "width": "fill", "height": "fill", "gap": "2mm", "class": "m_card", "align": "center", "children": [
        dial,
        {"type": "col", "width": "fill", "height": "fill", "gap": "1mm", "align": "start", "children": [
            L("Living room", "title", "fg"),
            L("Heating · 41 %", "caption", "fg"),
            {"type": "spacer"},
            m_seg_group(p + "m", k("mode"), [(None, "mdi:fire"), (None, "mdi:thermostat-auto"), (None, "mdi:power")])]}]}


def m_player(p, art=96):
    """Media, 2x2: type hierarchy, a FAB that is round while paused and squares off while playing, a tonal volume level."""
    k = lambda s: f"{p}.{s}"
    return {"type": "col", "width": "fill", "height": "fill", "class": "m_card", "gap": "1.5mm", "style": {"padding": "1.5mm"}, "children": [
        {"type": "row", "width": "fill", "gap": "2mm", "children": [
            {"type": "image", "src": {"data": art_rgb565(art)}, "alt": "album art", "width": art, "height": art, "radius": "3mm"},
            {"type": "col", "width": "fill", "gap": 0, "children": [
                L(read(k("title")), "title", "fg", width="fill"),
                L(read(k("artist")), "label", "fg", width="fill"),
                {"type": "spacer"},
                {"type": "box", "width": "fill", "height": "1.2mm", "style": {"background-color": "surface-3", "border-radius": "0.6mm"}, "children": [
                    {"type": "box", "height": "100%", "width": calc(f"{k('pos')} * 1%"), "at": {"x": calc(f"{k('pos')} / 2"), "y": 50},
                     "style": {"background-color": "accent", "border-radius": "0.6mm"}}]}]}]},
        {"type": "spacer"},
        {"type": "row", "width": "fill", "gap": "2mm", "align": "center", "children": [
            {"type": "row", "id": f"{p}_prev", "class": "m_tonal", "width": "9mm", "height": "9mm",
             "on": {"tap": {"emit": f"{p}.prev"}}, "children": [icon("mdi:skip-previous")]},
            {"type": "row", "id": f"{p}_play", "class": "m_fab", "width": "13mm", "height": "9.5mm", "checked": checked_on(k("playing")),
             "on": {"tap": {"set": {k("playing"): calc(f"1 - {k('playing')}")}, "emit": f"{p}.play_pause"}},
             "children": [icon({"$": k("pp")}, "on-accent")]},   # write-back: src
            {"type": "row", "id": f"{p}_next", "class": "m_tonal", "width": "9mm", "height": "9mm",
             "on": {"tap": {"emit": f"{p}.next"}}, "children": [icon("mdi:skip-next")]},
            {"type": "box", "id": f"{p}_vol", "width": "fill", "height": "9mm",
             "style": {"background-color": "surface-3", "border-radius": "3mm", "clip": True,
                       "while": [{"state": read(k("vheld"), eq=1), "border-radius": "1.5mm"}]},
             "drag": {"x": {"set": k("vol"), "min": 0, "max": 100, "step": 1}, "pressed": k("vheld")},
             "on": {"drag-end": k("vol")},
             "children": [
                 across(k("vol"), {"fill-color": "accent-container"}),
                 {"type": "row", "width": "100%", "height": "100%", "at": [50, 50], "padding": "1.5mm", "gap": "1mm", "align": "center", "children": [
                     icon("mdi:volume-medium", "on-accent-container"), {"type": "spacer"},
                     num(k("vol"), 0, 100, 1, "label", "on-accent-container", hidden=off(k("vheld")))]}]}]}]}


def slat_polys(drop, n, scale, th, style):
    """Slats as polygons, so a clipping box cuts them at its rounded corners (a box child is not cut: #1653)."""
    out = []
    for i in range(n):
        y = f"{(i + 1) / (n + 1) * scale:.4f} * {drop}"
        t = f"clamp({drop}, 0, {th})"
        out.append({"type": "polygon", "width": "100%", "height": "100%", "at": [50, 50],
                    "points": [[0, calc(y)], [100, calc(y)], [100, calc(f"{y} + {t}")], [0, calc(f"{y} + {t}")]],
                    "style": dict(style)})
    return out


def m_shade(p):
    """Cover, 1x2: the fabric comes down from the top of the tile, slats closing up as it opens; a connected up/stop/down group."""
    k = lambda s: f"{p}.{s}"
    drop = f"(100 - {k('pos')})"
    slats = slat_polys(drop, 5, 0.86, 1.2, {"fill-color": "outline"})
    btn = lambda i, glyph, verb: {"type": "row", "id": f"{p}_b{i}", "class": "m_seg", "checked": read(k("moving"), eq=i),
                                  "on": {"tap": {"set": {k("moving"): i}, "emit": f"{p}.{verb}"}},
                                  "children": [icon(glyph, "fg", style={"while": [{"state": "checked", "tint": "on-accent"}]}, checked=read(k("moving"), eq=i))]}
    return {"type": "box", "id": f"{p}_sh", "class": "m_tile", "checked": read(k("pos"), gt=0),
            "width": "fill", "height": "fill", "style": {"clip": True},
            "drag": {"y": {"set": k("pos"), "min": 0, "max": 100, "step": 1, "direction": "to-top", "travel": "24mm"},
                     "mode": "relative", "pressed": k("held")},
            "on": {"drag-end": k("pos")},
            "children": [
                {"type": "polygon", "width": "100%", "height": "100%", "at": [50, 50],
                 "points": [[0, 0], [100, 0], [100, calc(f"{drop} * 0.86")], [0, calc(f"{drop} * 0.86")]],
                 "style": {"fill-color": "accent-container"}},
                *slats,
                {"type": "col", "width": "100%", "height": "100%", "at": [50, 50], "padding": "2mm", "gap": "0.5mm", "align": "start", "children": [
                    {"type": "row", "gap": "0.5mm", "align": "end", "children": [
                        num(k("pos"), 0, 100, 1, "numeral", "on-accent-container"), L("% open", "label", "on-accent-container")]},
                    L("Bedroom blind", "label", "on-accent-container"),
                    {"type": "spacer"},
                    {"type": "row", "width": "fill", "gap": "2mm", "children": [
                        btn(1, "mdi:arrow-up", "open"), btn(0, "mdi:stop", "stop"), btn(2, "mdi:arrow-down", "close")]}]}]}


def m_chips(p, fab=True):
    """Scenes, 2x1: filter chips that turn pill-shaped and tonal when active; an icon FAB for the primary action."""
    k = lambda s: f"{p}.{s}"
    items = [("Movie", "mdi:television"), ("Dinner", "mdi:lamp"), ("Away", "mdi:home-account")]
    kids = [{"type": "row", "id": f"{p}_c{i}", "class": "m_chip", "checked": read(k("scene"), eq=i),
             "on": {"tap": {"set": {k("scene"): i}, "emit": f"{p}.scene"}},
             "children": [icon(g, "fg", style={"while": [{"state": "checked", "tint": "on-accent-container"}]}, checked=read(k("scene"), eq=i)),
                          {"type": "label", "text": t, "style": {"font": "label"}}]} for i, (t, g) in enumerate(items)]
    row = [{"type": "row", "width": "fill", "gap": "2mm", "align": "center", "wrap": True, "children": kids}]
    if fab:
        row.append({"type": "row", "id": f"{p}_fab", "class": "m_fab", "width": "10mm", "height": "10mm",
                    "on": {"tap": {"emit": f"{p}.all_off"}}, "children": [icon("mdi:power", "on-accent")]})
    return {"type": "row", "width": "fill", "height": "fill", "class": "m_card", "gap": "2mm", "align": "center", "children": row}


def m_energy(p, tall=True):
    """Energy: one large value, a small label, a tonal split bar of where it comes from."""
    k = lambda s: f"{p}.{s}"
    seg = lambda key, tone: {"type": "box", "height": "fill", "width": calc(f"{k(key)} / {k('use')} * 94%"),
                             "style": {"background-color": tone, "border-radius": "1mm"}}
    bar = {"type": "row", "width": "fill", "height": "3mm", "gap": "0.5mm", "children": [seg("pv", "light"), seg("bat", "grass"), seg("grid", "outline")]}
    legend = {"type": "row", "width": "fill", "gap": "1.5mm", "children": [
        L(read(k("pv_t")), "caption", "fg"), L(read(k("bat_t")), "caption", "fg"), L(read(k("grid_t")), "caption", "fg")]}
    big = {"type": "row", "gap": "0.5mm", "align": "end", "children": [num(k("use"), 0, 99, 0.1, "display", "fg"), L("kW", "title", "fg")]}
    if tall:
        kids = [L("Home now", "label", "fg"), big, {"type": "spacer"}, bar, legend]
    else:
        kids = [{"type": "row", "width": "fill", "align": "end", "gap": "2mm", "children": [big, L("Home now", "label", "fg")]}, bar]
    return {"type": "col", "width": "fill", "height": "fill", "class": "m_card", "gap": "1mm", "children": kids}


def m_weather(p):
    """Sensor/weather glance, 1x1: the reading large, its context small."""
    k = lambda s: f"{p}.{s}"
    return {"type": "row", "width": "fill", "height": "fill", "class": "m_card", "gap": "2mm", "align": "center", "children": [
        {"type": "row", "gap": 0, "align": "start", "children": [num(k("t"), -30, 45, 1, "display", "fg"), L("°", "title", "fg")]},
        {"type": "col", "width": "fill", "gap": 0, "align": "end", "children": [
            icon("mdi:weather-partly-cloudy", "light"),
            L(read(k("hl")), "caption", "fg", width="fill")]}]}


# ---------------------------------------------------------------- Glass (lumen)
G_CLASSES = {
    "g_big": {"font": "display", "color": "fg", "when": {"wide": {"font": "numeral"}}},
    "g_plat": {"background-color": "surface-3", "background-opacity": 62, "gradient-to": "surface-1", "gradient-direction": "to-bottom",
               "border-radius": "5mm", "border-width": 1, "border-color": "outline", "padding": "2mm"},
    # light follows state: a lit lamp's platter takes the lamp's tone into the glass
    "g_cap": {"background-color": "surface-1", "background-opacity": 70, "border-radius": "6mm", "clip": True,
              "border-width": 1, "border-color": "outline",
              "while": [{"state": "pressed", "background-opacity": 90}]},
    "g_disc": {"width": "10mm", "height": "10mm", "border-radius": "5mm", "align": "center", "justify": "center",
               "background-color": "surface-1", "background-opacity": 60,
               "while": [{"state": "checked", "background-opacity": 100, "duration": 150},
                         {"state": "pressed", "background-color": "outline", "background-opacity": 100, "duration": 0}]},
    "g_key": {"border-radius": "4.5mm", "align": "center", "justify": "center", "background-opacity": 0, "background-color": "fg",
              "while": [{"state": "pressed", "background-opacity": 25, "duration": 0}]},
}


def g_backdrop():
    """The cached wall: the theme's own gradient and three tinted glows, drawn once (`cache`)."""
    glows = [("accent", 90, 12, 15), ("accent", 80, 88, 30), ("accent-container", 100, 40, 100)]
    return {"type": "box", "id": "wall", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
            "style": {"background-color": "accent-container", "gradient-to": "bg", "gradient-direction": "to-bottom"},
            "children": [{"type": "glow", "id": f"glow{i}", "tint": t, "width": f"{s}%", "height": f"{s}%", "at": [x, y]}
                         for i, (t, s, x, y) in enumerate(glows)]}


def lit_platter(node, cond):
    """Light follows state without thinning the glass: a tone layer between the platter and its content (back to front)."""
    pad = node.get("style", {}).pop("padding", "2mm")
    node.pop("class"); node.pop("checked", None)
    node.update({"width": "100%", "height": "100%", "at": [50, 50], "padding": pad})
    nid = node.pop("id", None)
    return {"type": "box", **({"id": nid} if nid else {}), "class": "g_plat", "width": "fill", "height": "fill",
            "style": {"padding": 0}, "children": [
                {"type": "box", "width": "100%", "height": "100%", "at": [50, 50],
                 "style": {"background-color": "light", "border-radius": "5mm", "background-opacity": 0,
                           "while": [{"state": cond, "background-opacity": 28, "duration": 300}]}},
                node]}


def g_capsules(p, name="Ceiling", twin=False):
    """Light, 1x2: twin tall capsules on a platter that takes the lamp's tone: brightness (fill is the value) and white (thumb on a warm-cool ramp)."""
    k = lambda s: f"{p}.{s}"
    bright = {"type": "box", "id": f"{p}_br", "class": "g_cap", "width": "fill", "height": "fill",
              "drag": {"y": {"set": k("lvl"), "min": 0, "max": 100, "step": 1, "direction": "to-top"}, "pressed": k("held")},
              "on": {"drag-end": k("lvl")},
              "style": {"while": [{"state": read(k("held"), eq=1), "border-radius": "4mm", "duration": 150}]},
              "children": [
                  rise(k("lvl"), k("on"), {"fill-color": "light"}),
                  icon("mdi:brightness-5", "fg", at=[50, 84], style={"while": [{"state": read(k("on"), eq=1), "tint": "bg"}]}),
                  {**num(k("lvl"), 0, 100, 1, "label", "fg", at=[50, 14]),
                   "style": {"font": "label", "color": "fg", "opacity": 0, "while": [{"state": read(k("held"), eq=1), "opacity": 100}]}}]}
    white = {"type": "box", "id": f"{p}_ct", "width": "fill", "height": "fill",
             "style": {"background-color": "cool", "gradient-to": "heat", "gradient-direction": "to-bottom", "border-radius": "6mm",
                       "background-opacity": 85},
             "drag": {"y": {"set": k("ct"), "min": 0, "max": 100, "step": 1, "direction": "to-top"}, "pressed": k("cheld")},
             "on": {"drag-end": k("ct")},
             "children": [{"type": "box", "width": "70%", "height": "1.6mm", "at": {"x": 50, "y": calc(f"92 - {k('ct')} * 0.84")},
                           "style": {"background-color": "fg", "border-radius": "0.8mm", "border-width": 1, "border-color": "bg",
                                     "while": [{"state": read(k("cheld"), eq=1), "background-color": "bg", "border-color": "fg"}]}}]}
    if not twin:
        bright["style"]["width"] = "13mm"
        return lit_platter({"type": "row", "id": f"{p}_pl", "class": ["g_plat", "g_lit"], "checked": checked_on(k("on")),
                "width": "fill", "height": "fill", "gap": "2mm", "children": [
                    bright,
                    {"type": "col", "width": "fill", "height": "fill", "gap": 0, "children": [
                        {"type": "row", "id": f"{p}_hd", "class": "g_disc", "checked": checked_on(k("on")),
                         "style": {"while": [{"state": "checked", "background-color": "light", "duration": 150},
                                             {"state": "pressed", "background-color": "outline", "duration": 0}]},
                         "on": {"tap": {"set": {k("on"): calc(f"1 - {k('on')}")}, "emit": f"{p}.toggle"}},
                         "children": [icon("mdi:power", "fg", checked=checked_on(k("on")), style={"while": [{"state": "checked", "tint": "bg"}]})]},
                        {"type": "spacer"},
                        L(name, "label", "fg", width="fill"),
                        L(pick(read(k("on"), eq=1), "On", "Off"), "caption", "fg")]}]}, on(k("on")))
    return lit_platter({"type": "col", "id": f"{p}_pl", "class": ["g_plat", "g_lit"], "checked": checked_on(k("on")),
            "width": "fill", "height": "fill", "gap": "2mm", "children": [
                {"type": "row", "id": f"{p}_hd", "class": "g_key", "width": "fill", "height": "7mm", "gap": "1.5mm",
                 "style": {"justify": "start", "padding": "1mm"},
                 "on": {"tap": {"set": {k("on"): calc(f"1 - {k('on')}")}, "emit": f"{p}.toggle"}},
                 "children": [icon("mdi:power", "fg"), L(name, "label", "fg", width="fill"),
                              L(pick(read(k("on"), eq=1), "On", "Off"), "caption", "fg")]},
                {"type": "row", "width": "fill", "height": "fill", "gap": "2mm", "children": [bright, white]}]}, on(k("on")))


def g_cluster(p):
    """Round toggles clustered on one platter: lights, fan, plug, TV. Lit discs take their thing's tone."""
    k = lambda s: f"{p}.{s}"
    items = [("l", "mdi:ceiling-light", "light"), ("f", "mdi:fan", "cool"), ("s", "mdi:power-plug", "grass"),
             ("t", "mdi:television", "accent"), ("k", "mdi:lamp", "light")]
    kids = [{"type": "row", "id": f"{p}_{key}", "class": "g_disc", "checked": checked_on(k(key)),
             # two discs fewer where a short side holds less than five 10 mm discs
             **({"when": {"compact": {"hidden": True}, "round": {"hidden": True}}} if key in ("t", "k") else {}),
             "style": {"while": [{"state": "checked", "background-color": tone, "background-opacity": 100, "duration": 150},
                                 {"state": "pressed", "background-color": "outline", "background-opacity": 100, "duration": 0}]},
             "on": {"tap": {"set": {k(key): calc(f"1 - {k(key)}")}, "emit": f"{p}.{key}"}},
             "children": [icon(g, "fg", checked=checked_on(k(key)), style={"while": [{"state": "checked", "tint": "bg"}]})]}
            for key, g, tone in items]
    return {"type": "row", "width": "fill", "height": "fill", "class": "g_plat", "justify": "space-between", "align": "center",
            "wrap": True, "style": {"padding": "1.5mm"}, "children": kids}


def g_climate(p):
    """Climate, 1x2: big numerals; a drag up or down anywhere on them steps the setpoint, the glass warming while held."""
    k = lambda s: f"{p}.{s}"
    return {"type": "col", "id": f"{p}_pl", "class": "g_plat", "width": "fill", "height": "fill", "gap": "2mm",
            "style": {"while": [{"state": read(k("held"), eq=1), "background-color": "heat", "background-opacity": 35, "duration": 200}]},
            "children": [
                {"type": "row", "width": "fill", "gap": "1mm", "align": "center", "children": [
                    icon("mdi:fire", "heat"), L("Living · heating", "caption", "fg", width="fill")]},
                {"type": "box", "id": f"{p}_num", "width": "fill", "height": "fill", "min-height": "7.5mm",
                 "drag": {"y": {"set": k("sp"), "min": 16, "max": 28, "step": 0.5, "direction": "to-top", "travel": "30mm"},
                          "mode": "relative", "pressed": k("held")},
                 "on": {"drag-end": k("sp")},
                 "children": [{"type": "row", "at": [50, 50], "gap": 0, "align": "start", "children": [
                     {"type": "label", "class": "g_big", "text": read(k("sp"), step=0.5)}, L("°", "title", "fg")]}]},
                {"type": "row", "width": "fill", "align": "center", "gap": "2mm", "children": [
                    {"type": "row", "id": f"{p}_dn", "class": "g_disc", "style": {"width": "8mm", "height": "8mm"},
                     "on": {"tap": {"set": {k("sp"): calc(f"clamp({k('sp')} - 0.5, 16, 28)")}, "emit": f"{p}.sp"}},
                     "children": [icon("mdi:minus")]},
                    L(read(k("cur")), "caption", "fg", width="fill", **{"text-align": "center"}),
                    {"type": "row", "id": f"{p}_up", "class": "g_disc", "style": {"width": "8mm", "height": "8mm"},
                     "on": {"tap": {"set": {k("sp"): calc(f"clamp({k('sp')} + 0.5, 16, 28)")}, "emit": f"{p}.sp"}},
                     "children": [icon("mdi:plus")]}]}]}


def g_nowplaying(p, art=96):
    """Media, 2x2: the artwork bleeds into the glass (a 16x10 feathered ambient, scaled), bare glyph keys, a volume capsule."""
    k = lambda s: f"{p}.{s}"
    return {"type": "box", "id": f"{p}_pl", "class": "g_plat", "width": "fill", "height": "fill", "style": {"padding": 0}, "children": [
        {"type": "image", "src": {"data": AMBIENT}, "alt": "artwork glow", "fit": "fill", "width": "100%", "height": "100%", "at": [50, 50]},
        {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "style": {"background-color": "surface-1", "background-opacity": 35, "border-radius": "5mm"}},
        {"type": "col", "width": "100%", "height": "100%", "at": [50, 50], "padding": "2mm", "gap": "1.5mm", "children": [
            {"type": "row", "width": "fill", "gap": "2mm", "children": [
                {"type": "image", "src": {"data": art_rgb565(art)}, "alt": "album art", "width": art, "height": art, "radius": "2mm"},
                {"type": "col", "width": "fill", "gap": 0, "justify": "center", "children": [
                    L(read(k("title")), "title", "fg", width="fill"), L(read(k("artist")), "label", "fg", width="fill")]}]},
            {"type": "spacer"},
            {"type": "row", "width": "fill", "gap": "2mm", "align": "center", "children": [
                {"type": "row", "id": f"{p}_prev", "class": "g_key", "width": "8.5mm", "height": "8.5mm",
                 "on": {"tap": {"emit": f"{p}.prev"}}, "children": [icon("mdi:skip-previous")]},
                {"type": "row", "id": f"{p}_play", "class": "g_key", "width": "8.5mm", "height": "8.5mm",
                 "on": {"tap": {"emit": f"{p}.play_pause"}}, "children": [icon({"$": k("pp")})]},   # write-back: src
                {"type": "row", "id": f"{p}_next", "class": "g_key", "width": "8.5mm", "height": "8.5mm",
                 "on": {"tap": {"emit": f"{p}.next"}}, "children": [icon("mdi:skip-next")]},
                {"type": "box", "id": f"{p}_vol", "class": "g_cap", "width": "fill", "height": "7mm",
                 "style": {"border-radius": "3.5mm", "while": [{"state": read(k("vheld"), eq=1), "background-opacity": 95}]},
                 "drag": {"x": {"set": k("vol"), "min": 0, "max": 100, "step": 1}, "pressed": k("vheld")},
                 "on": {"drag-end": k("vol")},
                 "children": [
                     across(k("vol"), {"fill-color": "fg"}),
                     icon("mdi:volume-medium", "fg", at=[12, 50], style={"while": [{"state": calc(f"{k('vol')} > 20"), "tint": "bg"}]})]}]}]}]}


def g_shade(p):
    """Cover, 1x2: a tall capsule whose fabric hangs from the top, the value read beside it, round up/down keys."""
    k = lambda s: f"{p}.{s}"
    cap = {"type": "box", "id": f"{p}_cap", "class": "g_cap", "width": "10.5mm", "height": "fill",
           "drag": {"y": {"set": k("pos"), "min": 0, "max": 100, "step": 1, "direction": "to-top"}, "pressed": k("held")},
           "on": {"drag-end": k("pos")},
           "style": {"while": [{"state": read(k("held"), eq=1), "border-radius": "4mm"}]},
           "children": [{"type": "polygon", "width": "100%", "height": "100%", "at": [50, 50],
                         "points": [[0, 0], [100, 0], [100, calc(f"100 - {k('pos')}")], [0, calc(f"100 - {k('pos')}")]],
                         "style": {"fill-color": "shade"}},
                        *slat_polys(f"(100 - {k('pos')})", 4, 1, 1, {"fill-color": "bg", "opacity": 40})]}
    return {"type": "row", "class": "g_plat", "width": "fill", "height": "fill", "gap": "2mm", "children": [
        cap,
        {"type": "col", "width": "fill", "height": "fill", "gap": 0, "children": [
            L("Bedroom", "label", "fg", width="fill"), L("open", "caption", "fg"),
            {"type": "row", "gap": 0, "align": "end", "children": [num(k("pos"), 0, 100, 1, "numeral", "fg"), L("%", "label", "fg")]},
            {"type": "spacer"},
            {"type": "row", "gap": "2mm", "children": [
                {"type": "row", "id": f"{p}_up", "class": "g_disc", "style": {"width": "7mm", "height": "7mm"},
                 "on": {"tap": {"set": {k("pos"): 100}, "emit": f"{p}.open"}}, "children": [icon("mdi:arrow-up")]},
                {"type": "row", "id": f"{p}_dn", "class": "g_disc", "style": {"width": "7mm", "height": "7mm"},
                 "on": {"tap": {"set": {k("pos"): 0}, "emit": f"{p}.close"}}, "children": [icon("mdi:arrow-down")]}]}]}]}


def g_scenes(p):
    """Scenes, 2x1: one platter, the active scene tints the whole glass with its tone."""
    k = lambda s: f"{p}.{s}"
    items = [("Movie", "mdi:television"), ("Dinner", "mdi:lamp"), ("Night", "mdi:weather-night")]
    kids = [{"type": "col", "id": f"{p}_s{i}", "class": "g_key", "width": "fill", "height": "fill", "gap": 0,
             "checked": read(k("scene"), eq=i),
             "style": {"border-radius": "3.5mm", "while": [{"state": "checked", "background-opacity": 100, "background-color": "fg", "color": "bg", "duration": 200},
                                                           {"state": "pressed", "background-color": "outline", "background-opacity": 100, "duration": 0}]},
             "on": {"tap": {"set": {k("scene"): i}, "emit": f"{p}.scene"}},
             "children": [icon(g, "fg", checked=read(k("scene"), eq=i), style={"while": [{"state": "checked", "tint": "bg"}]}),
                          {"type": "label", "text": t, "checked": read(k("scene"), eq=i),
                           "style": {"font": "caption", "color": "fg", "while": [{"state": "checked", "color": "bg"}]}}]}
            for i, (t, g) in enumerate(items)]
    return lit_platter({"type": "row", "class": ["g_plat", "g_lit"], "checked": read(k("scene"), ge=0),
            "width": "fill", "height": "fill", "gap": "2mm", "style": {"padding": "1.5mm"}, "children": kids}, read(k("scene"), ge=0))


def g_energy(p):
    """Energy, 2x1: big numerals and three rings (sun, battery, grid), the Batteries-widget idiom."""
    k = lambda s: f"{p}.{s}"
    ring = lambda key, tone, g: {"type": "arc", "width": "9.5mm", "height": "9.5mm", "value": {"$": k(key), "min": 0, "max": 100},
                                 "style": {"arc-width": "1.2mm", "arc-color": tone, "track-color": "surface-1", "from": 270, "to": 270, "arc-knob": False},
                                 "children": [icon(g, tone)]}
    return {"type": "row", "class": "g_plat", "width": "fill", "height": "fill", "gap": "2mm", "align": "center", "children": [
        {"type": "col", "width": "fill", "gap": 0, "align": "start", "children": [
            {"type": "row", "gap": "0.5mm", "align": "end", "children": [num(k("use"), 0, 99, 0.1, "display", "fg"), L("kW", "title", "fg")]},
            L("Home now", "caption", "fg")]},
        ring("pv_p", "light", "mdi:solar-power"), ring("bat_p", "grass", "mdi:home-battery"), ring("grid_p", "cool", "mdi:transmission-tower")]}


def g_stack(p):
    """Sensor/weather, 1x2: a smart stack. Weather and the clock are cards one swipe apart; the next card peeks below."""
    k = lambda s: f"{p}.{s}"
    page_w = {"type": "col", "width": "fill", "height": "100%", "gap": 0, "padding": "2mm", "children": [
        {"type": "row", "width": "fill", "align": "center", "children": [L("Garden", "label", "fg", width="fill"), icon("mdi:weather-partly-cloudy", "light")]},
        {"type": "row", "gap": 0, "align": "start", "children": [num(k("t"), -30, 45, 1, "display", "fg"), L("°", "title", "fg")]},
        {"type": "spacer"},
        L(read(k("hl")), "caption", "fg")]}
    page_c = {"type": "col", "width": "fill", "height": "100%", "gap": 0, "padding": "2mm", "children": [
        L("Tuesday 6", "label", "fg"), L(read(k("time")), "display", "fg"), {"type": "spacer"}, L("Bins out 19:00", "caption", "fg")]}
    return {"type": "col", "id": f"{p}_st", "class": "g_plat", "width": "fill", "height": "fill",
            "scroll": "y", "scroll-snap": "child", "gap": 0, "style": {"padding": 0}, "children": [page_w, page_c]}


# ---------------------------------------------------------------- states
def st_level(p, on_, lvl, held=0): return {f"{p}.on": on_, f"{p}.lvl": lvl, f"{p}.held": held}
def st_tone(p, on_, lvl, ct, hue, held=0): return {**st_level(p, on_, lvl, held), f"{p}.ct": ct, f"{p}.hue": hue}
def st_dial(p, sp, mode, held=0): return {f"{p}.sp": sp, f"{p}.mode": mode, f"{p}.held": held, f"{p}.cur": "Now 20.3°"}
def st_player(p, playing, vheld=0): return {f"{p}.title": "Night Drive", f"{p}.artist": "Chromatics", f"{p}.pos": 38, f"{p}.vol": 45,
                                   f"{p}.vheld": vheld, f"{p}.playing": playing, f"{p}.pp": "mdi:pause" if playing else "mdi:play"}
def st_shade(p, pos, moving=-1, held=0): return {f"{p}.pos": pos, f"{p}.held": held, f"{p}.moving": moving}
def st_scene(p, s): return {f"{p}.scene": s}
def st_energy(p): return {f"{p}.use": 2.4, f"{p}.pv": 1.4, f"{p}.bat": 0.6, f"{p}.grid": 0.4, f"{p}.pv_t": "Sun 1.4", f"{p}.bat_t": "Bat 0.6",
                          f"{p}.grid_t": "Grid 0.4", f"{p}.pv_p": 58, f"{p}.bat_p": 72, f"{p}.grid_p": 17}
def st_weather(p): return {f"{p}.t": 17, f"{p}.hl": "H 19° L 11°", f"{p}.time": "09:41"}
def st_caps(p, on_, lvl, ct, held=0, cheld=0): return {f"{p}.on": on_, f"{p}.lvl": lvl, f"{p}.held": held, f"{p}.ct": ct, f"{p}.cheld": cheld}
def st_cluster(p, l=1, f=0, s=1, t=0, k_=0): return {f"{p}.l": l, f"{p}.f": f, f"{p}.s": s, f"{p}.t": t, f"{p}.k": k_}
def st_gclim(p, sp, held=0): return {f"{p}.sp": sp, f"{p}.held": held, f"{p}.cur": "20.3°"}


# ---------------------------------------------------------------- concept documents
# (suffix, title, idea, cell, build, [(caption, prefix, state)]): each column one instance under its own key prefix
MAT = [
    ("material-light-level", "Light: the tile is the dimmer", "A light-toned level rises from the bottom; drag anywhere, tap the icon to switch; corners soften when on.",
     (1, 2), m_level, [("Off", "lva", st_level("lva", 0, 60)), ("On 72 %", "lvb", st_level("lvb", 1, 72)),
                       ("Held at 35 %", "lvc", st_level("lvc", 1, 35, held=1))]),
    ("material-light-tone", "Light: level + white + colour", "The level tile beside a connected Warm/Day/Cool group and colour chips that square off when picked.",
     (2, 2), m_lighttone, [("On, Day, yellow", "lta", st_tone("lta", 1, 64, 1, 0)), ("Held, Cool, blue", "ltb", st_tone("ltb", 1, 30, 2, 2, held=1))]),
    ("material-climate-dial", "Climate: a large dial", "The thumb is a rounded square at rest and a heat-coloured circle while held; modes as a connected group.",
     (2, 2), m_dial, [("Heat 21.5", "dla", st_dial("dla", 21.5, 0)), ("Held at 23.5", "dlb", st_dial("dlb", 23.5, 0, held=1))]),
    ("material-media", "Media: expressive player", "Title large, artist small; the play FAB is round while paused and squares off while playing; tonal volume level.",
     (2, 2), m_player, [("Playing", "pla", st_player("pla", 1)), ("Paused", "plb", st_player("plb", 0)),
                        ("Volume held", "plc", st_player("plc", 1, vheld=1))]),
    ("material-cover", "Cover: the fabric is the value", "The blind hangs from the top of the tile, slats closing up as it opens; drag anywhere; up/stop/down group.",
     (1, 2), m_shade, [("40 % open", "sha", st_shade("sha", 40)), ("Open", "shb", st_shade("shb", 100)),
                       ("Closing", "shc", st_shade("shc", 40, moving=2)), ("Held at 20 %", "shd", st_shade("shd", 20, held=1))]),
    ("material-scenes", "Scenes: chips + FAB", "Filter chips go pill-shaped and tonal when active; the primary action is an icon FAB.",
     (2, 1), m_chips, [("Dinner active", "cha", st_scene("cha", 1)), ("None active", "chb", st_scene("chb", -1))]),
    ("material-energy", "Energy: one big number", "Home use large, a tonal split bar of sun, battery and grid underneath.",
     (1, 2), m_energy, [("Now", "ena", st_energy("ena"))]),
    ("material-weather", "Weather glance", "The reading large, its context small.", (1, 1), m_weather, [("Now", "wxa", st_weather("wxa"))]),
]
GLA = [
    ("glass-light-capsule", "Light: a tall capsule", "The fill is the value; the platter takes the lamp's tone when on; the disc switches.",
     (1, 2), g_capsules, [("Off", "cpa", st_caps("cpa", 0, 60, 40)), ("On 70 %", "cpb", st_caps("cpb", 1, 70, 40)),
                          ("Held at 30 %", "cpc", st_caps("cpc", 1, 30, 40, held=1))]),
    ("glass-light-twin", "Light: twin capsules (7-inch 1x2)", "Brightness and a warm-to-cool white capsule side by side under the name.",
     (35.5, 57.2), lambda p: g_capsules(p, twin=True),
     [("Off", "twa", st_caps("twa", 0, 60, 40)), ("On 70 %", "twb", st_caps("twb", 1, 70, 40)), ("White held", "twc", st_caps("twc", 1, 70, 40, cheld=1))]),
    ("glass-cluster", "Toggles: one platter, round discs", "Lights, fan, plug, TV, lamp; a lit disc takes its thing's tone.",
     (2, 1), g_cluster, [("Mixed", "cla", st_cluster("cla")), ("All on", "clb", st_cluster("clb", 1, 1, 1, 1, 1))]),
    ("glass-climate", "Climate: big numerals", "Display-size setpoint; drag up or down on the numerals, the glass warms while held; -/+ discs.",
     (1, 2), g_climate, [("21.5", "nma", st_gclim("nma", 21.5)), ("Held at 22.5", "nmb", st_gclim("nmb", 22.5, held=1))]),
    ("glass-nowplaying", "Media: Now Playing platter", "The artwork bleeds into the glass from a 64x26 feathered ambient; bare glyph keys; volume capsule.",
     (2, 2), g_nowplaying, [("Playing", "npa", st_player("npa", 1)), ("Volume held", "npb", st_player("npb", 1, vheld=1))]),
    ("glass-cover", "Cover: hanging capsule", "A tall capsule whose fabric hangs from the top; value beside; round up/down.",
     (1, 2), g_shade, [("40 % open", "hca", st_shade("hca", 40)), ("Held at 70 %", "hcb", st_shade("hcb", 70, held=1))]),
    ("glass-scenes", "Scenes: the platter lights", "The active scene is a solid key, and the glass takes the light tone.",
     (2, 1), g_scenes, [("Dinner", "sca", st_scene("sca", 1)), ("Night", "scb", st_scene("scb", 2))]),
    ("glass-energy", "Energy: numerals + rings", "Big numerals, three rings: sun, battery, grid share.", (2, 1), g_energy, [("Now", "rga", st_energy("rga"))]),
    ("glass-stack", "Weather: smart stack", "Weather and clock cards one vertical swipe apart; the scrollbar marks the stack.",
     (1, 2), g_stack, [("Weather card", "sta", st_weather("sta"))]),
]


def shell(look, body, ident):
    """A document of one look: Glass puts the cached glow wall behind everything (back to front)."""
    classes = dict(M_CLASSES if look == "material" else G_CLASSES)
    root = {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0},
            "children": [g_backdrop(), body] if look == "glass" else [body]}
    doc = {"lumilang": 1, "id": ident, "classes": classes, "root": root}
    if look == "glass":
        doc["components"] = COMPONENTS
    return tidy(doc)


def specimen(look, suffix, title, idea, cell, build, inst):
    w, h = cells(*cell)
    ncol = 4 if cell[0] in (1, 35.5) else 2
    cols = [{"type": "col", "gap": "1mm", "children": [
        L(cap, "caption", "fg"), {"type": "col", "width": mm(w), "height": mm(h), "children": [build(p)]}]}
        for cap, p, _ in inst]
    body = {"type": "col", "width": "100%", "height": "100%", "at": [50, 50], "padding": "3mm", "gap": "2mm", "children": [
        L(title, "title", "fg"), L(idea, "caption", "fg", width="fill", **{"max-lines": 2}),
        *[{"type": "row", "gap": "4mm", "children": cols[i:i + ncol]} for i in range(0, len(cols), ncol)]]}
    return shell(look, body, "hac_" + suffix.replace("-", "_"))


# ---------------------------------------------------------------- composed home pages
def band(rows, kids):
    return {"type": "row", "width": "fill", "height": "fill", "gap": "2mm", "style": {"grow": rows}, "children": kids}


def cell(n, cols):
    return {"type": "col", "width": "fill", "height": "fill", "style": {"grow": cols}, "children": [n]}


HOMES = {
    "material-home-480": [band(2, [cell(m_level("ml"), 1), cell(m_dial("md", compact=True), 1)]), band(1, [cell(m_chips("ms"), 1)])],
    "material-home-800": [band(2, [cell(m_player("mp", 128), 2), cell(m_level("ml"), 1),
                                   {"type": "col", "width": "fill", "height": "fill", "gap": "2mm", "style": {"grow": 1},
                                    "children": [m_dial("md", compact=True), m_weather("mw")]}]),
                          band(1, [cell(m_chips("ms"), 2), cell(m_energy("me"), 1), cell(m_shade("mc"), 1)])],
    "glass-home-480": [band(2, [cell(g_capsules("gl"), 1), cell(g_climate("gc"), 1)]), band(1, [cell(g_cluster("gk"), 1)])],
    "glass-home-800": [band(2, [cell(g_nowplaying("gp", 128), 2), cell(g_capsules("gl", twin=True), 1), cell(g_stack("gs"), 1)]),
                       band(1, [cell(g_cluster("gk"), 2), cell(g_climate("gc"), 1), cell(g_shade("gv"), 1)])],
}


def home(name):
    look = name.split("-")[0]
    body = {"type": "col", "width": "100%", "height": "100%", "at": [50, 50], "padding": "2.5mm", "gap": "2mm", "children": HOMES[name]}
    return shell(look, body, "ha_concepts" if name == "material-home-480" else "hac_" + name.replace("-", "_"))


STATE = {**st_level("ml", 1, 72), **st_dial("md", 21.5, 0), **st_scene("ms", 1), **st_player("mp", 1), **st_energy("me"),
         **st_weather("mw"), **st_shade("mc", 40),
         **st_caps("gl", 1, 70, 40), **st_gclim("gc", 21.5), **st_cluster("gk"), **st_player("gp", 1), **st_weather("gs"),
         **st_shade("gv", 40)}
for *_, inst in MAT + GLA:
    for _, _, st in inst:
        STATE.update(st)


def theme_message(direction, mode):
    """What a server sends first: the direction's seed, the mode and every colour, as derived on the panel's lattice."""
    tok, meta = theme.derive(direction, "", mode)
    return {"seed": meta["seed"], "mode": mode, "colors": {k: theme.hexs(tok[k]) for k in theme.DATA["tokens"]}}


if __name__ == "__main__":
    DOCS = {s: (lambda s=s: home(s)) for s in HOMES if s != "material-home-480"}
    DOCS.update({spec[0]: (lambda look=look, spec=spec: specimen(look, *spec))
                 for look, specs in (("material", MAT), ("glass", GLA)) for spec in specs})
    THEMES = {f"ha_concepts-{d}-{m}.theme.json": theme_message(d, m) for d in ("enamel", "lumen") for m in ("dark", "light")}
    sys.exit(_common.main(__file__, lambda: home("material-home-480"), STATE, docs=DOCS, extra=THEMES))
