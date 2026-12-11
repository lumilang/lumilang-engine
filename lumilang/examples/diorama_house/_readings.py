"""Readings as clean callout chips with short leaders (pins) to the device, plus the fixed header
(tabs top left, hero top right). Positions are px on the 480x320 stage; the stage scales to 720x480
on the 800x480 board, so every position is written as a stage percent."""
import _geo as geo
import sys
from pathlib import Path
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[3])
sys.path.insert(0, str(ROOT / "tools"))
from lumilangvalues import calc, pick, read  # noqa: E402

INK, INK2, CHIP, CHIP_EDGE, PIN = "#2e2a33", "#6f6874", "#fffcf7", "#ddd2c4", "#4b4552"
EXP, IMP = "#23914a", "#cf3f37"

CLS = {
    "chip": {"background-color": CHIP, "border-radius": 7, "border-color": CHIP_EDGE, "border-width": 1, "padding": 4},
    "tv": {"font": "body", "color": INK, "text-align": "end"},
    "tu": {"font": "caption", "color": INK2},
    "tn": {"font": "caption", "color": INK2},
    "tab": {"background-color": CHIP, "border-radius": 10, "border-color": "#cdbfae", "border-width": 2,
            "while": [{"state": "pressed", "background-color": "#efe3d3"}]},
    "tab_on": {"background-color": INK, "border-color": "#14111a"},
    "tabt": {"font": "label", "color": INK},
    "tabt_on": {"color": CHIP},
    "hword": {"font": "title"},
    "hsub": {"font": "caption", "color": INK2},
    "hnum": {"font": "numeral", "text-align": "end"},
    "hunit": {"font": "body"},
    "exp": {"color": EXP}, "imp": {"color": IMP},
    "hz": {"font": "numeral", "color": INK, "text-align": "end"},
    "hzc": {"font": "caption", "color": INK2},
    "hzu": {"font": "body", "color": INK2},
}

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

def lab(text, cls, lid=None, hidden=None):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n

def vrow(rid, value, unit, hidden=None, extra=()):
    ch = [lab(value, "tv", rid), lab(unit, "tu")]
    for v, u, i in extra:
        ch += [lab(v, "tv", i), lab(u, "tu")]
    n = {"type": "row", "gap": 3, "align": "end", "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n

LAST = {}
def chip(cid, center, rows, hidden=None):
    n = {"type": "col", "id": cid, "class": "chip", "gap": 0, "align": "start",
         "at": [round(center[0] / geo.W * 100, 2), round(center[1] / geo.H * 100, 2)], "children": rows}
    if hidden is not None: n["hidden"] = hidden
    return n

def leader(sink, start_px, anchor3, hidden=None):
    """A pin from the chip to the device: a thin line and a dot on the device (drawn in 3D space)."""
    a = geo.proj(anchor3)
    sink.line_px([start_px, a], PIN, 1, hidden)
    r = 2.2
    import math
    sink.poly2([(a[0] + r * math.cos(t * math.pi / 4), a[1] + r * math.sin(t * math.pi / 4)) for t in range(8)], PIN, hidden)

def build(CLASSES, B, e_sink, h_sink):
    """B is the build module namespace (world constants)."""
    CLASSES.update(CLS)
    HY1, HX0, HX1 = B["HY1"], B["HX0"], B["HX1"]
    INVB, BATB, HPB, TANKC = B["INVB"], B["BATB"], B["HPB"], B["TANKC"]
    e, h = [], []
    # ---------------- energy
    def one(cid, center, rid, value, unit, name, hidden=None):
        return chip(cid, center, [{"type": "row", "gap": 3, "align": "end", "children": [
            lab(value, "tv", rid), lab(unit, "tu"), lab(name, "tn")]}], hidden)
    e.append(one("c_pv", (352, 80), "pv_v", num("pv_kw", 0, 99.9), "kW", "Solar"))
    leader(e_sink, (352, 80), (7.6, 4.9, 5.95))
    e.append(one("c_home", (352, 111), "home_v", num("home_kw", 0, 99.9), "kW", "Home"))
    leader(e_sink, (352, 111), (HX1, 2.6, 4.4))
    e.append(one("c_inv", (64, 116), "inv_v", num("inv_kw", 0, 99.9), "kW", "Inverter"))
    leader(e_sink, (64, 116), (INVB[0] + 0.05, INVB[3], INVB[4] + 0.12))
    e.append(chip("c_bat", (78, 212), [vrow("bat_v", num("bat_pct", 0, 100, 1), "%", extra=[(num("bat_kw", 0, 99.9), "kW", "batk_v")]),
                                        lab(pick(read("bat_dir", eq=-1), "Battery discharging", "Battery charging"), "tn", "bat_t")]))
    leader(e_sink, (78, 212), (BATB[0] + 0.5, BATB[3], 0.8))
    # car: four states, one chip whose rows follow ev_present / ev_plugged / ev_kw
    charging = calc("ev_present * ev_plugged * ev_kw < 0.05")
    present = read("ev_present", eq=0)
    e.append(chip("c_ev", (416, 288), [
        vrow("ev_v", num("ev_kw", 0, 99.9), "kW", charging, extra=[(num("ev_soc", 0, 100, 1), "%", "evs_v")]),
        vrow("evs2_v", num("ev_soc", 0, 100, 1), "%", calc("(ev_present < 1) + (ev_present * ev_plugged * ev_kw >= 0.05)")),
        lab(pick(read("ev_plugged", eq=1), "Car plugged in", "Car not plugged in"), "tn", "ev_t1",
            calc("(ev_present < 1) + (ev_present * ev_plugged * ev_kw >= 0.05)")),
        lab("Car charging", "tn", "ev_t2", charging),
        lab("No car", "tn", "ev_t3", read("ev_present", eq=1)),
    ]))
    leader(e_sink, (416, 288), (B["CARB"][1], B["CARB"][3] - 0.6, 0.7), present)
    leader(e_sink, (416, 288), (B["CARB"][1] - 0.2, B["CARB"][3] - 0.5, 0.0), read("ev_present", eq=1))
    # ---------------- heat
    def zone_chip(cid, center, rid, key, name, onkey):
        return chip(cid, center, [vrow(rid, num(key, 5, 35), "°C set"),
                                  {"type": "row", "gap": 3, "children": [lab(name, "tn"),
                                   lab(pick(read(onkey, eq=1), "heating", "idle"), "tn", rid + "_st")]}])
    h.append(zone_chip("c_z2", (66, 82), "z2s_v", "z2_sp", "Upper floor", "z2_on"))
    leader(h_sink, (66, 82), (HX0 + 0.35, HY1, 3.55))
    h.append(zone_chip("c_z1", (66, 130), "z1s_v", "z1_sp", "Ground floor", "z1_on"))
    leader(h_sink, (66, 130), (HX0 + 0.35, HY1, 1.2))
    h.append(chip("c_hp", (352, 96), [vrow("hp_v", num("hp_kw", 0, 99.9), "kW"),
                                       lab(pick(read("hp_on", eq=1), "Heat pump on", "Heat pump off"), "tn", "hp_t")]))
    leader(h_sink, (352, 96), (HPB[0] + 0.9, HPB[3], HPB[5]))
    h.append(chip("c_dhw", (200, 270), [vrow("dhw_v", num("dhw_t", 0, 99, 1), "°C"),
                                         lab(pick(read("dhw_on", eq=1), "Hot water heating", "Hot water"), "tn", "dhw_st")]))
    leader(h_sink, (200, 270), (TANKC[0] - 0.2, TANKC[1] + TANKC[2], 0.4))
    # ---------------- header: tabs (top left) and hero (top right), in the root box
    def tab(tid, text, v, w):
        return {"type": "box", "id": tid, "width": w, "height": "7mm",
                "class": ["tab", pick(read("view", eq=v), "tab_on")],
                "on": {"tap": {"set": {"view": v}}},
                "children": [{"type": "label", "class": ["tabt", pick(read("view", eq=v), "tabt_on")], "text": text, "at": [50, 50]}]}
    tabs = {"type": "row", "id": "tabs", "gap": 6,
            "children": [tab("tab_e", "Energy", 0, 74), tab("tab_h", "Heat pump", 1, 94)]}
    gcls = pick(read("grid_dir", eq=1), "imp", "exp")
    hero_e = {"type": "row", "id": "hero_e", "gap": 6, "align": "center",
              "hidden": read("view", eq=1), "children": [
                  {"type": "col", "gap": 0, "align": "end", "children": [
                      lab(pick(read("grid_dir", eq=1), "Importing", "Exporting"), ["hword", gcls], "hero_word"),
                      lab(pick(read("grid_dir", eq=1), "from the grid", "to the grid"), "hsub", "hero_sub")]},
                  {"type": "label", "id": "hero_v", "class": ["hnum", gcls], "text": num("grid_kw", 0, 99.9)},
                  lab("kW", ["hunit", gcls])]}
    def zone(zid, name, key):
        return {"type": "col", "gap": 0, "align": "end", "children": [
            lab(name, "hzc"),
            {"type": "label", "id": zid, "class": "hz", "text": num(key, 0, 49.9)}]}
    hero_h = {"type": "row", "id": "hero_h", "gap": 10, "align": "end",
              "hidden": read("view", eq=0),
              "children": [zone("hero_z1", "Ground floor", "z1_t"), zone("hero_z2", "Upper floor", "z2_t"), lab("°C", "hzu")]}
    header = {"type": "row", "id": "header", "width": "100%", "height": 76, "at": [50, 11.9], "padding": 5,
              "justify": "space-between", "align": "start", "children": [tabs, hero_e, hero_h]}
    return e, h, [header]
