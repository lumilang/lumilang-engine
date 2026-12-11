#!/usr/bin/env python3
"""Generate sonos_mixer.lumi.json - a speaker mixer: a strip per speaker, one selected for detail.

`strip` is written out once per slot (s1..s12); `n`, the speaker count, hides
the slots past it, so how many speakers there are is state. A strip has a
floor width, so how many fit side by side is the board's width over it, and
the rest scroll behind the scrollbar, snapping to a strip. A strip is its
speaker's name, a volume fader and reading, a key showing its colour and
number that selects it, and a small play/pause. The selected speaker's
treble and a larger play/pause sit in the detail row, on screen however far
the bank is scrolled.

Keys are a slot's (`s3.vol.v`, `s3.play`, `s3.ok`, `s3.name`); the server maps
slot k to the k-th speaker it published. Touches report `s<k>.vol.v.set`
(0..100), `s<k>.play.set` (the play state asked for), `sel` (the slot picked)
and, for the selected speaker, `treble.set` (-10..10) and `splay.set`; `sok`
is the selected speaker's `ok`, and off it the detail row takes no finger.
Written out rather than an `each`: a drag in a list, and an instance as a
list's template, are refused (SPEC section 6).
"""
from pathlib import Path
import sys

EXAMPLES = Path(__file__).absolute().parents[1]
sys.path.insert(0, str(EXAMPLES))
from _common import main  # noqa: E402
import _values as fv  # noqa: E402

# The node and pool budget's share for strips: 12 strips of 11 nodes beside the detail row.
SLOTS = 12
# A 7 mm fader grab, 2 mm apart from the 7 mm keys beside it (TOUCH.md 3), and the padding.
STRIP_MIN = "19mm"
# Channel colours are marks, never text colours: the number names the channel on mono and e-paper.
TINTS = ("accent", "ok", "warn", "danger", "cool", "shade", "water", "grass")
PLAY, PAUSE = "\uf04b", "\uf04c"   # the icon face's play and pause

CLASSES = {
    "panel": {"background-color": "surface-1", "border-radius": "1.5mm", "padding": "1mm"},
    "key": {"background-color": "surface-2", "border-radius": "1mm", "color": "fg",
            "while": [{"state": "pressed", "background-color": "surface-3"},
                      {"state": "checked", "background-color": "accent-container", "color": "on-accent-container"},
                      {"state": "disabled", "color": "muted", "background-opacity": 40}]},
    "glyph": {"font": "icon"},
    "cap": {"background-color": "surface-3", "gradient-to": "surface-1", "gradient-direction": "to-bottom",
            "border-width": 1, "border-color": "outline", "border-radius": "1mm",
            "while": [{"state": "dragging", "border-color": "accent"}, {"state": "disabled", "opacity": 40}]},
    "slot": {"background-color": "bg", "border-width": 1, "border-color": "outline", "border-radius": "0.6mm"},
    **{f"c{index}": {"border-color": tint} for index, tint in enumerate(TINTS)},
}


def tint(k):
    """Speaker k's colour class (from 1), cycling."""
    return f"c{(k - 1) % len(TINTS)}"


def sel_tint():
    """The selected speaker's colour class: one condition per colour."""
    cond = tint(len(TINTS))
    for k in reversed(range(1, len(TINTS))):
        cond = fv.pick(fv.calc(f"sel % {len(TINTS)} == {k}"), tint(k), cond)
    return cond


def key(id_, size, label, tap, cls="key", **kw):
    """A composed key: a row holding one label, which takes the row's colour."""
    return {"type": "row", "id": id_, "class": cls, "width": size, "height": size, "justify": "center",
            "align": "center", "on": {"tap": tap}, **kw, "children": [label]}


def play_key(k, size):
    """Play/pause: checked while `k` plays; a tap reports the other state as `<k>.set`."""
    glyph = {"type": "label", "class": "glyph", "text": fv.pick(fv.read(k, eq=1), PAUSE, PLAY)}
    return key(k, size, glyph, f"{k}.set", checked={"$": k})


def fader():
    """A vertical cap on a slot, 0..100; `off` greys it and takes the finger away."""
    kids = [
        {"type": "box", "id": "slot", "class": "slot", "width": "1.2mm", "height": "100%", "at": [50, 50]},
        {"type": "box", "id": "cap", "class": "cap", "width": "7mm", "height": "4mm", "disabled": fv.calc("off"),
         "at": {"x": 50, "y": {"expr": "100 - v", "ease": {}}}},
    ]
    root = {"_doc": "The padding is half the cap's height, so the cap's centre reaches both ends of the slot.",
            "type": "box", "width": "fill", "height": "fill", "padding": "2mm", "disabled": fv.calc("off"),
            "drag": {"y": {"set": "v", "min": 0, "max": 100, "step": 1, "direction": "to-top"}},
            "on": {"drag-end": "v.set"}, "children": kids}
    return {"params": {"off": 0}, "root": root}


def strip():
    """One speaker: its name over its volume fader, and beside the fader its select key and play/pause."""
    off = fv.read("ok", eq=0)
    pick = key("pick", "7mm", {"type": "label", "text": {"param": "num"}}, {"set": {"/sel": fv.calc("k")}, "emit": "/sel"},
               cls=["key", {"param": "tint"}], checked=fv.calc("/sel == k"),
               style={"border-width": "0.5mm",
                      "while": [{"state": "checked", "background-color": "accent", "color": "on-accent"}]})
    side = {"type": "col", "height": "fill", "gap": "2mm", "justify": "end", "when": {"round": {"justify": "center"}},
            "children": [{**pick, "when": {"round": {"hidden": True}}}, {**play_key("play", "7mm"), "disabled": off}]}
    return {"params": {"k": None, "num": None, "tint": None}, "root": {
        "type": "col", "class": "panel", "height": "fill", "gap": "0.5mm", "when": {"round": {"padding": "0.5mm"}},
        "checked": fv.calc("/sel == k"), "disabled": off,
        "style": {"border-width": 1, "border-color": "surface-1",
                  "while": [{"state": "checked", "border-color": "accent"},
                            {"state": "disabled", "background-opacity": 40}]},
        "children": [
            {"type": "label", "width": "fill", "text": fv.read("name"), "style": {"font": "label", "text-align": "center"}},
            {"type": "row", "width": "fill", "height": "fill", "gap": "2mm",
             "children": [{"type": "fader", "id": "vol", "off": fv.calc("ok == 0")}, side]}]}}


def treble(off):
    """The selected speaker's treble, -10..10 across a centre mark."""
    cap = {"type": "box", "id": "tcap", "class": "cap", "width": "4mm", "height": "6mm", "disabled": off,
           "at": {"x": {"expr": "(treble + 10) * 5", "ease": {}}, "y": 50}}
    track = {"type": "box", "id": "track", "class": "slot", "width": "100%", "height": "1.2mm", "at": [50, 50]}
    centre = {"type": "line", "id": "mid", "width": "100%", "height": "100%", "at": [50, 50],
              "style": {"stroke-color": "muted", "stroke-width": 1}, "points": [[50, 15], [50, 85]]}
    return {"type": "box", "id": "treble", "width": "fill", "height": "7mm", "padding": "2mm", "disabled": off,
            "drag": {"x": {"set": "treble", "min": -10, "max": 10, "step": 1}},
            "on": {"drag-end": "treble.set"}, "children": [track, centre, cap]}


def detail():
    """The selected speaker: its colour and number, name, treble and a larger play/pause."""
    off = fv.read("sok", eq=0)
    badge = {"type": "row", "class": sel_tint(), "width": "7mm", "height": "7mm", "justify": "center",
             "align": "center", "style": {"border-width": "0.5mm", "border-radius": "1mm"},
             "children": [{"type": "label", "text": {"$": "sel", "min": 1, "max": SLOTS, "step": 1}}]}
    return {"type": "row", "class": "panel", "width": "fill", "gap": "1.5mm", "align": "center", "children": [
        badge,
        {"type": "label", "text": fv.read("sname"), "width": "22%", "style": {"font": "body"},
         "when": {"compact": {"hidden": True}}},
        {"type": "label", "text": "TREBLE", "style": {"font": "caption", "color": "muted"},
         "when": {"compact": {"hidden": True}}},
        treble(off),
        {"type": "label", "text": {"$": "treble", "min": -10, "max": 10, "step": 1}, "style": {"font": "label"}},
        {**play_key("splay", "9mm"), "disabled": off, "when": {"compact": {"width": "7mm", "height": "7mm"}}}],
        # a round panel has room for one strip and its play key: no selection, so no detail
        "when": {"compact": {"padding": "0.5mm"}, "round": {"hidden": True}}}


def build_doc():
    strips = [{"type": "strip", "id": f"s{slot}", "k": slot, "num": str(slot), "tint": tint(slot), "width": "fill",
               "min-width": STRIP_MIN, "hidden": fv.calc(f"n < {slot}"),
               "when": {"round": {"width": "100%", "min-width": 0}}} for slot in range(1, SLOTS + 1)]
    bank = {"type": "row", "id": "bank", "width": "fill", "height": "fill", "gap": "1.5mm",
            "scroll": "x", "scroll-snap": "child", "children": strips}
    root = {"type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
            "children": [bank, detail()],
            "when": {"compact": {"padding": "1mm", "gap": "1mm"}, "round": {"padding": "3mm"}}}
    return dict(lumilang=1, id="sonos_mixer", classes=CLASSES,
                components={"fader": fader(), "strip": strip()}, root=root)


ROOMS = ("Kitchen", "Living Room", "Bedroom", "Office", "Bathroom", "Patio",
         "Dining Room", "Garage", "Hallway", "Kids Room", "Study", "Porch")


def state(n, sel=2):
    """`n` speakers: every third paused, the fifth unavailable, speaker `sel` selected; empty slots declared."""
    s = {"n": n, "sel": sel, "sname": ROOMS[sel - 1], "sok": int(sel != 5), "treble": 3, "splay": 1}
    for k in range(1, SLOTS + 1):
        on = k <= n
        s.update({f"s{k}.name": ROOMS[k - 1] if on else "", f"s{k}.vol.v": (8 + 17 * k) % 90 + 5 if on else 0,
                  f"s{k}.play": int(on and k % 3 != 0), f"s{k}.ok": int(on and k != 5)})
    return s


if __name__ == "__main__":
    raise SystemExit(main(__file__, build_doc, state(6),
                          extra={"sonos_mixer.3.state.json": state(3), "sonos_mixer.12.state.json": state(12, sel=5)}))
