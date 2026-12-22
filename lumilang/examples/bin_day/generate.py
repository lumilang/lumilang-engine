#!/usr/bin/env python3
"""Generate bin_day.lumi.json and bin_day-de.lumi.json: which bins go out tonight, on 7.5-inch 1-bit e-paper by the door.

The upper part is a street: the evening before a collection it is night, and the bins to put out stand at the kerb under
a lamp; on the morning they are still there by daylight; on any other day the next ones wait by the fence. On the left
what goes out, as large as it fits, and the weekday. Below, the week from today as seven tiles with each day's bins.
The drawings and words are paths in bin_day.parts.json (parts.py draws them once); this file sets them out and binds
them to the state. `Done` is the one control: it reports `waste.done`, and the server answers with `done`.
All dates and collections are made up.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main, tidy  # noqa: E402

HERE = Path(__file__).absolute().parent
PARTS = json.loads((HERE / "bin_day.parts.json").read_text())
TILE_X, TILE_W, TILE_GAP, TILE_TOP, TILE_H = 16, 104, 6, 328, 146

TEXT = {
    "en": dict(done="Done", holiday="holiday"),
    "de": dict(done="Erledigt", holiday="Feiertag"),
}
DONE_W, DONE_H = 100, 50      # 20.5 x 10.2 mm at 124 dpi, inside the black panel's top right, 20 px from its edge
DONE_AT = (420 - 20 - DONE_W / 2, 50)


def label(text, x, y, look, hidden=None, width=380, align="start"):
    """a label whose left (or right) edge is x px and whose middle is y px; look is a class name or a style"""
    cx = x + width / 2 if align == "start" else x - width / 2
    node = {"type": "label", "text": text, "width": width, "text-align": align, "at": [round(cx / 8, 2), round(y / 4.8, 2)]}
    node.update({"class": look} if isinstance(look, str) else {"style": look})
    if hidden:
        node["hidden"] = hidden
    return node


def build(lang):
    t = TEXT[lang]
    parts = PARTS[lang]
    step = (TILE_W + TILE_GAP) / 8
    tile_text = {"type": "repeat", "count": 7, "binding": {"d": {"$": "dates"}, "h": {"$": "hol"}}, "children": [
        # under the weekday, from the same left edge: a numeral is 16 px a digit
        {"type": "label", "style": {"font": "numeral", "color": "fg"}, "text": "{d}", "hidden": "{i == 0}",
         "at": [f"{{({TILE_X + 10} + (d >= 10 ? 16 : 8)) / 8 + i * {round(step, 4)}}}", round((TILE_TOP + 56) / 4.8, 2)]},
        # today's date sits in its black tab, beside the word
        {"type": "label", "style": {"font": "title", "color": "bg"}, "text": "{d}", "hidden": "{i != 0}",
         "at": [round((TILE_X + TILE_W - 18) / 8, 2), round((TILE_TOP + 17) / 4.8, 2)]},
        {"type": "label", "class": "small", "text": t["holiday"], "hidden": "{!h}",
         "at": [f"{{{round((TILE_X + TILE_W / 2) / 8, 2)} + i * {round(step, 4)}}}", round((TILE_TOP + TILE_H - 18) / 4.8, 2)]}]}
    group = lambda children, binding=None: {"type": "shapes", "width": 800, "height": 480, "at": [50, 50],
                                             **({"binding": binding} if binding else {}), "children": children}
    night = "{!night}"
    under = [
        {"type": "box", "width": 800, "height": 318, "at": [50, 33.13], "hidden": night, "style": {"background-color": "fg"}},
        # the sky in engraved lines: white on black at night, sparse black by day
        {"type": "box", "width": 380, "height": 150, "at": [76.25, 15.63], "hidden": night, "style": {"background-color": "fg",
         "fill-pattern": "lines", "fill-color": "bg", "fill-pitch": 4, "fill-level": 22, "fill-angle": 0}},
        {"type": "box", "width": 380, "height": 90, "at": [76.25, 9.38], "hidden": "{night}", "style": {"background-color": "bg",
         "fill-pattern": "lines", "fill-color": "fg", "fill-pitch": 6, "fill-level": 17, "fill-angle": 0}},
        # the lamp's light: a soft stipple on two inks
        {"type": "box", "width": 400, "height": 300, "at": [80.0, 56.25], "hidden": night, "style": {"background-color": "bg", "fill-glow": 100}},
    ]
    over = [
        label("{date}", 34, 274, {"font": "title", "color": "bg"}, night, 360), label("{date}", 34, 274, {"font": "title", "color": "fg"}, "{night}", 360),
        label("{stamp} · {battery} %", 34, 16, "small_light", night), label("{stamp} · {battery} %", 34, 16, "small", "{night}"),
        {"type": "button", "id": "done", "text": t["done"], "width": DONE_W, "height": DONE_H, "at": [round(DONE_AT[0] / 8, 2), round(DONE_AT[1] / 4.8, 2)],
         "hidden": "{!night || done}", "on": {"tap": {"emit": "waste.done"}},
         # square: a rounded corner leaves grey pixels on a 1-bit panel
         "style": {"background-color": "fg", "color": "bg", "font": "title", "border-color": "bg", "border-width": 3, "border-radius": 0}},
    ]
    classes = {
        "ink": {"fill-color": "fg"}, "paper": {"fill-color": "bg"},
        **{f"l{w}": {"stroke-color": "fg", "stroke-width": w} for w in (1, 2, 3)},
        **{f"w{w}": {"stroke-color": "bg", "stroke-width": w} for w in (1, 2, 3)},
        "small": {"font": "label", "color": "fg"}, "small_light": {"font": "label", "color": "bg"},
    }
    root = {"type": "box", "width": "100%", "height": "100%", "style": {"background-color": "bg"}, "children": [
        *under,
        group(PARTS["street"]["children"], PARTS["street"]["binding"]),
        group(parts["words"]),
        group(parts["week"] + [tile_text]),
        *over]}
    return tidy({"lumilang": 1, "id": "bin_day" if lang == "en" else "bin_day_de", "classes": classes, "root": root})


def state(lang, step):
    """evening before a collection, its morning, an ordinary day, two bins, and after Done; arrays run from today"""
    en = lang == "en"
    base = dict(night=0, done=0, due=0, late=0, out=0, out2=0, nxt=0, nxt2=0, battery=78, hol=[0] * 7)
    if step in ("evening", "done"):
        s = dict(base, night=1, done=int(step == "done"), out=2, wd=4, day0=3, dates=[6, 7, 8, 9, 10, 11, 12],
                 a=[0, 2, 0, 0, 0, 0, 4], b=[0, 0, 0, 0, 0, 0, 5], hol=[1, 0, 0, 0, 0, 0, 0],
                 date="7 May" if en else "7. Mai", late=1,
                 stamp="As of 6 May, 16:00" if en else "Stand 6. Mai, 16:00")
    elif step == "morning":
        s = dict(base, due=1, out=2, wd=4, day0=4, dates=[7, 8, 9, 10, 11, 12, 13],
                 a=[2, 0, 0, 0, 0, 4, 0], b=[0, 0, 0, 0, 0, 5, 0],
                 date="7 May, this morning" if en else "7. Mai, heute früh", stamp="As of 7 May, 05:00" if en else "Stand 7. Mai, 05:00")
    elif step == "day":
        s = dict(base, nxt=4, nxt2=5, wd=2, day0=5, dates=[8, 9, 10, 11, 12, 13, 14], battery=77,
                 a=[0, 0, 0, 0, 4, 0, 3], b=[0, 0, 0, 0, 5, 0, 0],
                 date="12 May, in 4 days" if en else "12. Mai, in 4 Tagen", stamp="As of 8 May, 09:00" if en else "Stand 8. Mai, 09:00")
    else:   # two bins the evening before Wednesday
        s = dict(base, night=1, out=4, out2=5, wd=2, day0=1, dates=[11, 12, 13, 14, 15, 16, 17], battery=76,
                 a=[0, 4, 0, 3, 0, 0, 0], b=[0, 5, 0, 0, 0, 0, 0],
                 date="12 May" if en else "12. Mai", stamp="As of 11 May, 16:00" if en else "Stand 11. Mai, 16:00")
    return s


STEPS = ["evening", "morning", "day", "two", "done"]
EXTRA = {}
for _lang in TEXT:
    for _step in STEPS:
        if _lang == "en" and _step == "evening":
            continue
        EXTRA[f"bin_day{'' if _lang == 'en' else '-de'}-{_step}.state.json"] = state(_lang, _step)

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: build("en"), state("en", "evening"), extra=EXTRA, docs={"de": lambda: build("de")}))
