#!/usr/bin/env python3
"""Generate press_track.lumi.json and press_track-release.lumi.json - four ways a finger held on the glass writes panel-local state
from the moment it lands until it lifts (UI-91): a day's history scrubbed, the reading and its hour
in the card's header while the finger is down; a slider whose value rides in a bubble while held;
a hue strip that answers where the finger lands; and a key held to peek at tomorrow.
Everything a finger writes shows through `while` looks (opacity), patched in place, never `hidden`.
The second page releases on its own: a joystick and a fader spring back, a slide confirms past a threshold, a dial flings.
The third, press_track-flight, is a cockpit: the attitude indicator is a stick that springs to level, a pad restores.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402
from _instrument import ATTITUDE_CLASSES, attitude_children, inline_single_use  # noqa: E402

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
             "style": {"background_color": "accent", "border_radius": "0.5mm",
                       **shown_while({"$": "scrub", "eq": 1}), "while": [{"$": "scrub", "eq": 1, "opacity": 35, "duration": 0}]}},
            # the cursor: at the finger's hour, drawn only while it is down
            {"type": "box", "width": "0.6mm", "height": "fill",
             "at": {"x": {"expr": f"(round(hr) + 0.5) * {100 / HOURS:.4f}"}, "y": 50},
             "style": {"background_color": "fg", **shown_while({"$": "scrub", "eq": 1})}},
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
    axis = {"type": "row", "width": "fill", "justify": "space_between", "children": [
        caption(t) for t in ("00", "06", "12", "18", "now")]}
    return card("hist", head, graph, axis)


def bubble_slider():
    return card("vol",
                {"type": "row", "width": "fill", "children": [
                    {"type": "label", "class": "cap", "text": "Volume", "width": "fill"},
                    {"type": "label", "class": "cap", "text": {"$": "vol", "min": 0, "max": 100, "step": 1}}]},
                {"type": "box", "id": "vol_track", "width": "fill", "height": "fill", "padding": "2.5mm",
                 "drag": {"x": {"set": "vol", "min": 0, "max": 100, "step": 1}, "start": "press", "pressed": "vol_dn"},
                 "on": {"drag_end": "volume.set"},
                 "children": [
                     {"type": "box", "width": "fill", "height": "1.5mm", "at": {"x": 50, "y": 82},
                      "style": {"background_color": "surface_3", "border_radius": "0.75mm"}},
                     {"type": "box", "height": "1.5mm", "width": {"expr": "vol * 1%"}, "at": {"x": {"expr": "vol / 2"}, "y": 82},
                      "style": {"background_color": "accent", "border_radius": "0.75mm"}},
                     {"type": "box", "width": "4mm", "height": "4mm", "at": {"x": {"expr": "vol"}, "y": 82},
                      "style": {"background_color": "fg", "border_radius": "2mm",
                                "while": [{"state": "dragging", "background_color": "accent"}]}},
                     # the bubble rides above the thumb while the finger is down
                     {"type": "box", "width": "8mm", "height": "4.5mm", "at": {"x": {"expr": "vol"}, "y": 12},
                      "style": {"background_color": "accent_container", "border_radius": "1.5mm",
                                **shown_while({"$": "vol_dn", "eq": 1})},
                      "children": [{"type": "label", "width": "fill", "text_align": "center",
                                    "style": {"font": "label", "color": "on_accent_container"},
                                    "text": {"$": "vol", "min": 0, "max": 100, "step": 1}}]}]})


def hue_strip():
    n = len(HUES)
    segs = [{"type": "box", "width": "fill", "height": "fill", "style": {"background_color": t}} for t in HUES]
    swatch = {"border_radius": "2mm", "border_width": 1, "border_color": "outline", "while": [{"expr": f"round(hue) == {k}", "background_color": t} for k, t in enumerate(HUES)]}
    return card("hue",
                {"type": "row", "width": "fill", "align": "center", "gap": "2mm", "children": [
                    {"type": "label", "class": "cap", "text": "Colour", "width": "fill"},
                    {"type": "box", "width": "4mm", "height": "4mm", "style": swatch}]},
                {"type": "box", "id": "hue_strip", "width": "fill", "height": "fill", "min_height": "7mm", "padding": 0,
                 # a colour answers where the finger lands; the release sends it
                 "drag": {"x": {"set": "hue", "min": 0, "max": n - 1, "step": 1}, "start": "press"},
                 "on": {"drag_end": "lamp.hue"},
                 "children": [
                     {"type": "row", "width": "fill", "height": "fill", "gap": 0, "children": segs},
                     {"type": "box", "width": "4mm", "height": "fill",
                      "style": {"border_width": 2, "border_color": "fg", "border_radius": "1mm", "background_opacity": 0},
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
                      "style": {"background_color": "surface_3", "border_radius": "7.5mm"}},
                     {"type": "box", "width": "6mm", "height": "6mm", "at": knob,
                      "style": {"background_color": "fg", "border_radius": "3mm",
                                "while": [{"state": "dragging", "background_color": "accent"}]}}]},
                align="center", justify="space_between")


def spring_fader():
    return card("nudge",
                {"type": "row", "width": "fill", "children": [
                    caption("Nudge", width="fill"), caption({"$": "nudge", "min": -100, "max": 100, "step": 1})]},
                {"type": "box", "id": "nudge_track", "width": "fill", "height": "fill", "padding": "2.5mm",
                 # a momentary fader: it springs back to zero, the panel's own
                 "drag": {"x": {"set": "nudge", "min": -100, "max": 100, "step": 1, "rest": 0}, "release": "spring"},
                 "children": [
                     {"type": "box", "width": "fill", "height": "1.5mm", "at": {"x": 50, "y": 50},
                      "style": {"background_color": "surface_3", "border_radius": "0.75mm"}},
                     {"type": "box", "height": "1.5mm", "width": {"expr": "abs(nudge) * 0.5%"},
                      "at": {"x": {"expr": "50 + nudge / 4"}, "y": 50}, "style": {"background_color": "accent"}},
                     {"type": "box", "width": "0.6mm", "height": "4mm", "at": {"x": 50, "y": 50}, "style": {"background_color": "muted"}},
                     {"type": "box", "width": "4mm", "height": "4mm", "at": {"x": {"expr": "50 + nudge / 2"}, "y": 50},
                      "style": {"background_color": "fg", "border_radius": "2mm",
                                "while": [{"state": "dragging", "background_color": "accent"}]}}]})


def slide_confirm():
    word = {"$": "unlocked", "eq": 1, "then": "Unlocked", "else": "Slide to unlock"}
    return card("door",
                {"type": "label", "text": word, "style": {"font": "title"}},
                {"type": "box", "id": "door_slide", "width": "fill", "height": "fill", "min_height": "8mm", "max_height": "12mm", "padding": "4mm",
                 "style": {"background_color": "surface_2", "border_radius": "4mm",
                           "while": [{"$": "armed", "eq": 1, "background_color": "accent_container"}]},
                 # past 90 the door's verb goes once, with the new state; the thumb springs home either way
                 # relative: the thumb moves by the slide, so a tap at the track's end confirms nothing
                 "drag": {"x": {"set": "door_x", "min": 0, "max": 100, "rest": 0, "threshold": 90},
                          "mode": "relative", "past": "armed", "release": "spring"},
                 "on": {"threshold": {"set": {"unlocked": {"expr": "1 - unlocked"}}, "emit": "door.lock"}},
                 "children": [
                     {"type": "box", "width": "7mm", "height": "7mm", "at": {"x": {"expr": "door_x"}, "y": 50},
                      "style": {"background_color": "fg", "border_radius": "3.5mm",
                                "while": [{"$": "armed", "eq": 1, "background_color": "accent"}]}}]})


def fling_dial():
    dot = {"x": {"expr": "50 + 36 * sin(dial)"}, "y": {"expr": "50 - 36 * cos(dial)"}}
    return card("tune",
                {"type": "row", "width": "fill", "children": [
                    caption("Station", width="fill"), caption({"$": "dial", "min": 0, "max": 360, "step": 30})]},
                {"type": "box", "id": "dial_knob", "width": "15mm", "height": "15mm", "padding": 0,
                 # flung, the dial runs on with the finger's speed and lands on a station; a touch stops it
                 "drag": {"angle": {"set": "dial", "min": 0, "max": 360, "step": 30, "cyclic": True},
                          "mode": "relative", "release": "fling"},
                 "on": {"drag_end": "radio.tune"},
                 "children": [
                     {"type": "box", "width": "fill", "height": "fill",
                      "style": {"background_color": "surface_2", "border_radius": "7.5mm", "border_width": 2, "border_color": "outline"}},
                     {"type": "box", "width": "3mm", "height": "3mm", "at": dot,
                      "style": {"background_color": "accent", "border_radius": "1.5mm"}}]},
                align="center", justify="space_between")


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
        "card": {"background_color": "surface_1", "border_radius": "2mm", "padding": "2mm"},
        "cap": {"font": "caption", "color": "fg"},
        "big": {"font": "title"},
        "bar": {"background_color": "surface_3", "border_radius": "0.5mm"},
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



# ---- press_track-flight: a cockpit page flown by the finger (UI-91)
R = 45            # the attitude dial's radius, in units of the box's shorter side
P = 1.5           # pitch: units per degree, so the dial shows +-30 degrees
ROLL, PITCH = 45, 20       # the stick's travel: bank and pitch at full deflection
SPRING = {"duration": 700}
HDG_W, HDG_SPAN = 36, 60   # the heading tape: mm wide, degrees across, so the bug moves with the finger
K_SPD, K_ALT, K_HDG = 50 / 30, 50 / 300, 100 / HDG_SPAN    # percent of a tape per kt, ft, degree
MAGENTA = "#e04ad8"


def attitude_dial():
    # no `ease` on the binding: the finger moves it, the drag's spring animates, a restore jumps
    return {"type": "shapes", "width": "fill", "height": "fill",
            "binding": {"pitch": {"$": "pitch"}, "roll": {"$": "roll"}},
            # no `hidden` on a rung: a finger writes `pitch`, so the corner masks cover a rung past the dial
            "children": attitude_children(R, P, hide_far_rungs=False)}


def fcap(text, **kw):
    return {"type": "label", "class": "fcap", "text": text, **kw}


def stick():
    """The attitude indicator is the stick: absolute from touch-down, x banks, y pitches, springs to level."""
    num = {"min": -99, "max": 99, "step": 1}
    return {"type": "box", "id": "stick", "width": "fill", "height": "fill", "padding": 0,
            "drag": {"x": {"set": "roll", "min": -ROLL, "max": ROLL, "rest": 0, "ease": SPRING},
                     "y": {"set": "pitch", "min": -PITCH, "max": PITCH, "rest": 0, "ease": SPRING},
                     "start": "press", "pressed": "stick_dn", "release": "spring"},
            "children": [
                attitude_dial(),
                {"type": "col", "at": [9, 14], "gap": 0, "when": {"round": {"hidden": True}}, "children": [
                    fcap("Stick", style={"while": [{"$": "stick_dn", "eq": 1, "color": "accent", "duration": 0}]}),
                    fcap("springs")]},
                {"type": "col", "at": [91, 14], "gap": 0, "align": "end", "when": {"round": {"hidden": True}}, "children": [
                    {"type": "row", "gap": "1mm", "children": [fcap("P"), {"type": "label", "class": "fnum", "text": {"$": "pitch", **num}}]},
                    {"type": "row", "gap": "1mm", "children": [fcap("R"), {"type": "label", "class": "fnum", "text": {"$": "roll", **num}}]}]}]}


def tape(tid, key, k, step, labels, side, trend):
    """A vertical tape centred on `key`: ticks every `step`, a label repeat from the state's arrays,
    a trend bar the stick's pitch drives, and the reading boxed at the centre."""
    tick_x, label_x = (88, 40) if side == "right" else (12, 60)
    base = f"floor({key} / {step}) * {step} - {7 * step}"
    ticks = {"type": "repeat", "count": 15, "children": [
        {"type": "box", "class": {"expr": f"(tb + i * {step}) % {2 * step} == 0", "then": "tick_major", "else": "tick"},
         "at": {"x": tick_x, "y": {"expr": f"50 - (tb + i * {step} - {key}) * {k:.4f}"}}}]}
    bar = {"type": "box", "class": "trend", "height": {"expr": "abs(pitch) * 1.5 * 1%"},
           "at": {"x": tick_x, "y": {"expr": f"50 + pitch * {0.75 * trend}"}}}
    marks = {"type": "repeat", "count": len(STATE_FLIGHT[f"{labels}_d"]),
             "binding": {"t": {"$": f"{labels}_t"}, "d": {"$": f"{labels}_d"}}, "children": [
                 {"type": "label", "class": "fcap", "text": {"$": "t"},
                  "at": {"x": label_x, "y": {"expr": f"50 - (d - {key}) * {k:.4f}"}}}]}
    reading = {"type": "box", "class": "readout", "width": "fill", "height": "5mm", "at": [50, 50], "children": [
        {"type": "label", "class": "fnum", "width": "fill", "text_align": "center",
         "text": {"$": key, "min": 0, "max": 99999, "step": 1}}]}
    return {"type": "box", "id": tid, "class": "tape", "height": "fill", "padding": 0,
            "when": {"round": {"hidden": True}},
            "children": [{"type": "shapes", "width": "fill", "height": "fill",
                          "binding": {"tb": {"expr": base}}, "children": [ticks, bar]}, marks, reading]}


def heading():
    """A heading tape; a drag along it moves the magenta bug, relative, the finger's own distance, kept."""
    off = "((hdg_bug - hdg + 540) % 360 - 180)"
    ticks = {"type": "repeat", "count": 15, "children": [
        {"type": "box", "class": {"expr": "(hb + i * 5) % 10 == 0", "then": "htick_major", "else": "htick"},
         "at": {"x": {"expr": f"50 + (hb + i * 5 - hdg) * {K_HDG:.4f}"}, "y": 0}}]}
    bug = {"type": "box", "class": "bug", "at": {"x": {"expr": f"clamp(50 + {off} * {K_HDG:.4f}, 3, 97)"}, "y": 10}}
    lubber = {"type": "polygon", "class": "lubber", "width": "3mm", "height": "2mm", "at": [50, 9],
              "points": [[0, 0], [100, 0], [50, 100]]}
    marks = {"type": "repeat", "count": len(STATE_FLIGHT["hdg_d"]),
             "binding": {"t": {"$": "hdg_t"}, "d": {"$": "hdg_d"}}, "children": [
                 {"type": "label", "class": "fcap", "text": {"$": "t"},
                  "at": {"x": {"expr": f"50 + (d - hdg) * {K_HDG:.4f}"}, "y": 70}}]}
    return {"type": "box", "id": "hdg_tape", "class": "tape", "width": f"{HDG_W}mm", "height": "fill", "padding": 0,
            "drag": {"x": {"set": "hdg_bug", "min": 0, "max": 360, "cyclic": True,
                           "travel": f"{HDG_W * 360 // HDG_SPAN}mm"}, "mode": "relative"},
            "children": [{"type": "shapes", "width": "fill", "height": "fill",
                          "binding": {"hb": {"expr": "floor(hdg / 5) * 5 - 35"}}, "children": [ticks, bug, lubber]},
                         marks]}


def snap_pad():
    """A second stick on the same keys that lets go with `restore`: the dial jumps back instead of sweeping."""
    dot = {"x": {"expr": f"50 + roll * {40 / ROLL:.4f}"}, "y": {"expr": f"50 + pitch * {40 / PITCH:.4f}"}}
    return {"type": "box", "id": "snap", "width": "14mm", "height": "fill", "padding": 0,
            "style": {"background_color": "surface_2", "border_radius": "2mm",
                      "while": [{"$": "snap_dn", "eq": 1, "background_color": "accent_container", "duration": 0}]},
            "drag": {"x": {"set": "roll", "min": -ROLL, "max": ROLL, "travel": "20mm"},
                     "y": {"set": "pitch", "min": -PITCH, "max": PITCH, "travel": "20mm"},
                     "mode": "relative", "start": "press", "pressed": "snap_dn", "release": "restore"},
            "children": [
                {"type": "shapes", "width": "fill", "height": "fill", "children": [
                    {"type": "box", "class": "cross", "width": "70%", "height": 1},
                    {"type": "box", "class": "cross", "width": 1, "height": "70%"},
                    {"type": "box", "class": "dot", "width": "1.6mm", "height": "1.6mm", "at": dot}]},
                fcap("Snap", at=[50, 18])]}


def build_flight():
    readouts = {"type": "col", "gap": 0, "justify": "center", "height": "fill", "when": {"round": {"hidden": True}},
                "children": [
                    {"type": "row", "gap": "1mm", "children": [fcap("HDG"), {"type": "label", "class": "fnum",
                                                                             "text": {"$": "hdg", "min": 0, "max": 360, "step": 1}}]},
                    {"type": "row", "gap": "1mm", "children": [fcap("BUG", style={"color": MAGENTA}), {"type": "label", "class": "fnum",
                                                                             "text": {"$": "hdg_bug", "min": 0, "max": 360, "step": 1}}]}]}
    doc = {
        "lumilang": 1,
        "id": "press_track_flight",
        "classes": {
            **ATTITUDE_CLASSES,
            "fcap": {"font": "caption", "color": "muted"},
            "fnum": {"font": "label", "color": "fg"},
            "tape": {"background_color": "surface_1", "border_radius": "1mm"},
            "tick": {"background_color": "muted", "width": "1.2mm", "height": 1},
            "tick_major": {"background_color": "fg", "width": "2mm", "height": 1},
            "trend": {"background_color": MAGENTA, "width": "0.8mm"},
            "readout": {"background_color": "bg", "border_width": 1, "border_color": "fg", "border_radius": "0.5mm", "padding": 0},
            "htick": {"background_color": "muted", "width": 1, "height": "1.2mm"},
            "htick_major": {"background_color": "fg", "width": 1, "height": "2.2mm"},
            "bug": {"background_color": MAGENTA, "width": "2.4mm", "height": "1.6mm", "border_radius": "0.4mm"},
            "lubber": {"fill_color": "fg"},
            "cross": {"background_color": "outline"},
        },
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
            "when": {"round": {"padding": "11mm"}},
            "children": [
                {"type": "row", "width": "fill", "height": "fill", "gap": "1.5mm", "children": [
                    {**tape("spd_tape", "spd", K_SPD, 5, "spd", "right", 1), "width": "10mm"},
                    stick(),
                    {**tape("alt_tape", "alt", K_ALT, 50, "alt", "left", -1), "width": "12mm"}]},
                {"type": "row", "width": "fill", "height": "10mm", "gap": "1.5mm", "justify": "center",
                 "children": [heading(), readouts, snap_pad()]}]},
    }
    return inline_single_use(doc)


# The tapes' labels are the server's: the marks within reach of the reading, as text and as a position.
SPD, ALT, HDG = 112, 2450, 274
CARD = {0: "N", 90: "E", 180: "S", 270: "W"}
STATE_FLIGHT = {
    "pitch": 0, "roll": 0, "stick_dn": 0, "snap_dn": 0,
    "spd": SPD, "spd_d": list(range(80, 150, 10)), "spd_t": [str(v) for v in range(80, 150, 10)],
    "alt": ALT, "alt_d": list(range(2200, 2800, 100)), "alt_t": [str(v) for v in range(2200, 2800, 100)],
    "hdg": HDG, "hdg_bug": 290,
    "hdg_d": list(range(250, 310, 10)), "hdg_t": [CARD.get(v % 360, str(v % 360 // 10)) for v in range(250, 310, 10)],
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
STATE |= STATE_FLIGHT
# Fingers down: the scrub at 14:00, the slider held, a colour picked, the peek open; the stick pushed up-right,
# the fader nudged, the slide past its threshold.
HELD = {**STATE, "hr": 14, "scrub": 1, "vol": 65, "vol_dn": 1, "hue": 2, "peek": 1,
        "jx": 35, "jy": -25, "nudge": 60, "door_x": 93, "armed": 1, "unlocked": 1, "dial": 210}

# The cockpit with the stick held banked right and nose up, the bug dragged on to 300.
FLIGHT_HELD = {**STATE, "roll": 25, "pitch": 8, "stick_dn": 1, "hdg_bug": 300}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, docs={"release": build_release, "flight": build_flight},
                  extra={"press_track-held.state.json": HELD, "press_track-flight.state.json": STATE,
                         "press_track-flight-held.state.json": FLIGHT_HELD}))
