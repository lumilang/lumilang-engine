#!/usr/bin/env python3
"""Generate dali_house.lumi.json, the energy house as dali paints it.

A surreal plain: the array on stilts, the transformer on long legs, long shadows from a low sun.

The painter's own builder; the readings and the example's name come from _art.py.
"""

import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


# ---------------------------------------------------------------- palette
C = dict(
    head="#0f1531", sky_top="#182a6b", sky_mid="#9cb0cc", sky_low="#f5dc9b",
    ground_hi="#e3be78", ground_lo="#86602f", rock="#6b4330", rock_side="#4a2c22",
    wall="#f4e8cc", wall_side="#b48f63", roof="#b7522c", roof_side="#7a321c",
    window="#9cb0cc", door="#4f3322", shadow="#6a4a2a", quiet_l="#8c8578", quiet_sky="#8193b5", quiet_hi="#3a4d88",
    panel="#22397e", panel_line="#a9c0ea", stilt="#2a1a14",
    pylon="#5d4a40", inverter="#dcd6c8", ink="#22170f",
    plinth="#7a5638", plinth_side="#55391f", watch="#d9a43a", face="#f6eed6", liquid="#2aa58f",
    garage="#e9dcc0", garage_in="#2b2236", garage_roof="#8d3b24", wallbox="#2f3242", led="#4fe08a",
    car="#c0371f", car_win="#1c2c66", tyre="#141010",
    tree="#3b2a22", hp="#d4d8dc", fan="#3a3f4a", tank_fill="#e8572a",
    flow_e="#fff1a6", flow_h="#ff7a3a", casing="#1d1230",
    tag="#f6eed8", tag_unit="#5e4636", quiet="#2b2038",
    tab_on="#f5dc9b", tab_off="#26305e", tab_txt="#f4e8cc",
    exp="#5fe08f", imp="#ff6f5e", hero_txt="#f4e8cc", hero_mut="#b9c3dd",
    zone_on="#ffc98a", zone_off="#f4e8cc",
)

FULL = {"at": [50, 50], "width": "100%", "height": "100%"}

def r2(v): return round(v, 2)

def poly(points, cls=None, style=None, hidden=None):
    n = {"type": "polygon", **FULL, "points": [[r2(x), r2(y)] for x, y in points]}
    if cls: n["class"] = cls
    if style: n["style"] = style
    if hidden is not None: n["hidden"] = hidden
    return n

def line(points, cls=None, style=None, hidden=None):
    n = {"type": "line", **FULL, "points": [[r2(x), r2(y)] for x, y in points]}
    if cls: n["class"] = cls
    if style: n["style"] = style
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, cls=None, style=None, hidden=None):
    """box child of a shapes group (or of the scene) spanning x0..x1, y0..y1 in scene %."""
    w, h = x1 - x0, y1 - y0
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{max(1, round(w))}%", "height": f"{max(1, round(h))}%"}
    if cls: n["class"] = cls
    if style: n["style"] = style
    if hidden is not None: n["hidden"] = hidden
    return n

def dot(x, y, px, cls=None, style=None, hidden=None):
    n = {"type": "box", "at": [r2(x), r2(y)], "width": px, "height": px}
    if cls: n["class"] = cls
    if style: n["style"] = style
    if hidden is not None: n["hidden"] = hidden
    return n

def group(gid, children):
    assert len(children) <= _art.SHAPES_MAX, (gid, len(children))
    return {"type": "shapes", "id": gid, **FULL, "children": children}

# ---------------------------------------------------------------- flows
ARROW_PTS = {"r": [[0, 15], [50, 50], [0, 85]], "l": [[100, 15], [50, 50], [100, 85]],
             "d": [[15, 0], [50, 50], [85, 0]], "u": [[15, 100], [50, 50], [85, 100]]}

def steps(base, key):
    """class list whose stroke steps with power: thin <2 kW, medium 2..6, thick >6."""
    return [base, {"$": key, "ge": 2, "then": base + "_m"}, {"$": key, "gt": 6, "then": base + "_t"}]

def shorten(pts, end=True, start=False):
    pts = [list(p) for p in pts]
    def cut(a, b):  # move a towards b
        dx, dy = b[0] - a[0], b[1] - a[1]
        if dx: a[0] += 1.6 if dx > 0 else -1.6
        if dy: a[1] += 3.0 if dy > 0 else -3.0
    if end: cut(pts[-1], pts[-2])
    if start: cut(pts[0], pts[1])
    return pts

def flow(pts, key, core, hidden=None, head=None, tail=None, hid_head=None, hid_tail=None, mids=()):
    """casing + core line (both stepping with `key`) and arrowheads.
    head: direction of an arrow at the last point; tail: at the first point (for reverse flow)."""
    p = shorten(pts, end=bool(head), start=bool(tail))
    cas = line(p, steps("cas", key), hidden=hidden)
    cor = line(p, steps(core, key), hidden=hidden)
    heads = []
    if head:
        hh = hid_head if hid_head is not None else hidden
        heads.append({"type": "polygon", "at": [r2(pts[-1][0]), r2(pts[-1][1])], "class": steps("ah", key),
                      "points": ARROW_PTS[head], **({"hidden": hh} if hh is not None else {})})
    if tail:
        ht = hid_tail if hid_tail is not None else hidden
        heads.append({"type": "polygon", "at": [r2(pts[0][0]), r2(pts[0][1])], "class": steps("ah", key),
                      "points": ARROW_PTS[tail], **({"hidden": ht} if ht is not None else {})})
    for (mx, my, d, mh) in mids:   # direction arrow mid-segment (bidirectional flows)
        heads.append({"type": "polygon", "at": [mx, my], "class": steps("ah", key), "points": ARROW_PTS[d], "hidden": mh})
    return cas, cor, heads

def flow_classes(core_col, name):
    return {
        "cas": {"stroke_color": C["casing"], "stroke_width": 5},
        "cas_m": {"stroke_width": 8}, "cas_t": {"stroke_width": 12},
        name: {"stroke_color": core_col, "stroke_width": 2},
        name + "_m": {"stroke_width": 5}, name + "_t": {"stroke_width": 9},
        "ah": {"fill_color": core_col, "stroke_color": C["casing"], "stroke_width": 2, "width": 18, "height": 18},
        "ah_m": {"width": 24, "height": 24}, "ah_t": {"width": 28, "height": 28},
    }

# ---------------------------------------------------------------- tags (value first)
def tag(tid, x, y, parts, hidden=None):
    kids = []
    for i, (text, kind, *rest) in enumerate(parts):
        lab = {"type": "label", "class": "t_v" if kind == "v" else "t_u", "text": text}
        if rest and rest[0] is not None:
            lab["hidden"] = rest[0]
        if isinstance(text, dict) and "$" in text and "then" not in text:
            lab["id"] = f"{tid}_{i}"
        kids.append(lab)
    n = {"type": "row", "id": tid, "class": "tag", "at": [x, y], "gap": 3, "align": "center", "children": kids}
    if hidden is not None: n["hidden"] = hidden
    return n

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

# ---------------------------------------------------------------- common scene
def backdrop():
    sky_hi = {"type": "box", "at": [50, 17.5], "width": "100%", "height": "35%",
              "style": {"background_color": C["sky_top"], "gradient_to": C["sky_mid"], "gradient_direction": "to_bottom"}}
    sky_lo = {"type": "box", "at": [50, 47.5], "width": "100%", "height": "27%",
              "style": {"background_color": C["sky_mid"], "gradient_to": C["sky_low"], "gradient_direction": "to_bottom"}}
    ground = {"type": "box", "at": [50, 80], "width": "100%", "height": "40%",
              "style": {"background_color": C["ground_hi"], "gradient_to": C["ground_lo"], "gradient_direction": "to_bottom"}}
    return [sky_hi, sky_lo, ground]

def land():
    """distant rock, bare tree, long hard shadows: shared by both screens."""
    sh = "shd"
    return group("land", [
        # distant Cap de Creus rock on the far-left horizon
        poly([(0, 60), (0, 55), (2.5, 53.2), (5, 54.5), (6.5, 52.8), (9.5, 55.5), (11, 60)], style={"fill_color": C["rock"]}),
        poly([(6.5, 52.8), (9.5, 55.5), (11, 60), (8, 60)], style={"fill_color": C["rock_side"]}),
        # long shadows thrown to the right by a low sun on the left
        poly([(22, 86), (46, 86), (50, 83), (76, 90), (70, 95), (40, 95)], cls=sh),          # house
        poly([(66, 88), (94, 88), (100, 92), (100, 97), (80, 97)], cls=sh),                  # garage
        line([(96, 88), (100, 90.5)], cls="shd_l"),                                          # tree
        line([(1.5, 88), (12, 93)], cls="shd_l"), line([(8.5, 88), (19, 93)], cls="shd_l"),   # pylon legs
        # bare tree on the far right, its branch reaching over the garage
        poly([(95.3, 88), (97.6, 88), (97, 60), (96.9, 40), (96.6, 30), (96.1, 30), (96.1, 45), (95.9, 62)],
             style={"fill_color": C["tree"]}),
        poly([(96.4, 33), (88, 30.2), (80, 29.4), (76, 30.6), (80, 30.6), (88, 31.8), (96.4, 35.2)],
             style={"fill_color": C["tree"]}),
        poly([(96.6, 31), (99, 24), (99.4, 24.4), (97.2, 33)], style={"fill_color": C["tree"]}),
    ])

def house():
    """the house: same nodes, same place on both screens."""
    return group("house", [
        poly([(46, 46), (50, 43), (50, 83), (46, 86)], style={"fill_color": C["wall_side"]}),     # side face in shade
        poly([(34, 32), (38, 30.5), (52, 44.5), (48, 46)], style={"fill_color": C["roof_side"]}),
        rect(22, 46, 46, 86, style={"background_color": C["wall"]}),
        poly([(20, 46.5), (34, 32), (48, 46.5)], style={"fill_color": C["roof"]}),
        line([(22, 66), (46, 66)], style={"stroke_color": C["wall_side"], "stroke_width": 1}),     # storey line
        rect(42, 49, 45.5, 57, style={"background_color": C["window"], "border_color": C["ink"], "border_width": 1}),
        rect(42, 72, 45.5, 86, style={"background_color": C["door"]}),
    ])

# silhouettes of the other screen's devices (quiet, no labels)
def quiet_energy():
    q = "qt"; ql = "qt_l"
    return group("quiet", [
        poly([(23, 12), (45, 12), (43, 19), (25, 19)], cls="qt_hi"),                         # solar array
        line([(27, 19), (27, 39)], cls=ql), line([(34, 19), (34, 32)], cls=ql), line([(41, 19), (41, 39)], cls=ql),
        rect(17.5, 55, 22, 65, cls=q),                                                  # inverter
        rect(2.5, 30, 9.5, 40, cls=q),                                                  # pylon body
        line([(3, 40), (1.5, 88)], cls=ql), line([(5, 40), (4, 88)], cls=ql),
        line([(7, 40), (6.2, 88)], cls=ql), line([(9, 40), (8.5, 88)], cls=ql),
        rect(13.5, 82, 20.5, 88, cls=q),                                                    # battery plinth
        rect(13.5, 74, 20.5, 82, cls=q, style={"border_radius": 8}),                    # soft battery
        rect(66, 58, 94, 88, cls=q),                                                    # garage
        rect(66.5, 70, 69, 77, cls=q),                                                  # wallbox
        poly([(71.6, 85), (71.6, 79.5), (74, 77.6), (76.5, 72.6), (85, 72.6), (87.6, 77.4), (89.4, 78.6), (89.4, 85)],
             cls="qt_car", hidden={"$": "ev_present", "eq": 0}),                         # car, when present
    ])

def quiet_heat():
    q = "qt"
    return group("quiet", [
        rect(56, 78, 64, 88, cls=q),                                                    # heat pump
        poly([(80, 30.5), (82, 29.6), (86, 29.4), (89, 30.4), (89.5, 44), (88, 47), (86.5, 51),
              (85.5, 47), (81, 46), (80.4, 40)], cls="qt_sky"),                                # soft hot-water tank
    ])

def header(active):
    tabs = {"type": "row", "gap": "2mm", "align": "center", "children": [
        {"type": "button", "id": "tab_energy", "class": "tab_on" if active == "energy" else "tab",
         "text": "Energy", "height": "7mm", "width": 62, "on": {"tap": "tab.energy"}},
        {"type": "button", "id": "tab_heat", "class": "tab_on" if active == "heat" else "tab",
         "text": "Heat pump", "height": "7mm", "width": 84, "on": {"tap": "tab.heatpump"}},
    ]}
    return {"type": "row", "id": "head", "width": "fill", "height": 56, "align": "center", "gap": "2mm",
            "style": {"background_color": C["head"], "padding": 4},
            "children": [tabs, {"type": "spacer", "width": "fill"}]}

def common_classes(core_col, flowname):
    cl = {
        "tab": {"background_color": C["tab_off"], "color": C["tab_txt"], "font": "label", "border_radius": 6,
                "padding": 4, "while": [{"state": "pressed", "background_color": "#3b4785"}]},
        "tab_on": {"background_color": C["tab_on"], "color": C["head"], "font": "label", "border_radius": 6,
                   "padding": 4, "while": [{"state": "pressed", "background_color": "#e2c37a"}]},
        "tag": {"background_color": C["tag"], "border_radius": 4, "padding": 3,
                "border_color": C["ink"], "border_width": 1},
        "t_v": {"font": "label", "color": C["ink"], "text_align": "end"},
        "t_u": {"font": "caption", "color": C["tag_unit"]},
        "shd": {"fill_color": C["shadow"]},
        "shd_l": {"stroke_color": C["shadow"], "stroke_width": 2},
        "qt": {"background_color": C["quiet"], "opacity": 26},
        "qt_l": {"stroke_color": C["quiet_l"], "stroke_width": 1},
        "qt_sky": {"fill_color": C["quiet_sky"]}, "qt_car": {"fill_color": "#5a4a52"}, "qt_hi": {"fill_color": C["quiet_hi"]},
        
    }
    cl.update(flow_classes(core_col, flowname))
    return cl

# ---------------------------------------------------------------- energy screen
def energy_devices():
    return group("devices", [
        # solar array on spindly stilts above the roof
        line([(27, 19), (27, 39)], style={"stroke_color": C["stilt"], "stroke_width": 1}),
        line([(34, 19), (34, 32)], style={"stroke_color": C["stilt"], "stroke_width": 1}),
        line([(41, 19), (41, 39)], style={"stroke_color": C["stilt"], "stroke_width": 1}),
        poly([(23, 12), (45, 12), (43, 19), (25, 19)], style={"fill_color": C["panel"], "stroke_color": C["ink"], "stroke_width": 1}),
        line([(30.3, 12), (30, 19)], style={"stroke_color": C["panel_line"], "stroke_width": 1}),
        line([(37.6, 12), (37.6, 19)], style={"stroke_color": C["panel_line"], "stroke_width": 1}),
        line([(24, 15.5), (44, 15.5)], style={"stroke_color": C["panel_line"], "stroke_width": 1}),
        # inverter on the house's left wall
        rect(17.5, 55, 22, 65, style={"background_color": C["inverter"], "border_color": C["ink"], "border_width": 1, "border_radius": 2}),
        dot(19.75, 58, 6, style={"background_color": C["led"], "border_radius": 3}),
        # grid: a transformer carried on impossibly long elephant legs
        line([(3, 40), (2.3, 64), (1.5, 88)], style={"stroke_color": C["stilt"], "stroke_width": 2}),
        line([(5, 40), (4.6, 64), (4, 88)], style={"stroke_color": C["stilt"], "stroke_width": 2}),
        line([(7, 40), (6.8, 64), (6.2, 88)], style={"stroke_color": C["stilt"], "stroke_width": 2}),
        line([(9, 40), (9.2, 64), (8.5, 88)], style={"stroke_color": C["stilt"], "stroke_width": 2}),
        rect(2.5, 30, 9.5, 40, style={"background_color": C["pylon"], "border_color": C["ink"], "border_width": 1, "border_radius": 3}),
        poly([(4, 30), (6, 22), (8, 30)], style={"fill_color": C["pylon"]}),     # obelisk insulator
        # battery plinth (the brown block of The Persistence of Memory)
        rect(13.5, 82, 20.5, 88, style={"background_color": C["plinth"]}),
        poly([(20.5, 82), (22, 80.8), (22, 86.8), (20.5, 88)], style={"fill_color": C["plinth_side"]}),
        # the soft battery melting over the plinth's left edge
        poly([(15, 80.2), (13.6, 81), (12.7, 83.5), (12.5, 87.5), (12.9, 90), (13.5, 88), (13.8, 84.6), (15.2, 82.4)],
             style={"fill_color": C["watch"]}),
        dot(12.9, 91.4, 6, style={"background_color": C["watch"], "border_radius": 3}),
        # garage with its wallbox
        rect(65, 58, 95, 62, style={"background_color": C["garage_roof"]}),
        rect(66, 62, 94, 88, style={"background_color": C["garage"]}),
        rect(70, 65, 91, 88, style={"background_color": C["garage_in"]}),
        rect(66.6, 70, 69.2, 77, style={"background_color": C["wallbox"], "border_radius": 2}),
        dot(67.9, 72, 5, style={"background_color": C["led"], "border_radius": 3},
            hidden={"expr": "ev_present * ev_plugged < 1"}),
        # empty bay outline
        rect(72, 72, 89, 87, style={"border_color": C["tag"], "border_width": 1, "border_radius": 3},
             hidden={"$": "ev_present", "eq": 1}),
    ])


def energy_car():
    car = group("car", [
        poly([(71.6, 85), (71.6, 79.5), (74, 77.6), (76.5, 72.6), (85, 72.6), (87.6, 77.4), (89.4, 78.6), (89.4, 85)],
             style={"fill_color": C["car"]}),
        poly([(77.4, 73.8), (80.6, 73.8), (80.6, 77.4), (75.6, 77.4)], style={"fill_color": C["car_win"]}),
        poly([(81.4, 73.8), (84.4, 73.8), (86.4, 77.4), (81.4, 77.4)], style={"fill_color": C["car_win"]}),
        dot(75.4, 85.3, 15, style={"background_color": C["tyre"], "border_radius": 8}),
        dot(85.6, 85.3, 15, style={"background_color": C["tyre"], "border_radius": 8}),
        # charge cable, only while plugged in
        line([(68.4, 77), (69.2, 83), (70.6, 84), (71.6, 81)], style={"stroke_color": "#111111", "stroke_width": 2},
             hidden={"expr": "ev_plugged < 1"}),
    ])
    car["hidden"] = {"$": "ev_present", "eq": 0}
    return car


def energy_flows(vehicle_charging_hidden):
    flow_lines = []
    heads = []
    # PV -> inverter
    casing, core, arrow_heads = flow([(23, 15.5), (19.75, 15.5), (19.75, 55)], "pv_kw", "fe", head="d",
                                     hidden={"expr": "pv_kw < 0.05"})
    flow_lines += [casing, core]; heads += arrow_heads
    # grid <-> inverter (tail arrow = export to the pylon, head = import)
    casing, core, arrow_heads = flow([(9.5, 35), (13, 35), (13, 60), (17.5, 60)], "grid_kw", "fe", hidden={"expr": "grid_kw < 0.05"},
                                     mids=[(13, 48.5, "d", {"expr": "grid_kw * (grid_dir > 0) < 0.05"}),
                                           (13, 46.5, "u", {"expr": "grid_kw * (grid_dir < 0) < 0.05"})])
    flow_lines += [casing, core]; heads += arrow_heads
    # inverter <-> battery (head into battery = charging)
    casing, core, arrow_heads = flow([(19, 65), (19, 74)], "bat_kw", "fe", hidden={"expr": "bat_kw < 0.05"},
                                     mids=[(19, 71, "d", {"expr": "bat_kw * (bat_dir > 0) < 0.05"}),
                                           (19, 68, "u", {"expr": "bat_kw * (bat_dir < 0) < 0.05"})])
    flow_lines += [casing, core]; heads += arrow_heads
    # house -> wallbox, only while charging
    casing, core, arrow_heads = flow([(50, 74), (66.6, 74)], "ev_kw", "fe", head="r", hidden=vehicle_charging_hidden)
    flow_lines += [casing, core]; heads += arrow_heads
    return group("flows", flow_lines + heads)


def energy_battery():
    # battery liquid: a soft watch face with its level as the liquid inside
    return {"type": "box", "id": "bat", "at": [17, 78], "width": "7%", "height": "8%",
            "style": {"background_color": C["face"], "border_color": C["watch"], "border_width": 3,
                      "border_radius": 9, "padding": 0},
            "children": [{"type": "box", "id": "bat_liq", "width": "100%",
                          "height": {"expr": "clamp(bat_pct, 4, 100) * 1%"},
                          "at": {"x": 50, "y": {"expr": "100 - clamp(bat_pct, 4, 100) / 2"}},
                          "style": {"background_color": C["liquid"], "border_radius": 6}}]}


def energy_tags(vehicle_charging_hidden):
    return [
        tag("tg_pv", 54, 15.5, [(num("pv_kw", 0, 99.9), "v"), ("kW solar", "u")]),
        tag("tg_inv", 35, 61, [(num("inv_kw", 0, 99.9), "v"), ("kW inverter", "u")]),
        tag("tg_bat", 15, 94.5, [(num("bat_pct", 0, 100, 1), "v"), ("%", "u"), (num("bat_kw", 0, 99.9), "v"), ("kW", "u")]),
        tag("tg_home", 32, 76, [(num("home_kw", 0, 99.9), "v"), ("kW home", "u")]),
        tag("tg_ev", 80, 52, [
            (num("ev_kw", 0, 22), "v", vehicle_charging_hidden),
            ("kW ·", "u", vehicle_charging_hidden),
            (num("ev_soc", 0, 100, 1), "v"), ("%", "u"),
            ("charging", "u", vehicle_charging_hidden),
            ("plugged in", "u", {"expr": "ev_plugged - ev_kw * 100 < 0.5"}),
            ("not plugged", "u", {"expr": "ev_present - ev_plugged < 0.5"}),
        ], hidden={"$": "ev_present", "eq": 0}),
        {"type": "label", "id": "nocar", "class": "t_u", "at": [80.5, 79.5], "text": "No car",
         "style": {"color": C["tag"]}, "hidden": {"$": "ev_present", "eq": 1}},
    ]


def energy_hero():
    return {"type": "row", "id": "hero", "gap": 4, "align": "center", "children": [
        {"type": "col", "gap": 0, "align": "end", "children": [
            {"type": "label", "id": "hero_w", "class": ["hero_w", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}],
             "text": {"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}},
            {"type": "label", "id": "hero_s", "class": "hero_s",
             "text": {"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}}]},
        {"type": "label", "id": "hero_v", "class": ["hero_v", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}],
         "text": num("grid_kw", 0, 99.9)},
        {"type": "label", "class": ["hero_w", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}], "text": "kW"},
    ]}


def energy():
    vehicle_charging_hidden = {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}
    devices = energy_devices()
    car = energy_car()
    flows = energy_flows(vehicle_charging_hidden)
    battery = energy_battery()
    tags = energy_tags(vehicle_charging_hidden)
    hero = energy_hero()
    head = header("energy")
    head["children"].append(hero)

    classes = common_classes(C["flow_e"], "fe")
    classes.update({
        "hero_w": {"font": "body"}, "hero_s": {"font": "caption", "color": C["hero_mut"]},
        "hero_v": {"font": "numeral", "text_align": "end"},
        "exp": {"color": C["exp"]}, "imp": {"color": C["imp"]},
    })
    scene = {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
             "children": backdrop() + [land(), quiet_heat(), house(), devices, flows, battery, car] + tags}
    return {"lumilang": 1, "id": "dali_energy", "classes": classes,
            "root": {"type": "col", "width": "fill", "height": "fill", "gap": 0, "padding": 0,
                     "style": {"background_color": C["head"]}, "children": [head, scene]}}

# ---------------------------------------------------------------- heat pump screen
def heatpump():
    zones = group("zones", [
        rect(22, 46, 46, 66, cls=["zone", {"$": "z2_on", "eq": 1, "then": "zone_on"}]),
        rect(22, 66, 46, 86, cls=["zone", {"$": "z1_on", "eq": 1, "then": "zone_on"}]),
        line([(22, 66), (46, 66)], style={"stroke_color": C["wall_side"], "stroke_width": 1}),
        rect(42, 49, 45.5, 57, style={"background_color": C["window"], "border_color": C["ink"], "border_width": 1}),
        rect(42, 72, 45.5, 86, style={"background_color": C["door"]}),
    ])
    devices = group("devices", [
        # heat pump outdoor unit on the plain, with its crisp shadow
        poly([(64, 88), (56, 88), (60, 91), (74, 93)], cls="shd"),
        rect(56, 78, 64, 88, style={"background_color": C["hp"], "border_color": C["ink"], "border_width": 1, "border_radius": 2}),
        dot(60, 83, 20, style={"background_color": C["fan"], "border_radius": 10, "border_color": C["ink"], "border_width": 1}),
        dot(60, 83, 6, style={"background_color": C["hp"], "border_radius": 3}),
        # the soft hot-water tank draped over the bare branch: back flap over the branch
        poly([(81, 30.5), (83, 27.6), (87, 27.4), (89, 29.6), (88.8, 31), (81, 31)], style={"fill_color": "#b9b2a6"}),
        # drip melting off the tank's bottom
        poly([(80.8, 44), (89.2, 44), (88.9, 46.8), (87.6, 48.6), (86.8, 51.5), (86.3, 53.5), (85.7, 51), (84.6, 48.6), (82, 47.6), (80.9, 46.2)],
             style={"fill_color": C["tank_fill"]}),
        dot(86.4, 55.2, 6, style={"background_color": C["tank_fill"], "border_radius": 3}),
    ])
    tank = {"type": "box", "id": "tank", "at": [85, 38.6], "width": "9%", "height": "16%",
            "style": {"background_color": "#ece7dc", "border_color": C["ink"], "border_width": 1,
                      "border_radius": 12, "padding": 0},
            "children": [{"type": "box", "id": "tank_liq", "width": "100%",
                          "height": {"expr": "clamp((dhw_t - 20) * 1.6, 6, 100) * 1%"},
                          "at": {"x": 50, "y": {"expr": "100 - clamp((dhw_t - 20) * 1.6, 6, 100) / 2"}},
                          "style": {"background_color": C["tank_fill"], "border_radius": 10}}]}
    branch_front = group("branch", [
        poly([(96.4, 33), (88, 30.2), (80, 29.4), (76, 30.6), (80, 30.6), (88, 31.8), (96.4, 35.2)],
             style={"fill_color": C["tree"]}),
    ])
    fl, heads = [], []
    a, b, h = flow([(56, 84), (50, 84)], "hp_kw", "fh", head="l", hidden={"expr": "hp_on * z1_on < 1"})
    fl += [a, b]; heads += h
    a, b, h = flow([(58, 78), (58, 56), (50, 56)], "hp_kw", "fh", head="l", hidden={"expr": "hp_on * z2_on < 1"})
    fl += [a, b]; heads += h
    a, b, h = flow([(62, 78), (62, 40), (80.5, 40)], "hp_kw", "fh", head="r", hidden={"expr": "hp_on * dhw_on < 1"})
    fl += [a, b]; heads += h
    flows = group("flows", fl + heads)

    tags = [
        tag("tg_z2", 30.5, 56, [(num("z2_sp", 5, 35), "v"), ("° set", "u")]),
        tag("tg_z1", 30.5, 76, [(num("z1_sp", 5, 35), "v"), ("° set", "u")]),
        tag("tg_hp", 60, 94.5, [(num("hp_kw", 0, 99.9), "v", {"$": "hp_on", "eq": 0}),
                                ("kW heat pump", "u", {"$": "hp_on", "eq": 0}),
                                ("heat pump off", "u", {"$": "hp_on", "eq": 1})]),
        tag("tg_dhw", 71, 29, [(num("dhw_t", 0, 99, 1), "v"), ("° hot water", "u")]),
    ]

    def zone_hero(zid, key, name):
        return {"type": "row", "gap": 3, "align": "center", "children": [
            {"type": "col", "gap": 0, "align": "end", "children": [
                {"type": "label", "class": "hero_s", "text": "Zone"},
                {"type": "label", "class": "hero_w", "text": name}]},
            {"type": "label", "id": zid, "class": "hero_v", "text": num(key, 0, 99.9)},
            {"type": "label", "class": "hero_w", "text": "°"}]}
    hero = {"type": "row", "id": "hero", "gap": 4, "align": "center",
            "children": [zone_hero("hero_z1", "z1_t", "1"), zone_hero("hero_z2", "z2_t", "2")]}
    head = header("heat")
    head["children"].append(hero)

    classes = common_classes(C["flow_h"], "fh")
    classes.update({
        "hero_w": {"font": "body", "color": C["hero_txt"]}, "hero_s": {"font": "caption", "color": C["hero_mut"]},
        "hero_v": {"font": "numeral", "color": C["hero_txt"], "text_align": "end"},
        "zone": {"background_color": C["zone_off"]}, "zone_on": {"background_color": C["zone_on"]},
    })
    scene = {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
             "children": backdrop() + [land(), quiet_energy(), house(), zones, devices, flows, tank, branch_front] + tags}
    return {"lumilang": 1, "id": "dali_heatpump", "classes": classes,
            "root": {"type": "col", "width": "fill", "height": "fill", "gap": 0, "padding": 0,
                     "style": {"background_color": C["head"]}, "children": [head, scene]}}

def prune(doc):
    used = set()
    def walk(n):
        if isinstance(n, dict):
            c = n.get("class")
            for x in (c if isinstance(c, list) else [c]):
                if isinstance(x, str): used.add(x)
                elif isinstance(x, dict):
                    for k in ("then", "else"):
                        if k in x: used.add(x[k])
            for v in n.values(): walk(v)
        elif isinstance(n, list):
            for v in n: walk(v)
    walk(doc["root"])
    doc["classes"] = {k: v for k, v in doc["classes"].items() if k in used}
    return doc


def walk(n, fn):
    if isinstance(n, dict):
        fn(n)
        for v in n.values(): walk(v, fn)
    elif isinstance(n, list):
        for v in n: walk(v, fn)

def rename_classes(node, mapping):
    def fn(n):
        c = n.get("class")
        if c is None: return
        lst = c if isinstance(c, list) else [c]
        out = []
        for x in lst:
            if isinstance(x, str): out.append(mapping.get(x, x))
            else:
                x = dict(x)
                for k in ("then", "else"):
                    if k in x: x[k] = mapping.get(x[k], x[k])
                out.append(x)
        n["class"] = out if isinstance(c, list) else out[0]
    walk(node, fn)

def by_id(children, i):
    return next(c for c in children if c.get("id") == i)

def view_box(vid, kids, show_when):
    return {"type": "box", "id": vid, "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
            "hidden": {"$": "view", "ne": show_when}, "children": kids}

def merged():
    e, h = energy(), heatpump()
    hmap = {"ah": "ahh", "ah_m": "ahh_m", "ah_t": "ahh_t", "hero_w": "hz_w", "hero_v": "hz_v"}
    rename_classes(h["root"], hmap)
    hcl = {hmap.get(k, k): v for k, v in h["classes"].items()}
    classes = dict(hcl); classes.update(e["classes"])

    ehead, escene = e["root"]["children"]
    hhead, hscene = h["root"]["children"]
    ek, hk = escene["children"], hscene["children"]

    # header: one tab row whose look follows `view`, both heroes, one shown per view
    tabs = ehead["children"][0]
    te, th = tabs["children"]
    te["class"] = ["tab", {"$": "view", "eq": 0, "then": "tab_on"}]
    th["class"] = ["tab", {"$": "view", "eq": 1, "then": "tab_on"}]
    te["on"] = {"tap": {"set": {"view": 0}}}
    th["on"] = {"tap": {"set": {"view": 1}}}
    ehero = ehead["children"][2]; ehero["id"] = "hero_e"; ehero["hidden"] = {"$": "view", "ne": 0}
    hhero = hhead["children"][2]; hhero["id"] = "hero_h"; hhero["hidden"] = {"$": "view", "ne": 1}
    ehead["children"] = [tabs, ehead["children"][1], ehero, hhero]

    q_heat = by_id(ek, "quiet"); q_heat["id"] = "q_heat"; q_heat["hidden"] = {"$": "view", "ne": 0}
    q_en = by_id(hk, "quiet"); q_en["id"] = "q_energy"; q_en["hidden"] = {"$": "view", "ne": 1}
    common = ek[:3] + [by_id(ek, "land")]
    house = by_id(ek, "house")
    e_parts = [n for n in ek[3:] if n.get("id") not in ("land", "house", "q_heat", "q_energy")]
    h_parts = [n for n in hk[3:] if n.get("id") not in ("land", "house", "q_heat", "q_energy")]
    for n in h_parts:
        if n.get("id") in ("devices", "flows"): n["id"] = "h_" + n["id"]
    scene = dict(escene)
    scene["children"] = common + [q_heat, q_en, house,
                                  view_box("v_energy", e_parts, 0), view_box("v_heat", h_parts, 1)]
    doc = {"lumilang": 1, "id": "dali_house", "classes": classes,
           "root": {**e["root"], "children": [ehead, scene]}}
    def lean(n):  # shapes children default to the group's box: drop the repeated full-box geometry
        if n.get("type") == "shapes":
            for c in n["children"]:
                if c.get("type") in ("polygon", "line") and c.get("at") == [50, 50] \
                        and c.get("width") == "100%" and c.get("height") == "100%":
                    del c["at"], c["width"], c["height"]
    walk(doc["root"], lean)
    return prune(doc)


__name__ == "__main__" and sys.exit(_art.house(__file__, merged))
