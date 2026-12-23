#!/usr/bin/env python3
"""Generate washing_machine.lumi.json and washing_machine-de.lumi.json - a washing machine's own panel.

Every setting is one tile on one screen, a choice takes the tiles' place, and time and Start never leave the bottom row.
The machine owns mode, stage, part, rem, fin, door, fault and tank; a finger writes what it chose and reports it.
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
from _common import main, tidy  # noqa: E402

ICONS = json.loads((HERE / "icons.json").read_text())    # Material Design Icons (Apache-2.0), `lumilang-icons shape`
FIGURES = json.loads((HERE.parent / "ha_controls" / "figures.json").read_text())   # Figtree Medium (OFL-1.1)
ADVANCE, CAP = FIGURES["advance"], FIGURES["cap"]

# name, warmest wash (0: the programme sets it, -1: no wash), preset, spin limit, preset, minutes, kg, ml of detergent,
# minutes Quick saves (0: not offered), prewash offered, extra rinse offered
PROGRAMMES = [
    ("cotton", 90, 40, 1400, 1400, 159, 9, 60, 50, 1, 1),
    ("eco", 0, 40, 1400, 1400, 218, 9, 55, 0, 0, 1),
    ("easy", 60, 40, 1200, 1200, 119, 4, 45, 40, 1, 1),
    ("mixed", 60, 40, 1400, 1200, 84, 5, 45, 30, 1, 1),
    ("short", 40, 30, 1200, 1200, 15, 2, 20, 0, 0, 0),
    ("shirts", 60, 40, 800, 600, 72, 2, 35, 25, 1, 1),
    ("delicates", 40, 30, 800, 600, 46, 2, 25, 0, 0, 1),
    ("wool", 40, 30, 800, 800, 39, 2, 20, 0, 0, 1),
    ("sports", 40, 30, 1000, 800, 58, 3, 25, 20, 1, 1),
    ("bedding", 60, 60, 1200, 1000, 141, 4, 50, 45, 1, 1),
    ("rinse", -1, 0, 1400, 1200, 27, 9, 0, 0, 0, 1),
    ("spin", -1, 0, 1400, 1400, 12, 9, 0, 0, 0, 0),
]
RINSE, SPIN = 10, 11
TEMPERATURES = [0, 20, 30, 40, 60, 90]
SPINS = [0, 600, 800, 1000, 1200, 1400]
PREWASH, EXTRA_RINSE = 20, 14      # minutes each adds
NOW = "(g.time.hour*60+g.time.minute)"

ENGLISH = {
    "cotton": "Cotton", "eco": "Eco 40-60", "easy": "Easy care", "mixed": "Mixed load", "short": "Quick 15",
    "shirts": "Shirts", "delicates": "Delicates", "wool": "Wool", "sports": "Sportswear", "bedding": "Bedding",
    "rinse": "Rinse only", "spin": "Spin only",
    "programme": "Programme", "upto": "up to {kg} kg", "temperature": "Temperature", "spinning": "Spin", "rpm": "rpm", "dosing": "Detergent",
    "quick": "Quick", "prewash": "Prewash", "extra": "Extra rinse", "cold": "Cold", "auto": "Automatic", "none": "None",
    "off": "Off", "on": "On", "not": "Not for {name}", "unheated": "unheated", "no_spin": "drain only", "lasts": "Duration", "ready_word": "Ready at", "start": "Start", "close_door": "Close the door",
    "hand": "By hand", "washes": "Washes left: {floor(tank/%s)}", "empty": "Tank is empty", "low": "Refill soon", "tank": "Tank", "dose": "{dose} ml",
    "dose_auto": "Automatic", "dose_hand": "By hand", "dose_auto_sub": "from the tank", "dose_hand_sub": "into the drawer",
    "less": "Less", "more": "More",
    "at_once": "No delay", "start_now": "Start now", "starts": "Starts at", "waits": "Waiting to start",
    "stage1": "Prewash", "stage2": "Wash", "stage3": "Rinse", "stage4": "Spin",
    "doing1": "Prewashing", "doing2": "Washing", "doing3": "Rinsing", "doing4": "Spinning",
    "left": "left", "pause": "Pause", "resume": "Continue", "cancel": "Cancel wash", "add": "Add laundry", "change": "Change",
    "locked": "Door is locked", "full_sub": "There is water in the drum. Press Continue, or cancel the wash to drain it.", "unlocked": "Door is unlocked", "opened": "Door is open",
    "paused": "Paused", "paused_sub": "Add or take out laundry, close the door, then press Continue.",
    "finished": "Finished", "finished_sub": "Door is unlocked. Take the laundry out.", "again": "Wash another load", "switch_off": "Switch off",
    "switch_on": "Touch to switch on", "child": "Child lock is on", "child_lock": "Child lock", "switch": "Turn on", "slide": "Slide to unlock",
    "fault1": "No water", "fault1_1": "Open the water tap.", "fault1_2": "Check that the hose is not kinked.", "fault1_3": "Press Continue.",
    "fault2": "The door is open", "fault2_1": "Check that no laundry is caught.", "fault2_2": "Push the door until it clicks.", "fault2_3": "Press OK.",
    "fault3": "The load is unbalanced", "fault3_1": "Open the door and spread the laundry out.", "fault3_2": "Close the door.", "fault3_3": "Press Continue to spin.",
    "ok": "OK", "settings": "Settings", "signal": "Signal at the end", "hardness": "Water hardness", "soft": "Soft",
    "medium": "Medium", "hard": "Hard", "demo": "Showroom demo",
    "demo_open": "Door open", "demo_ready": "Ready", "demo_wait": "Delayed start", "demo_low": "Tank nearly empty",
}
GERMAN = {
    "cotton": "Baumwolle", "eco": "Eco 40-60", "easy": "Pflegeleicht", "mixed": "Mix", "short": "Kurz 15",
    "shirts": "Hemden", "delicates": "Feinwäsche", "wool": "Wolle", "sports": "Sport", "bedding": "Bettwäsche",
    "rinse": "Nur Spülen", "spin": "Nur Schleudern",
    "programme": "Programm", "upto": "bis {kg} kg", "temperature": "Temperatur", "spinning": "Schleudern", "rpm": "U/min", "dosing": "Waschmittel",
    "quick": "Schnell", "prewash": "Vorwäsche", "extra": "Extra Spülen", "cold": "Kalt", "auto": "Automatisch", "none": "Ohne",
    "off": "Aus", "on": "Ein", "not": "Nicht bei {name}", "unheated": "ohne Heizen", "no_spin": "nur abpumpen", "lasts": "Dauer", "ready_word": "Fertig um", "start": "Start", "close_door": "Tür schließen",
    "hand": "Von Hand", "washes": "Wäschen: noch {floor(tank/%s)}", "empty": "Tank ist leer", "low": "Bald füllen", "tank": "Tank", "dose": "{dose} ml",
    "dose_auto": "Automatisch", "dose_hand": "Von Hand", "dose_auto_sub": "aus dem Tank", "dose_hand_sub": "in die Schublade",
    "less": "Weniger", "more": "Mehr",
    "at_once": "Ohne Verzögerung", "start_now": "Starten", "starts": "Startet um", "waits": "Wartet auf den Start",
    "stage1": "Vorwäsche", "stage2": "Waschen", "stage3": "Spülen", "stage4": "Schleudern",
    "doing1": "Vorwäsche läuft", "doing2": "Wäscht", "doing3": "Spült", "doing4": "Schleudert",
    "left": "Restzeit", "pause": "Pause", "resume": "Weiter", "cancel": "Abbrechen", "add": "Nachlegen", "change": "Ändern",
    "locked": "Tür ist verriegelt", "full_sub": "In der Trommel ist Wasser. Weiter drücken, oder abbrechen und abpumpen.", "unlocked": "Tür ist frei", "opened": "Tür ist offen",
    "paused": "Pause", "paused_sub": "Wäsche nachlegen oder herausnehmen, Tür schließen, dann Weiter drücken.",
    "finished": "Fertig", "finished_sub": "Die Tür ist frei. Wäsche herausnehmen.", "again": "Noch eine Wäsche", "switch_off": "Ausschalten",
    "switch_on": "Zum Einschalten berühren", "child": "Gesichert", "child_lock": "Kindersicherung", "switch": "Einschalten", "slide": "Entsperren",
    "fault1": "Kein Wasser", "fault1_1": "Wasserhahn öffnen.", "fault1_2": "Prüfen, ob der Schlauch geknickt ist.", "fault1_3": "Weiter drücken.",
    "fault2": "Die Tür ist offen", "fault2_1": "Prüfen, ob Wäsche eingeklemmt ist.", "fault2_2": "Tür andrücken, bis sie einrastet.", "fault2_3": "OK drücken.",
    "fault3": "Wäsche liegt ungleich", "fault3_1": "Tür öffnen und die Wäsche verteilen.", "fault3_2": "Tür schließen.", "fault3_3": "Weiter drücken zum Schleudern.",
    "ok": "OK", "settings": "Einstellungen", "signal": "Signal am Ende", "hardness": "Wasserhärte", "soft": "Weich",
    "medium": "Mittel", "hard": "Hart", "demo": "Vorführung",
    "demo_open": "Tür offen", "demo_ready": "Bereit", "demo_wait": "Startzeit gewählt", "demo_low": "Tank fast leer",
}

CLASSES = {
    "tile": {"background-color": "surface-2", "border-radius": "2mm", "padding": "1mm", "color": "fg", "gap": 0, "align": "start",
             "while": [{"state": "checked", "background-color": "accent-container", "color": "on-accent-container"},
                       {"state": "pressed", "background-color": "surface-3", "duration": [0, 120]},
                       {"state": "disabled", "background-color": "surface-1", "color": "muted"}]},
    "main": {"background-color": "accent", "color": "on-accent", "border-radius": "2mm",
             "while": [{"state": "pressed", "background-opacity": 70, "duration": [0, 120]}]},
    "side": {"background-color": "surface-2", "color": "fg", "border-radius": "2mm",
             "while": [{"state": "pressed", "background-color": "surface-3", "duration": [0, 120]},
                       {"state": "disabled", "background-color": "bg", "color": "muted"}]},
    "bare": {"border-radius": "2mm", "color": "fg", "background-color": "bg",
             "while": [{"state": "pressed", "background-color": "surface-3", "duration": [0, 120]}]},
    "title": {"font": "title"}, "body": {"font": "body"}, "small": {"font": "label"},
    "reason": {"font": "label", "color": "fg"},
    **{f"f_{token.replace('-', '_')}": {"fill-color": token} for token in
       ("fg", "muted", "accent", "on-accent", "on-accent-container", "warn", "danger", "ok", "bg", "water")},
    **{f"b_{token.replace('-', '_')}": {"background-color": token, "border-radius": 2} for token in
       ("fg", "accent", "surface-3", "outline", "warn", "danger", "ok", "water", "muted")},
}


PARAM = lambda name: {"param": name}  # noqa: E731


def fclass(colour):
    return colour if colour.startswith("{") else "f_" + colour.replace("-", "_")


def label(text, look="body", **more):
    return {"type": "label", "text": text, "class": look, **more}


def icon(name, size="5mm", colour="fg", **more):
    return {"type": "shapes", "width": size, "height": size, "children": [
        {"type": "path", "d": ICONS[name], "view": [0, 0, 24, 24], "class": fclass(colour)}], **more}


def row(*children, **more):
    return {"type": "row", "align": "center", "gap": "1mm", "children": list(children), **more}


def col(*children, **more):
    placed = {} if more.get("class") == "tile" else {"align": "start", "gap": 0}     # a tile's class says both
    return {"type": "col", **placed, "children": list(children), **more}


def tap(verb, **writes):
    return {"tap": {**({"set": writes} if writes else {}), "emit": verb}}


def figure(value, x, y, unit, colour, hidden=None):
    """One live digit in a group: ten outlines, the one `value` names is drawn. `x`, `y` and `unit` are pixels of the group."""
    tall = CAP + 28
    return [{"type": "path", "d": FIGURES["paths"][str(number)], "view": [0, -14, ADVANCE, tall], "class": fclass(colour),
             "width": "{%d*%s}" % (ADVANCE, unit), "height": "{%d*%s}" % (tall, unit),
             "at": {"x": "{(%s+%g*%s)*100/w}" % (x, ADVANCE / 2, unit), "y": "{(%s)*100/h}" % y},
             "hidden": "{%s != %d%s}" % (value, number, f" || {hidden}" if hidden else "")} for number in range(10)]


def clock_figures(minutes, colour="fg", align="start", hide=None, **more):
    """h:mm as tall as its box allows; `minutes` is an expression. Two hour digits only when the hour needs them."""
    wide = 4 * ADVANCE + 300
    dots = [{"type": "box", "class": "b_" + colour, "width": "{90*u}", "height": "{90*u}", "style": {"border-radius": 60},
             "at": {"x": "{(l+%d*u)*100/w}" % (2 * ADVANCE + 150), "y": "{50+%d*u*100/h}" % dy}} for dy in (-130, 200)]
    unit = "min(h/%d,w/%d)" % (CAP + 40, wide)
    short = f"(({minutes})<600)*{ADVANCE}"
    left = {"start": f"0-{short}*{unit}", "center": f"(w-({wide}+{short})*{unit})/2"}[align]
    places = [("floor(t/600)", 0, "t<600"), ("floor(t/60)%10", ADVANCE, None),
              ("floor(t%60/10)", 2 * ADVANCE + 300, None), ("t%10", 3 * ADVANCE + 300, None)]
    return {"type": "shapes", "binding": {"t": "{%s}" % minutes, "u": "{%s}" % unit, "l": "{%s}" % left}, **more,
            "children": [shape for value, x, off in places for shape in figure(value, f"l+{x}*u", "h/2", "u", colour, off)] + dots}


def number(text, colour="fg", **more):
    """A fixed whole number as tall as its box allows, at the box's start."""
    tall, wide = CAP + 28, len(text) * ADVANCE
    return {"type": "shapes", "binding": {"u": "{min(h/%d,w/%d)}" % (tall, wide)}, **more, "children": [
        {"type": "path", "d": FIGURES["paths"][digit], "view": [0, -14, ADVANCE, tall], "class": fclass(colour),
         "width": "{%d*u}" % ADVANCE, "height": "{%d*u}" % tall, "at": {"x": "{%g*u*100/w}" % ((place + .5) * ADVANCE), "y": 50}}
        for place, digit in enumerate(text)]}


def reading(value, places, unit="", colour="fg", **more):
    """A live whole number above 0 at the start of its box, its unit behind it; the places it does not need take no room."""
    shapes = []
    for place in range(places):
        power = 10 ** (places - 1 - place)
        shapes += figure(f"floor(v/{power})%10", f"({place}-n)*{ADVANCE}*u", "h/2", "u", colour, f"v<{power}")
    if unit:
        shapes.append({"type": "label", "text": unit, "class": "body", "hidden": "{v < 1}",
                       "at": {"x": "{((%d-n)*%d*u+18)*100/w}" % (places, ADVANCE), "y": "{50+%d*u*50/h-900/h}" % CAP}})
    spare = "+".join(f"({value}<{10 ** power})" for power in range(1, places)) or "0"
    return {"type": "shapes", "binding": {"v": "{%s}" % value, "n": "{%s}" % spare, "u": "{min(h/%d,w/%d)}" % (CAP + 110, 4 * ADVANCE)},
            "width": "100%", "height": "fill", "children": shapes, **more}


def strip(value, steps, limit):
    """One bar a step: lit up to the choice, dim up to what the programme allows, absent past it."""
    return row(*[{"type": "box", "width": "fill", "height": "fill", "class": "{%s >= %d ? 'b_accent' : 'b_outline'}" % (value, step),
                  "hidden": "{%s < %d || %s <= 0}" % (limit, step, limit)} for step in steps], width="fill", height="0.9mm", gap="0.6mm")


def tile(caption, *children, unit=None, **more):
    """A tile with its caption on top; `unit` (text, hidden-when) ends the caption's line, in its font so the line keeps its height."""
    head = label(caption, "small", width="fill")
    if unit:
        head = row(head, label(unit[0], "small", hidden=unit[1]), width="fill")
    return col(head, *children, width="fill", height="fill", **{"class": "tile", **more})


def show(when):
    return "{!(%s)}" % when


def clock(expression):
    """The text h:mm of a minute of the day."""
    return "{floor((%s)/60)}:{pad((%s)%%60,2)}" % (expression, expression)


FIN = f"(later?fin:wrap({NOW}+dur,1440))"
DOSE = "round(dose*(3+amount+hard)/4)"
SETTING = "mode==1 && fault==0"
LOCKED = "{child == 1}"


def fits(minutes):
    """The chosen finish still lies ahead, at most 20 hours, when the programme takes `minutes` longer."""
    return "{later && wrap(fin-%s-dur-%s,1440)<1201}" % (NOW, minutes)


def build(t):
    def programme(index, where=""):
        key, warmest, preset, fastest, spin, minutes, kilos, dose, save, prewash, extra = PROGRAMMES[index]
        return col(label(t[key]), label(f"{minutes // 60}:{minutes % 60:02d} · {kilos} kg", "small"),
                   **{"class": "tile", "id": f"p_{where}{key}"}, justify="center", checked="{prog == %d}" % index, disabled=LOCKED,
                   on=tap("wash.programme", prog=index, name=t[key], temp=preset, tmax=warmest, spin=spin, smax=fastest, dur=minutes, kg=kilos,
                          dose=dose, quick=0, save=save, pre=0, rin=0, allows=2 * prewash + extra, page=0,
                          later=f"{{later && wrap(fin-{NOW}-{minutes},1440)<1201}}"))

    def option(key, name, allowed, effect, writes):
        return col({"type": "choice", "id": "o_" + key, "width": "fill", "height": "fill", "what": name, "on": "{%s}" % key, "may": "{%s}" % allowed,
                    "minutes": effect}, label(t["not"], "reason", width="fill", hidden="{%s > 0}" % allowed),
                   **{"class": "tile", "id": key}, width="fill", height="fill", checked="{%s == 1}" % key,
                   disabled="{%s == 0 || child == 1}" % allowed, on=tap("wash." + key, **writes))

    def pick(value, key, limit, unit, writes):
        none = {"temp": ("cold", "unheated"), "spin": ("none", "no_spin")}[key]
        ink = "{%s < %d ? 'f_muted' : 'f_fg'}" % (limit, value)
        big = number(str(value), ink, width="78%", height="fill") if value else col(label(t[none[0]], "title"), width="fill", height="fill", justify="center")
        return col(big, label("{%s < %d ? '%s' : '%s'}" % (limit, value, t["not"], unit if value else t[none[1]]), "reason", width="fill"),
                   **{"class": "tile", "id": f"{key}_{value}"}, width="fill", height="fill", gap="1mm", checked="{%s == %d}" % (key, value),
                   disabled="{%s < %d || child == 1}" % (limit, value), on=tap("wash." + key, page=0, **{key: value}, **writes))

    def six(tiles, page):
        return {"type": "row", "columns": 3, "gap": "2mm", "width": "fill", "height": "fill", "hidden": show(f"{SETTING} && page=={page}"), "children": tiles}

    face = lambda live, words: {"type": "box", "width": "fill", "height": "fill", "children": [live, label(words, "title")]}
    washes = t["washes"] % DOSE
    home = six([
        tile(t["temperature"], face(reading("temp*(tmax>0)", 2, "°C"), "{tmax < 0 ? '–' : tmax == 0 ? '%s' : temp == 0 ? '%s' : ''}" % (t["auto"], t["cold"])),
             strip("temp", TEMPERATURES, "tmax"), id="temperature", gap="0.5mm", disabled="{tmax <= 0 || child == 1}", on=tap("wash.look", page=2)),
        tile(t["spinning"], face(reading("spin", 4), "{spin == 0 ? '%s' : ''}" % t["none"]),
             strip("spin", SPINS, "smax"), unit=(t["rpm"], "{spin < 1}"), id="speed", gap="0.5mm", disabled=LOCKED, on=tap("wash.look", page=3)),
        tile("{auto == 0 && dose ? '%s' : tank >= 200 || dose == 0 ? '%s' : tank < %s ? '%s' : '%s'}" % (t["hand"], t["dosing"], DOSE, t["empty"], t["low"]),
             face(reading(DOSE, 3, "ml"), "{dose == 0 ? '%s' : ''}" % t["none"]),
             {"type": "box", "width": "fill", "height": "0.9mm", "class": "b_outline", "hidden": "{auto == 0 || dose == 0}", "children": [
                 {"type": "box", "width": "{tank/7.5*1%}", "height": "100%", "class": "{tank < 200 ? 'b_warn' : 'b_water'}"}]},
             id="dosing", gap="0.5mm", disabled="{dose == 0 || child == 1}", on=tap("wash.look", page=4)),
        option("quick", t["quick"], "save", "{0-save}",
               {"quick": "{!quick}", "pre": 0, "dur": f"{{dur+(quick?save:0-save)-pre*{PREWASH}}}", "later": fits("(quick?save:0)")}),
        option("pre", t["prewash"], "(allows>1)", PREWASH,
               {"pre": "{!pre}", "quick": 0, "dur": f"{{dur+(pre?0-{PREWASH}:{PREWASH})+quick*save}}", "later": fits(f"(pre?0:{PREWASH}+quick*save)")}),
        option("rin", t["extra"], "(allows%2)", EXTRA_RINSE,
               {"rin": "{!rin}", "dur": f"{{dur+(rin?0-{EXTRA_RINSE}:{EXTRA_RINSE})}}", "later": fits(f"(rin?0:{EXTRA_RINSE})")}),
    ], 0)
    temperatures = six([pick(value, "temp", "tmax", "°C", {"dur": f"{{dur+floor(({value}-temp)/2)}}", "later": fits(f"max(0,floor(({value}-temp)/2))")})
                        for value in TEMPERATURES], 2)
    speeds = six([pick(value, "spin", "smax", t["rpm"], {}) for value in SPINS], 3)

    def choice(name, sub, key, value):
        return col(label(name, "title"), label(sub, "small"), **{"class": "tile"}, id=f"{key}_{value + 1}", width="fill", height="fill", justify="space-between",
                   checked="{%s == %d}" % (key, value), on=tap("wash.dose", **{key: value}))

    tank = tile(t["tank"], {"type": "box", "width": "fill", "height": "fill", "class": "well", "children": [
        {"type": "box", "width": "{tank/7.5*1%}", "height": "100%", "class": "{tank < 200 ? 'b_warn' : 'b_water'}"}]},
        label("{tank < %s ? '%s' : '%s'}" % (DOSE, t["empty"], washes), "small", width="fill"), gap="1mm", **{"class": "plain"})
    dosing = six([choice(t["dose_auto"], t["dose_auto_sub"], "auto", 1), choice(t["dose_hand"], t["dose_hand_sub"], "auto", 0), tank,
                  *[choice(t[name], "{round(dose*(3+%d+hard)/4)} ml" % value, "amount", value) for name, value in (("less", -1), ("medium", 0), ("more", 1))]], 4)

    def step(sign, verb, writes, off):
        return {"type": "button", "id": verb, "class": "side", "width": "14mm", "height": "fill", "disabled": off, "children": [
            {"type": "row", "width": "100%", "height": "100%", "align": "center", "justify": "center", "children": [icon(sign, "8mm")]}],
            "on": {"tap": {"set": writes, "emit": "wash." + verb}, "repeat": {"set": writes, "emit": "wash." + verb}}}
    finish = col(
        row(step("minus", "earlier", {"fin": "{wrap(fin-30,1440)}", "later": "{later && wrap(fin-30-%s-dur,1440)<1201}" % NOW}, "{later == 0}"),
            clock_figures(FIN, align="center", width="fill", height="fill"),
            step("plus", "later", {"fin": "{later?wrap(fin+30,1440):wrap(ceil((%s+dur+1)/30)*30,1440)}" % NOW, "later": 1},
                 "{later && wrap(fin-%s-dur,1440)>1170}" % NOW), width="fill", height="fill", gap="3mm"),
        row(label(f"{t['starts']} {clock('later?wrap(fin-dur,1440):' + NOW)}", "title", width="fill"),
            row(label(t["at_once"]), **{"class": "side"}, id="at_once", padding="2mm", height="8mm", justify="center", hidden="{later == 0}", on=tap("wash.at_once", later=0)),
            width="fill", height="8mm"),
        width="fill", height="fill", gap="2mm", hidden=show(f"{SETTING} && page==5"))

    # ---- what the machine is doing
    def stage(number):
        there = {1: "pre", 2: "prog<%d" % RINSE, 3: "prog!=%d" % SPIN, 4: "1"}[number]
        return col({"type": "box", "width": "fill", "height": "fill", "class": "well", "children": [
            {"type": "box", "height": "100%", "width": "{(stage>%d?100:stage==%d?part:0)*1%%}" % (number, number), "class": "{mode == 4 ? 'b_muted' : 'b_water'}"}]},
            label(t[f"stage{number}"], "body"), width="fill", height="fill", gap="1mm", hidden=show(there))
    now = "{stage==1?'%s':stage==2?'%s':stage==3?'%s':'%s'}" % tuple(t[f"doing{n}"] for n in range(1, 5))
    running = col(
        row(clock_figures("rem", width="62%", height="fill"),
            col(label(t["left"], "title"), label(t["ready_word"], "body"), label(clock("fin"), "title", width="fill"), width="fill", height="fill", justify="center"),
            width="fill", height="fill", gap="3mm", grow=3),
        row(*[stage(number) for number in range(1, 5)], width="fill", height="fill", gap="1.5mm", **{"min-height": "7mm", "max-height": "10mm"}),
        width="fill", height="fill", gap="2mm", hidden=show("mode==3 && fault==0 && page<7"))
    waiting = col(label(t["ready_word"], "body"), clock_figures("fin", width="fill", height="fill"),
                  label(f"{t['starts']} {clock('wrap(fin-dur,1440)')}", "title", width="fill"), width="fill", height="fill", gap="2mm", hidden=show("mode==2 && fault==0 && page<7"))

    def disc(shape, look):
        return {"type": "shapes", "width": "32%", "height": "fill", "binding": {"d": "{min(w,h)}"}, "children": [
            {"type": "box", "width": "{d}", "height": "{d}", "style": {"background-color": look, "border-radius": 240}},
            {"type": "path", "d": shape, "view": [0, 0, 24, 24], "width": "{d*0.62}", "height": "{d*0.62}", "class": "f_bg"}]}

    def notice(sign, colour, title, *lines, **more):
        words = col(label(title, "title", width="fill", **{"max-lines": 2}), *lines, width="fill", height="fill", justify="center", gap="1.5mm")
        return row(disc(sign, colour), words, width="fill", height="fill", gap="4mm", **more)
    door = "{door == 2 ? '%s' : door == 1 ? '%s' : '%s'}" % (t["locked"], t["opened"], t["unlocked"])
    said = lambda text, lines, look="body": label(text, look, width="fill", **{"max-lines": lines})
    step_line = lambda number: row(label(str(number), "body"), said(PARAM(f"step{number}"), 2), width="fill", gap="2mm", align="start")
    views = [
        notice(ICONS["pause"], "muted", t["paused"], said(door, 1), said("{door == 2 ? '%s' : '%s'}" % (t["full_sub"], t["paused_sub"]), 4),
               hidden=show("mode==4 && fault==0 && page<7")),
        notice(ICONS["check"], "ok", t["finished"], said(t["finished_sub"], 3), hidden=show("mode==5 && fault==0 && page<7")),
        *[{"type": "fault", "id": f"f{number}", "width": "fill", "height": "fill", "hidden": show(f"fault=={number} && page<7"), "sign": ICONS[sign], "look": look,
           "title": t[f"fault{number}"], **{f"step{line}": t[f"fault{number}_{line}"] for line in (1, 2, 3)}}
          for number, sign, look in ((1, "tap", "danger"), (2, "door", "warn"), (3, "uneven", "danger"))]]
    components = {
        "fault": {"params": dict.fromkeys(("sign", "look", "title", "step1", "step2", "step3")),
                  "root": notice(PARAM("sign"), PARAM("look"), PARAM("title"), *[step_line(number) for number in (1, 2, 3)])},
        "choice": {"params": dict.fromkeys(("what", "minutes", "on", "may")),
                   "classes": {"mark": {"border-radius": "2.25mm", "border-width": 2, "border-color": "muted"},
                               "mark_on": {"border-radius": "2.25mm", "background-color": "accent"}},
                   "root": col(label(PARAM("what"), "body", width="fill"),
                               row(label("{minutes < 0 ? '–{0-minutes} min' : '+{minutes} min'}", "reason", width="fill"),
                                   {"type": "box", "width": "4.5mm", "height": "4.5mm", "class": "{on ? 'mark_on' : 'mark'}",
                                    "children": [icon("check", "100%", "on-accent", hidden="{on == 0}")]}, width="fill", hidden="{may == 0}"),
                               justify="space-between")}}

    # ---- the bottom row: what else, and the one main action
    def action(text, verb, writes, when, sign=None, look="main", **more):
        return row(*([icon(sign, "6mm", "on-accent" if look == "main" else "fg")] if sign else []), label(text, "title" if look == "main" else "body"), id=verb, **{"class": look},
                   width="fill", height="fill", justify="center", gap="2mm", hidden=show(when), on=tap("wash." + verb, **writes), **more)
    begin = {"fault": "{door==1?2:0}", "mode": "{door==1?1:later?2:3}", "stage": f"{{pre?1:prog=={SPIN}?4:prog=={RINSE}?3:2}}", "part": 0,
             "rem": "{dur}", "fin": "{%s}" % FIN, "page": 0, "door": "{door==1?1:2}"}
    first = row(
        row(col(label(t["lasts"], "small"), clock_figures("dur", width="100%", height="fill"), width="fill", height="fill"), col(label(t["ready_word"], "small"), {"type": "spacer"}, label(clock(FIN), "title", reserve="00:00"), height="fill"),
            **{"class": "side"}, id="when", padding="1.2mm", width="fill", height="fill", gap="3mm", disabled=LOCKED, hidden=show(SETTING), on=tap("wash.look", page="{page==5?0:5}")),
        action(t["change"], "change", {"mode": 1, "door": 0, "page": 5}, "mode==2 && fault==0 && child==0", look="side"),
        action(t["add"], "add", {"mode": 4, "door": 0}, "mode==3 && fault==0 && child==0 && stage<3", "shirt", look="side"),
        row(label(t["locked"], "body"), width="fill", hidden=show("mode==3 && fault==0 && (child==1 || stage>2)")),
        action(t["cancel"], "cancel", {"mode": 1, "fault": 0, "door": 0, "later": 0}, "(mode==4 || fault==1 || fault==3) && child==0", look="side"),
        action(t["again"], "again", {"mode": 1, "later": 0, "page": 0}, "mode==5 && fault==0 && child==0", look="side"),
        width="fill", height="fill")
    unlock = {"type": "box", "id": "unlock", "class": "well", "width": "fill", "height": "fill", "hidden": "{child == 0}",
              "drag": {"mode": "relative", "release": "spring", "x": {"set": "slide", "min": 0, "max": 100, "rest": 0, "threshold": 90, "travel": "16mm"}},
              "on": {"threshold": {"set": {"child": 0}, "emit": "wash.child"}}, "children": [
                  label(t["slide"], "small", at=[62, 50]),
                  {"type": "box", "width": "9mm", "height": "10mm", "class": "main", "at": {"x": "{17+slide*0.66}", "y": 50}, "children": [
                      {**icon("next", "6mm", "on-accent"), "at": [50, 50]}]}]}
    second = row(
        action(t["start"], "start", begin, f"{SETTING} && child==0 && door!=1", "play"),
        action(t["close_door"], "start_open", begin, f"{SETTING} && child==0 && door==1", "door", look="side"),
        action(t["start_now"], "start_now", {"mode": 3, "rem": "{dur}", "fin": f"{{wrap({NOW}+dur,1440)}}", "later": 0}, "mode==2 && fault==0 && child==0", "play"),
        action(t["pause"], "pause", {"mode": 4, "door": "{stage>2?2:0}"}, "mode==3 && fault==0 && child==0", "pause"),
        action(t["resume"], "resume", {"mode": "{door==1?4:3}", "fault": "{door==1?2:0}", "door": "{door==1?1:2}", "fin": f"{{wrap({NOW}+rem,1440)}}"}, "(mode==4 || fault==1 || fault==3) && child==0", "play"),
        action(t["switch_off"], "off", {"mode": 0}, "mode==5 && fault==0 && child==0", "power"),
        action(t["ok"], "ok", {"fault": 0}, "fault==2 && child==0", "check"),
        unlock, width="29mm", height="fill", when={"wide": {"width": "38mm"}})
    bottom = row(first, second, width="fill", height="10.5mm", gap="3mm", hidden=show("page!=1 && page<7"))

    # ---- the top row
    square = {"width": "10mm", "height": "fill", "class": "bare", "justify": "center"}
    chosen = "{name}{tmax<0?'':tmax==0?' · %s':temp==0?' · %s':' · {temp} °C'} · {spin} %s" % (t["auto"], t["cold"], t["rpm"])
    heading = lambda name, sub, **more: col(label(name, "title", width="fill"), label(sub, "body", width="fill"), width="fill", height="fill", justify="center", **more)
    top = row(
        row(icon("power", "6mm"), id="power", **square, hidden="{page > 0 || child == 1 || mode == 2 || mode == 3 || mode == 4 || fault == 1 || fault == 3}", on=tap("wash.power", mode=0)),
        row(icon("lock", "6mm", hidden="{door != 2}"), icon("unlock", "6mm", "muted", hidden="{door == 2}"), width="10mm", height="fill", justify="center", hidden=show("page == 0 && (child == 1 || mode == 2 || mode == 3 || mode == 4 || fault == 1 || fault == 3)")),
        row(icon("back", "7mm"), id="back", **square, hidden="{page == 0}", on=tap("wash.look", page="{page==8?7:0}")),
        row(row(label("{name}", "title", width="fill"), label(t["upto"], "body", reserve=t["upto"].replace("{kg}", "9")), icon("next", "6mm", "muted"), id="programme", **{"class": "side"}, padding="1.5mm",
                width="fill", height="fill", disabled=LOCKED, on=tap("wash.look", page=1), when={"wide": {"hidden": True}}),
            row(label("{name}", "title", width="fill"), label(t["upto"], "body", reserve=t["upto"].replace("{kg}", "9")), padding="1.5mm", width="fill", height="fill", hidden=True, when={"wide": {"hidden": False}}),
            width="fill", height="fill", hidden=show(f"{SETTING} && page==0")),
        heading(now, chosen, hidden=show("page==0 && mode==3 && fault==0")),
        heading(t["waits"], chosen, hidden=show("page==0 && mode==2 && fault==0")),
        row(label(chosen, "body", width="fill"), width="fill", height="fill", hidden=show("page==0 && (mode>3 || fault>0)")),
        label("{page==1?'%s':page==2?'%s':page==3?'%s':page==4?'%s':page==5?'%s':page==7?'%s':'%s'}" % tuple(
            t[key] for key in ("programme", "temperature", "spinning", "dosing", "ready_word", "settings", "demo")), "title", width="fill", hidden="{page == 0}"),
        row(icon("cog", "6mm"), id="settings", **square, hidden="{child == 1 || page >= 7}", on=tap("wash.look", page=7)),
        label(t["child"], "body", hidden="{child == 0}"),
        width="fill", height="8.5mm", gap="2mm")

    programmes = {"type": "row", "columns": 3, "gap": "2mm", "width": "fill", "height": "fill", "hidden": show(f"{SETTING} && page==1"),
                  "children": [programme(index) for index in range(len(PROGRAMMES))]}

    # ---- settings and the showroom demo
    tall = {"max-height": "11mm"}
    def choose(name, key, words):
        return row(label(name, "body", width="fill"), *[
            row(label(t[word]), **{"class": "tile"}, id=f"{key}_{value}", width="13mm", height="fill", justify="center", align="center",
                checked="{%s == %d}" % (key, value), on=tap("wash." + key, **{key: value})) for value, word in enumerate(words)],
            width="fill", height="fill", gap="2mm", **tall)

    settings = col(
        choose(t["signal"], "signal", ("off", "on")), choose(t["hardness"], "hard", ("soft", "medium", "hard")),
        row(label(t["child_lock"], "body", width="fill"), row(icon("key", "5mm"), label(t["switch"]), **{"class": "side"}, id="child", width="43mm", height="fill", justify="center", gap="2mm",
                                                              on=tap("wash.child", child=1, page=0, slide=0)), width="fill", height="fill", gap="2mm", **tall),
        row(label(t["demo"], "body", width="fill"), icon("next", "6mm", "muted"), **{"class": "side"}, id="demo", padding="2mm", width="fill", height="fill", **tall, on=tap("wash.look", page=8)),
        width="fill", height="fill", gap="2mm", hidden="{page != 7}")
    calm = {"page": 0, "fault": 0, "later": 0}
    flow = {**calm, "mode": 3, "door": 2, "fin": f"{{wrap({NOW}+dur,1440)}}"}
    shows = [("demo_open", {**calm, "mode": 1, "door": 1}), ("demo_ready", {**calm, "mode": 1, "door": 0}),
             ("demo_wait", {**calm, "mode": 2, "door": 2, "later": 1, "fin": 420}),
             ("stage1", {**flow, "stage": 1, "part": 40, "pre": 1, "rem": "{dur-8}"}), ("stage2", {**flow, "stage": 2, "part": 35, "rem": "{round(dur*0.7)}"}),
             ("stage3", {**flow, "stage": 3, "part": 60, "rem": "{round(dur*0.2)}"}), ("stage4", {**flow, "stage": 4, "part": 50, "rem": 6}),
             ("finished", {**calm, "mode": 5, "door": 0}), ("demo_low", {**calm, "mode": 1, "door": 0, "tank": 95, "auto": 1}),
             ("fault1", {**flow, "fault": 1, "stage": 2, "part": 2, "rem": "{dur}"}), ("fault2", {**calm, "mode": 1, "fault": 2, "door": 1}),
             ("fault3", {**flow, "fault": 3, "stage": 4, "part": 10, "rem": 11, "door": 0})]
    demo = {"type": "row", "columns": 3, "gap": "2mm", "width": "fill", "height": "fill", "hidden": "{page != 8}", "children": [
        col(label(t[key], "body", width="fill", **{"max-lines": 2}), **{"class": "tile"}, id=f"demo_{place}", justify="center", on=tap("wash.demo", **writes)) for place, (key, writes) in enumerate(shows)]}

    standby = col({"type": "box", "width": "22mm", "height": "22mm", "class": "side", "style": {"border-radius": "11mm"}, "id": "wake",
                   "on": tap("wash.power", mode=1, page=0, fault=0), "children": [{**icon("power", "12mm"), "at": [50, 50]}]},
                  label(t["switch_on"], "body"), width="fill", height="fill", align="center", justify="center", gap="4mm", hidden="{mode != 0}")
    middle = col(home, programmes, temperatures, speeds, dosing, finish, running, waiting, *views, settings, demo, width="fill", height="fill", gap=0)
    # `wide` shows the programmes beside the settings, so the header is no way to a page of them there.
    beside = row({"type": "row", "columns": 2, "gap": "2mm", "width": "58mm", "height": "fill", "margin-right": "3mm", "hidden": True, "when": {"wide": {"hidden": False}},
                  "children": [programme(index, "side_") for index in range(len(PROGRAMMES))]}, height="fill", gap=0, hidden=show(f"{SETTING} && page<7"))
    machine = row(beside, col(top, middle, bottom, width="fill", height="fill", gap="2mm"), width="fill", height="fill", gap=0, hidden="{mode == 0}")
    classes = {**CLASSES, "well": {"background-color": "surface-3", "border-radius": "1mm"}, "plain": {"color": "fg", "padding": "1mm"}}
    return {"lumilang": 1, "id": "washing_machine", "globals": {"g.time.hour": 8, "g.time.minute": 30}, "classes": classes, "components": components,
            "root": {"type": "box", "width": "fill", "height": "fill", "padding": "2mm", "style": {"background-color": "bg"}, "children": [standby, machine]}}


def state_of(index=0, t=ENGLISH, **more):
    """The machine with programme `index` chosen as its tile sets it."""
    key, warmest, preset, fastest, spin, minutes, kilos, dose, save, prewash, extra = PROGRAMMES[index]
    return {"mode": 1, "page": 0, "fault": 0, "door": 0, "child": 0, "slide": 0, "prog": index, "name": t[key], "temp": preset, "tmax": warmest, "spin": spin,
            "smax": fastest, "dur": minutes, "kg": kilos, "dose": dose, "quick": 0, "save": save, "pre": 0, "rin": 0, "allows": 2 * prewash + extra,
            "later": 0, "fin": 669, "stage": 2, "part": 0, "rem": minutes, "auto": 1, "amount": 0, "hard": 1, "tank": 720, "signal": 1, **more}


RINSED = {"rin": 1, "dur": 173}
CASES = {
    "standby": state_of(mode=0),
    "programmes": state_of(page=1),
    "temperature": state_of(7, page=2),
    "speed": state_of(7, page=3),
    "wool": state_of(7),
    "options": state_of(pre=1, rin=1, dur=193),
    "dosing": state_of(page=4),
    "low": state_of(tank=95),
    "finish": state_of(page=5, later=1, fin=1020),
    "open": state_of(door=1),
    "waiting": state_of(mode=2, later=1, fin=1020, door=2),
    "prewashing": state_of(mode=3, stage=1, part=40, pre=1, dur=179, rem=171, fin=681, door=2),
    "washing": state_of(mode=3, stage=2, part=35, rem=121, fin=631, door=2, **RINSED),
    "rinsing": state_of(mode=3, stage=3, part=60, rem=34, fin=544, door=2, **RINSED),
    "spinning": state_of(mode=3, stage=4, part=50, rem=6, fin=516, door=2, **RINSED),
    "paused": state_of(mode=4, stage=2, part=35, rem=121, fin=631, door=0, **RINSED),
    "full": state_of(mode=4, stage=3, part=60, rem=34, fin=544, door=2, **RINSED),
    "finished": state_of(mode=5, stage=4, part=100, rem=0, fin=510, **RINSED),
    "tap": state_of(mode=3, fault=1, stage=2, part=2, door=2),
    "door": state_of(fault=2, door=1),
    "unbalanced": state_of(mode=3, fault=3, stage=4, part=10, rem=11, **RINSED),
    "locked": state_of(mode=3, child=1, stage=2, part=35, rem=121, fin=631, door=2, **RINSED),
    "settings": state_of(page=7),
    "demo": state_of(page=8),
}

GERMAN_CASES = {
    "ready": state_of(t=GERMAN),
    "wool": state_of(7, GERMAN),
    "temperature": state_of(7, GERMAN, page=2),
    "waiting": state_of(t=GERMAN, mode=2, later=1, fin=1020, door=2),
    "washing": state_of(t=GERMAN, mode=3, stage=2, part=35, rem=121, fin=631, door=2, **RINSED),
    "unbalanced": state_of(t=GERMAN, mode=3, fault=3, stage=4, part=10, rem=11, **RINSED),
}

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: tidy(build(ENGLISH)), state=state_of(), docs={"de": lambda: tidy(build(GERMAN))},
                  extra={f"washing_machine-{name}.state.json": case for name, case in CASES.items()}
                  | {f"washing_machine-de-{name}.state.json": case for name, case in GERMAN_CASES.items()}))
