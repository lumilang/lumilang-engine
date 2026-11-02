#!/usr/bin/env python3
"""Generate press_track.lumi.json and press_track-release.lumi.json - four ways a finger held on the glass writes panel-local state
from the moment it lands until it lifts (UI-91): a day's history scrubbed, the reading and its hour
in the card's header while the finger is down; a slider whose value rides in a bubble while held;
a hue strip that answers where the finger lands; and a key held to peek at tomorrow.
Everything a finger writes shows through `while` looks (opacity), patched in place, never `hidden`.
The second page releases on its own: a joystick and a fader spring back, a slide confirms past a threshold, a dial flings.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

HOURS = 24
# A day's humidity, the hour's average, the last hour still filling.
HUMID = [62, 63, 63, 64, 65, 66, 66, 64, 60, 56, 52, 49, 47, 46, 45, 46, 48, 51, 54, 56, 58, 59, 60, 61]
LO, HI = 40, 70
HUES = ["danger", "heat", "warn", "light", "grass", "water", "accent"]
STACKED = ("compact", "portrait")
HALF = HOURS // 2   # a repeat holds at most 16: the day in two runs of 12


def shown_while(cond):
    """Drawn only while `cond` holds: a look, so a finger's key repaints in place."""
    return {"opacity": 0, "while": [{**cond, "opacity": 100, "duration": 0}]}   # instant: a fade under a moving finger redraws for 30 frames


def gone_while(cond):
    return {"while": [{**cond, "opacity": 0, "duration": 0}]}


def card(cid, *children, **kw):
    return {"type": "col", "id": cid, "class": "card", "width": "fill", "height": "fill", "gap": "1mm",
            "children": list(children), **kw}


def caption(text, **kw):
    return {"type": "label", "class": "cap", "text": text, **kw}


def history():
    bar_h = f"((v - {LO}) * 90 / {HI - LO} + 4)"
    graph = {
        "type": "box", "id": "graph", "width": "fill", "height": "fill", "padding": 0,
        # absolute from touch-down; the hour goes back and nothing is sent when the finger lifts
        "drag": {"x": {"set": "hr", "min": 0, "max": HOURS - 1, "step": 1},
                 "start": "press", "pressed": "scrub", "release": "restore"},
        "children": [
            {"type": "shapes", "width": "fill", "height": "fill", "children": [
                {"type": "repeat", "count": HALF, "binding": {"v": {"$": f"humid_{h}"}}, "children": [
                    # the bars read no finger key, so a scrub never re-evaluates the group; the column below lights the hour
                    {"type": "box", "class": "bar",
                     "width": "3%", "height": {"expr": f"{bar_h} * 1%"},
                     "at": {"x": {"expr": f"(i + {h * HALF + 0.5}) * {100 / HOURS:.4f}"}, "y": {"expr": f"100 - {bar_h} / 2"}}}]}
                for h in (0, 1)]},
            # the hour under the finger: a column lit behind its bar, drawn only while it is down
            {"type": "box", "width": "4%", "height": "fill",
             "at": {"x": {"expr": f"(round(hr) + 0.5) * {100 / HOURS:.4f}"}, "y": 50},
             "style": {"background-color": "accent", "border-radius": "0.5mm",
                       **shown_while({"$": "scrub", "eq": 1}), "while": [{"$": "scrub", "eq": 1, "opacity": 35, "duration": 0}]}},
            # the cursor: at the finger's hour, drawn only while it is down
            {"type": "box", "width": "0.6mm", "height": "fill",
             "at": {"x": {"expr": f"(round(hr) + 0.5) * {100 / HOURS:.4f}"}, "y": 50},
             "style": {"background-color": "fg", **shown_while({"$": "scrub", "eq": 1})}},
        ]}
    # the header: the name and the reading now; while the finger is down, that hour's reading and time
    # one label an hour, not a repeat: a look may not read `i`, and a class picked by state rebuilds outside `shapes`
    readouts = [{"type": "label", "class": "big", "width": "fill", "at": {"x": 50, "y": 50}, "text": {"$": f"rd{k}"},
                 "style": shown_while({"expr": f"round(hr) == {k}"})} for k in range(HOURS)]
    head = {"type": "box", "width": "fill", "height": "9mm", "padding": 0, "children": [
        {"type": "row", "width": "fill", "height": "fill", "align": "center", "gap": "2mm",
         "style": gone_while({"$": "scrub", "eq": 1}), "children": [
             {"type": "label", "class": "big", "text": "Humidity", "width": "fill"},
             {"type": "label", "class": "big", "text": {"$": "now_txt"}}]},
        *readouts]}
    axis = {"type": "row", "width": "fill", "justify": "space-between", "children": [
        caption(t) for t in ("00", "06", "12", "18", "now")]}
    return card("hist", head, graph, axis)


def bubble_slider():
    return card("vol",
                {"type": "row", "width": "fill", "children": [
                    {"type": "label", "class": "cap", "text": "Volume", "width": "fill"},
                    {"type": "label", "class": "cap", "text": {"$": "vol", "min": 0, "max": 100, "step": 1}}]},
                {"type": "box", "id": "vol_track", "width": "fill", "height": "fill", "padding": "2.5mm",
                 "drag": {"x": {"set": "vol", "min": 0, "max": 100, "step": 1}, "start": "press", "pressed": "vol_dn"},
                 "on": {"drag-end": "volume.set"},
                 "children": [
                     {"type": "box", "width": "fill", "height": "1.5mm", "at": {"x": 50, "y": 82},
                      "style": {"background-color": "surface-3", "border-radius": "0.75mm"}},
                     {"type": "box", "height": "1.5mm", "width": {"expr": "vol * 1%"}, "at": {"x": {"expr": "vol / 2"}, "y": 82},
                      "style": {"background-color": "accent", "border-radius": "0.75mm"}},
                     {"type": "box", "width": "4mm", "height": "4mm", "at": {"x": {"expr": "vol"}, "y": 82},
                      "style": {"background-color": "fg", "border-radius": "2mm",
                                "while": [{"state": "dragging", "background-color": "accent"}]}},
                     # the bubble rides above the thumb while the finger is down
                     {"type": "box", "width": "8mm", "height": "4.5mm", "at": {"x": {"expr": "vol"}, "y": 12},
                      "style": {"background-color": "accent-container", "border-radius": "1.5mm",
                                **shown_while({"$": "vol_dn", "eq": 1})},
                      "children": [{"type": "label", "width": "fill", "text-align": "center",
                                    "style": {"font": "label", "color": "on-accent-container"},
                                    "text": {"$": "vol", "min": 0, "max": 100, "step": 1}}]}]})


def hue_strip():
    n = len(HUES)
    segments = [{"type": "box", "width": "fill", "height": "fill", "style": {"background-color": token}} for token in HUES]
    swatch = {"border-radius": "2mm", "border-width": 1, "border-color": "outline", "while": [{"expr": f"round(hue) == {index}", "background-color": token} for index, token in enumerate(HUES)]}
    return card("hue",
                {"type": "row", "width": "fill", "align": "center", "gap": "2mm", "children": [
                    {"type": "label", "class": "cap", "text": "Colour", "width": "fill"},
                    {"type": "box", "width": "4mm", "height": "4mm", "style": swatch}]},
                {"type": "box", "id": "hue_strip", "width": "fill", "height": "fill", "min-height": "7mm", "padding": 0,
                 # a colour answers where the finger lands; the release sends it
                 "drag": {"x": {"set": "hue", "min": 0, "max": n - 1, "step": 1}, "start": "press"},
                 "on": {"drag-end": "lamp.hue"},
                 "children": [
                     {"type": "row", "width": "fill", "height": "fill", "gap": 0, "children": segments},
                     {"type": "box", "width": "4mm", "height": "fill",
                      "style": {"border-width": 2, "border-color": "fg", "border-radius": "1mm", "background-opacity": 0},
                      "at": {"x": {"expr": f"(round(hue) + 0.5) * {100 / n:.4f}"}, "y": 50}}]})


def peek():
    return card("peek",
                {"type": "box", "id": "peek_key", "width": "fill", "height": "fill", "padding": 0,
                 # `pressed` alone: shown while held, the page still scrolls under it
                 "drag": {"pressed": "peek"},
                 "children": [
                     {"type": "col", "width": "fill", "height": "fill", "justify": "center", "gap": "1mm",
                      "style": gone_while({"$": "peek", "eq": 1}), "children": [
                          {"type": "label", "class": "big", "text": "Tomorrow"},
                          caption("Hold to peek")]},
                     {"type": "col", "width": "fill", "height": "fill", "justify": "center", "gap": "1mm",
                      "style": shown_while({"$": "peek", "eq": 1}), "children": [
                          {"type": "label", "class": "big", "text": {"$": "tmrw"}},
                          caption({"$": "tmrw_sky"})]}]})


def joystick():
    knob = {"x": {"expr": "50 + jx"}, "y": {"expr": "50 + jy"}}   # 1:1: the knob stays under the finger
    return card("joy",
                {"type": "row", "width": "fill", "children": [
                    caption("Camera", width="fill"),
                    caption({"$": "jx", "min": -50, "max": 50, "step": 1}), caption(" / "),
                    caption({"$": "jy", "min": -50, "max": 50, "step": 1})]},
                # square, so the knob's travel is a circle's
                {"type": "box", "id": "stick", "width": "15mm", "height": "15mm", "padding": 0,
                 # both parts spring to the centre when the finger lifts; nothing is sent
                 "drag": {"x": {"set": "jx", "min": -50, "max": 50, "step": 1, "rest": 0, "ease": {"duration": 250}},
                          "y": {"set": "jy", "min": -50, "max": 50, "step": 1, "rest": 0, "ease": {"duration": 250}},
                          "start": "press", "release": "spring"},
                 "children": [
                     {"type": "box", "width": "fill", "height": "fill",
                      "style": {"background-color": "surface-3", "border-radius": "7.5mm"}},
                     {"type": "box", "width": "6mm", "height": "6mm", "at": knob,
                      "style": {"background-color": "fg", "border-radius": "3mm",
                                "while": [{"state": "dragging", "background-color": "accent"}]}}]},
                align="center", justify="space-between")


def spring_fader():
    return card("nudge",
                {"type": "row", "width": "fill", "children": [
                    caption("Nudge", width="fill"), caption({"$": "nudge", "min": -100, "max": 100, "step": 1})]},
                {"type": "box", "id": "nudge_track", "width": "fill", "height": "fill", "padding": "2.5mm",
                 # a momentary fader: it springs back to zero, the panel's own
                 "drag": {"x": {"set": "nudge", "min": -100, "max": 100, "step": 1, "rest": 0}, "release": "spring"},
                 "children": [
                     {"type": "box", "width": "fill", "height": "1.5mm", "at": {"x": 50, "y": 50},
                      "style": {"background-color": "surface-3", "border-radius": "0.75mm"}},
                     {"type": "box", "height": "1.5mm", "width": {"expr": "abs(nudge) * 0.5%"},
                      "at": {"x": {"expr": "50 + nudge / 4"}, "y": 50}, "style": {"background-color": "accent"}},
                     {"type": "box", "width": "0.6mm", "height": "4mm", "at": {"x": 50, "y": 50}, "style": {"background-color": "muted"}},
                     {"type": "box", "width": "4mm", "height": "4mm", "at": {"x": {"expr": "50 + nudge / 2"}, "y": 50},
                      "style": {"background-color": "fg", "border-radius": "2mm",
                                "while": [{"state": "dragging", "background-color": "accent"}]}}]})


def slide_confirm():
    word = {"$": "unlocked", "eq": 1, "then": "Unlocked", "else": "Slide to unlock"}
    return card("door",
                {"type": "label", "text": word, "style": {"font": "title"}},
                {"type": "box", "id": "door_slide", "width": "fill", "height": "fill", "min-height": "8mm", "max-height": "12mm", "padding": "4mm",
                 "style": {"background-color": "surface-2", "border-radius": "4mm",
                           "while": [{"$": "armed", "eq": 1, "background-color": "accent-container"}]},
                 # past 90 the door's verb goes once, with the new state; the thumb springs home either way
                 # relative: the thumb moves by the slide, so a tap at the track's end confirms nothing
                 "drag": {"x": {"set": "door_x", "min": 0, "max": 100, "rest": 0, "threshold": 90},
                          "mode": "relative", "past": "armed", "release": "spring"},
                 "on": {"threshold": {"set": {"unlocked": {"expr": "1 - unlocked"}}, "emit": "door.lock"}},
                 "children": [
                     {"type": "box", "width": "7mm", "height": "7mm", "at": {"x": {"expr": "door_x"}, "y": 50},
                      "style": {"background-color": "fg", "border-radius": "3.5mm",
                                "while": [{"$": "armed", "eq": 1, "background-color": "accent"}]}}]})


def fling_dial():
    dot = {"x": {"expr": "50 + 36 * sin(dial)"}, "y": {"expr": "50 - 36 * cos(dial)"}}
    return card("tune",
                {"type": "row", "width": "fill", "children": [
                    caption("Station", width="fill"), caption({"$": "dial", "min": 0, "max": 360, "step": 30})]},
                {"type": "box", "id": "dial_knob", "width": "15mm", "height": "15mm", "padding": 0,
                 # flung, the dial runs on with the finger's speed and lands on a station; a touch stops it
                 "drag": {"angle": {"set": "dial", "min": 0, "max": 360, "step": 30, "cyclic": True},
                          "mode": "relative", "release": "fling"},
                 "on": {"drag-end": "radio.tune"},
                 "children": [
                     {"type": "box", "width": "fill", "height": "fill",
                      "style": {"background-color": "surface-2", "border-radius": "7.5mm", "border-width": 2, "border-color": "outline"}},
                     {"type": "box", "width": "3mm", "height": "3mm", "at": dot,
                      "style": {"background-color": "accent", "border-radius": "1.5mm"}}]},
                align="center", justify="space-between")


def build_release():
    doc = build_doc()
    doc["id"] = "press_track_release"
    doc["classes"] = {k: doc["classes"][k] for k in ("card", "cap")}
    doc["root"]["children"] = [
        {"type": "row", "width": "fill", "height": "fill", "gap": "2mm",
         "when": {k: {"type": "col", "height": "hug"} for k in STACKED},
         "children": [{**c, "when": {k: {"height": "26mm"} for k in STACKED}} for c in pair]}
        for pair in ((joystick(), spring_fader()), (slide_confirm(), fling_dial()))]
    return doc


def build_doc():
    classes = {
        "card": {"background-color": "surface-1", "border-radius": "2mm", "padding": "2mm"},
        "cap": {"font": "caption", "color": "fg"},
        "big": {"font": "title"},
        "bar": {"background-color": "surface-3", "border-radius": "0.5mm"},
    }
    return {
        "lumilang": 1,
        "id": "press_track",
        "classes": classes,
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "2mm", "gap": "2mm",
            # a small or upright panel scrolls one card under another
            "when": {"compact": {"scroll": "y"}, "portrait": {"scroll": "y"}},
            "children": [
                {**history(), "height": "fill", "grow": 3, "when": {**{k: {"height": "30mm", "grow": 0} for k in STACKED}}},
                {"type": "row", "width": "fill", "height": "fill", "grow": 2, "gap": "2mm",
                 "when": {k: {"type": "col", "height": "hug", "grow": 0} for k in STACKED},
                 "children": [{**c, "when": {k: {"height": "21mm"} for k in STACKED}} for c in (bubble_slider(), hue_strip(), peek())]},
            ],
        },
    }


STATE = {
    **{f"humid_{h}": HUMID[h * HALF:(h + 1) * HALF] for h in (0, 1)},
    **{f"rd{k}": f"{k:02d}:00 · {v} %" for k, v in enumerate(HUMID)},
    "now_txt": f"{HUMID[-1]} %",
    "hr": -1, "scrub": 0,
    "vol": 40, "vol_dn": 0,
    "hue": 6,
    "peek": 0, "tmrw": "14° / 6°", "tmrw_sky": "Rain, 60 %",
}

# The second page's keys ride in the one state, so either page reads it.
STATE |= {"jx": 0, "jy": 0, "nudge": 0, "door_x": 0, "armed": 0, "unlocked": 0, "dial": 90}
# Fingers down: the scrub at 14:00, the slider held, a colour picked, the peek open; the stick pushed up-right,
# the fader nudged, the slide past its threshold.
HELD = {**STATE, "hr": 14, "scrub": 1, "vol": 65, "vol_dn": 1, "hue": 2, "peek": 1,
        "jx": 35, "jy": -25, "nudge": 60, "door_x": 93, "armed": 1, "unlocked": 1, "dial": 210}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, docs={"release": build_release},
                  extra={"press_track-held.state.json": HELD}))
