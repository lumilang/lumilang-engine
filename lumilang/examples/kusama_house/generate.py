#!/usr/bin/env python3
"""Generate kusama_house.lumi.json - Kusama: polka dots over every surface."""
import random
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


BOARDS = {"base": (480, 320, 1.0), "wide": (800, 480, 1.6)}

def r2(v): return round(v, 2)

CLASSES = {
    # paint
    "rd": {"border-radius": 255},
    "c_bg": {"background-color": "bg"},
    "c_fg": {"background-color": "fg"},
    "c_red": {"background-color": "danger"},
    "c_yel": {"background-color": "light"},
    "c_net": {"background-color": "surface-3"},
    "c_net2": {"background-color": "outline"},
    "c_glint": {"background-color": "warn"},
    "c_blue": {"background-color": "cool"},
    "c_grass": {"background-color": "grass"},
    "c_shade": {"background-color": "shade"},
    "c_q": {"background-color": "surface-3"},       # quiet silhouette body
    "c_qd": {"background-color": "surface-2"},      # quiet silhouette dots
    "p_red": {"fill-color": "danger"},
    "p_yel": {"fill-color": "light", "stroke-color": "bg", "stroke-width": 2},
    "p_heat": {"fill-color": "danger", "stroke-color": "fg", "stroke-width": 2},
    "l_halo": {"stroke-color": "bg"},
    "l_yel": {"stroke-color": "light"},
    "l_red": {"stroke-color": "danger"},
    "l_halo_h": {"stroke-color": "fg"},
    "l_cable": {"stroke-color": "bg", "stroke-width": 3},
    "l_wire": {"stroke-color": "outline", "stroke-width": 1},
    "l_lead": {"stroke-color": "fg", "stroke-width": 1},
    # text
    "plate": {"background-color": "bg", "border-color": "light", "border-width": 1,
              "border-radius": "2mm", "padding": "0.7mm"},
    "plate_h": {"background-color": "bg", "border-color": "danger", "border-width": 1,
                "border-radius": "2mm", "padding": "0.7mm"},
    "val": {"font": "label", "color": "fg"},
    "cap": {"font": "caption", "color": "muted"},
    "hnum": {"font": "numeral", "color": "on-accent"},
    "htit": {"font": "title", "color": "on-accent"},
    "hcap": {"font": "caption", "color": "on-accent"},
    "hval": {"font": "label", "color": "on-accent"},
    "hero_ok": {"background-color": "ok", "border-radius": "4mm"},
    "hero_bad": {"background-color": "danger", "border-radius": "4mm"},
    "zone": {"background-color": "light", "border-radius": "4mm"},
    "tab": {"background-color": "bg", "border-color": "fg", "border-width": 2, "border-radius": "4mm",
            "while": [{"state": "pressed", "background-color": "light"}]},
    "tab_on": {"background-color": "light", "border-color": "light"},
    "tabt": {"font": "body", "color": "fg"},
    "tabt_on": {"color": "on-accent"},
}

def dev(v, cls, q="c_q"):
    """A device colour in its own view, a quiet silhouette in the other one."""
    return {"$": "view", "eq": v, "then": cls, "else": q}

def dot(x, y, d, cls, **kw):
    n = {"type": "box", "at": [r2(x), r2(y)], "width": max(1, round(d)), "height": max(1, round(d)),
         "class": ["rd", cls] if isinstance(cls, (str, dict)) else ["rd", *cls]}
    n.update(kw)
    return n

def rect(x0, y0, x1, y1, cls, radius=None, **kw):
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{max(1, round(x1 - x0))}%", "height": f"{max(1, round(y1 - y0))}%", "class": cls}
    if radius: n["class"] = ["rd", cls]
    n.update(kw)
    return n

def shapes(sid, ch, **kw):
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    n.update(kw)
    return n

def chunked(prefix, ch, **kw):
    """Shapes groups of at most CHUNK children."""
    return [shapes(f"{prefix}{i // CHUNK}", ch[i:i + CHUNK], **kw) for i in range(0, len(ch), CHUNK)]

CHUNK = _art.SHAPES_MAX

# ----------------------------------------------------------------- geometry (percent)
GROUND = 86
HOUSE = (19, 42, 63, GROUND)      # walls
FLOOR = 64                        # slab between zone 2 (upper) and zone 1 (ground)
ROOF = [(15, 42), (67, 42), (58, 24.5), (24, 24.5)]
PANELS = [(28, 27.5, 39, 39.5), (42, 27.5, 53, 39.5)]
INV = (64.4, 47, 69, 58)
BAT = (64.4, 66, 69, GROUND)
GAR_ROOF = (70, 48, 100, 53)
GAR = (71, 53, 100, GROUND)
WBOX = (75, 57, 78.5, 68)
CAR = (80.5, 68, 99.5, GROUND)
POLE_X = 3
PUMP = (5.5, 69, 18.5, GROUND)
TANK = (57, 68, 61.5, 85)

def in_any(x, y, boxes):
    return any(a <= x <= c and b <= y <= d for a, b, c, d in boxes)

def art_sky(tag, width, height, scale, board_px, dice):
    """An infinity net of small loops, with a few mirror-room glints."""
    net = []
    spacing = 17 * scale
    covered = [(HOUSE[0] - 1, HOUSE[1] - 1, HOUSE[2] + 1, 100), (14, 23.5, 68, 43),
               (GAR_ROOF[0] - 1, GAR_ROOF[1] - 1, 100, 100), (63.5, 46, 70, 100)]
    row = 0
    y = spacing / 2
    while y < GROUND / 100 * height - 2:
        x = (spacing / 2 if row % 2 else 0) + 2
        while x < width:
            X, Y = x / width * 100, y / height * 100
            if not in_any(X, Y, covered):
                diameter = board_px(dice.choice((6, 7, 7, 8)))
                net.append(dot(X, Y, diameter, "c_net"))
                net.append(dot(X, Y, diameter - board_px(3), "c_bg"))
            x += spacing
        y += spacing * 0.87
        row += 1
    glints = []
    for _ in range(26):
        X, Y = dice.uniform(1, 99), dice.uniform(2, 80)
        if not in_any(X, Y, covered):
            glints.append(dot(X, Y, board_px(dice.choice((2, 3, 3, 4))), dice.choice(("c_glint", "c_fg", "c_yel"))))
    return chunked(f"{tag}_net", net + glints)

def art_ground(tag, board_px, percent_of_width, percent_of_height):
    """Red with white polka dots."""
    gnd = [rect(0, GROUND, 100, 100, "c_red")]
    dot_rows = [GROUND + percent_of_height(11), GROUND + percent_of_height(31)]
    for row_index, row_y in enumerate(dot_rows):
        dot_index = 0
        x = percent_of_width(9) if row_index % 2 else percent_of_width(20)
        while x < 100:
            gnd.append(dot(x, row_y, board_px(9 if (dot_index + row_index) % 3 else 6), "c_fg"))
            x += percent_of_width(23); dot_index += 1
    return chunked(f"{tag}_gnd", gnd)

def art_pole(tag, board_px, percent_of_width, percent_of_height):
    """The grid pole: a column of red and white dots, white insulators on a crossbar."""
    pole = [rect(POLE_X - percent_of_width(1.5), 34, POLE_X + percent_of_width(1.5), GROUND, dev(0, "c_bg", "c_q"))]
    y = 36.5
    dot_index = 0
    while y < GROUND - 1:
        pole.append(dot(POLE_X, y, board_px(10), dev(0, "c_red" if dot_index % 2 == 0 else "c_fg", "c_q" if dot_index % 2 == 0 else "c_qd")))
        y += percent_of_height(11); dot_index += 1
    pole.append(rect(POLE_X - percent_of_width(12), 33.5, POLE_X + percent_of_width(12), 33.5 + percent_of_height(4), dev(0, "c_fg", "c_q")))
    for dx in (-10, 0, 10):
        pole.append(dot(POLE_X + percent_of_width(dx), 32.5, board_px(7), dev(0, "c_yel", "c_qd")))
    pole.append({"type": "line", "points": [[0, 31], [r2(POLE_X + percent_of_width(10)), 32.5]], "class": "l_wire"})
    return chunked(f"{tag}_pole", pole)

def art_house(tag, board_px, percent_of_height, dice):
    """White walls covered in coloured stickers (an obliterated room)."""
    x0, y0, x1, y1 = HOUSE
    house = [rect(x0, y0, x1, y1, "c_fg"),
             rect(x0, FLOOR - percent_of_height(1.5), x1, FLOOR + percent_of_height(1.5), "c_bg")]
    sticker_free = [(29, 46, 45, 59), (21, 68, 55, 80)]          # reading zones stay calm
    cols = ("c_red", "c_yel", "c_blue", "c_red", "c_grass", "c_shade")
    for _ in range(230):
        X, Y = dice.uniform(x0 + 0.8, x1 - 0.8), dice.uniform(y0 + 1, y1 - 1)
        if abs(Y - FLOOR) < 2.5 or in_any(X, Y, sticker_free):
            continue
        house.append(dot(X, Y, board_px(dice.choice((4, 5, 6, 8, 10))), dice.choice(cols)))
    return chunked(f"{tag}_house", house)

def art_roof(tag, board_px, percent_of_width):
    """Red with white dots, two black solar panels freckled with yellow cells."""
    roof = [{"type": "polygon", "points": [[r2(a), r2(b)] for a, b in ROOF], "class": "p_red"}]
    for j, yy in enumerate((27.3, 33.3, 39.3)):
        x = 20 + j * 2.4 + (0 if j % 2 else 1.6)
        while x < 64:
            lo = 24 - (yy - 24.5) * 9 / 17.5 + 1.5
            hi = 58 + (yy - 24.5) * 9 / 17.5 - 1.5
            if lo < x < hi and not in_any(x, yy, [(p[0] - 1, p[1] - 1, p[2] + 1, p[3] + 1) for p in PANELS]):
                roof.append(dot(x, yy, board_px(5), "c_fg"))
            x += percent_of_width(13)
    for (a, b, c, d) in PANELS:
        roof.append(rect(a, b, c, d, dev(0, "c_bg", "c_q")))
        for i in range(4):
            for j in range(3):
                roof.append(dot(a + (c - a) * (i + 0.5) / 4, b + (d - b) * (j + 0.5) / 3, board_px(7),
                                dev(0, "c_yel", "c_qd")))
    return chunked(f"{tag}_roof", roof)

def art_garage(tag, board_px, percent_of_width):
    """A red dotted roof slab over a white back wall with red dots."""
    gar = [rect(*GAR, "c_fg"), rect(*GAR_ROOF, "c_red")]
    for j, yy in enumerate((GAR[1] + 4, GAR[1] + 12, GAR[1] + 20, GAR[1] + 28)):
        x = GAR[0] + 2 + (2.2 if j % 2 else 0)
        while x < 99.5:
            if not in_any(x, yy, [(WBOX[0] - 1.5, WBOX[1] - 2, WBOX[2] + 1.5, WBOX[3] + 2)]):
                gar.append(dot(x, yy, board_px(6), "c_red"))
            x += 4.4
    x = GAR_ROOF[0] + 1.6
    while x < 100:
        gar.append(dot(x, (GAR_ROOF[1] + GAR_ROOF[3]) / 2, board_px(7), "c_fg"))
        x += percent_of_width(16)
    return chunked(f"{tag}_gar", gar)

def art_devices(tag, board_px, percent_of_width, percent_of_height):
    """Inverter: a black cabinet with a white net; battery: a red capsule that fills yellow; wallbox."""
    a, b, c, d = INV
    inv = [rect(a, b, c, d, dev(0, "c_bg", "c_q"), radius=True)]
    for i in range(2):
        for j in range(3):
            inv.append(dot(a + (c - a) * (i + 0.5) / 2, b + (d - b) * (j + 0.5) / 3, board_px(6), dev(0, "c_fg", "c_qd")))
    a, b, c, d = BAT
    battery_height = d - b - percent_of_height(8)
    inv += [rect(a, b, c, d, dev(0, "c_red", "c_q"), radius=True),
            rect(a + percent_of_width(4), b + percent_of_height(4), c - percent_of_width(4), d - percent_of_height(4), dev(0, "c_bg", "c_qd"), radius=True),
            {"type": "box", "class": ["rd", dev(0, "c_yel", "c_q")],
             "at": [r2((a + c) / 2), {"expr": f"{r2(d - percent_of_height(4))} - bat_pct * {r2(battery_height / 200)}"}],
             "width": f"{round(c - a - percent_of_width(8))}%" if c - a - percent_of_width(8) >= 1 else 1,
             "height": {"expr": f"bat_pct * {r2(battery_height / 100)} * 1%"}}]
    for j in range(4):
        inv.append(dot((a + c) / 2, d - percent_of_height(4) - battery_height * (j + 0.5) / 4, board_px(5), dev(0, "c_bg", "c_q"),
                       hidden={"expr": f"bat_pct < {(j + 0.5) * 25}"}))
    # wallbox: a yellow capsule with a black dot face
    a, b, c, d = WBOX
    inv += [rect(a, b, c, d, dev(0, "c_yel", "c_q"), radius=True),
            dot((a + c) / 2, b + (d - b) * 0.35, board_px(8), dev(0, "c_bg", "c_qd")),
            dot((a + c) / 2, b + (d - b) * 0.72, board_px(4), dev(0, "c_bg", "c_qd"))]
    return chunked(f"{tag}_dev", inv)

def art_pump(tag, board_px, percent_of_width):
    """The heat pump: a dotted pumpkin."""
    a, b, c, d = PUMP
    cx = (a + c) / 2
    pump = [rect(a, b + 2, c, d, dev(1, "c_bg", "c_q"), radius=True)]
    lobes = [(-0.36, 0.78), (-0.2, 0.92), (0, 1.0), (0.2, 0.92), (0.36, 0.78)]
    lw = (c - a) * 0.3
    for off, hh in sorted(lobes, key=lambda t: abs(t[0]), reverse=True):
        lx = cx + off * (c - a)
        top = d - (d - b - 2) * hh
        pump.append(rect(lx - lw / 2, top, lx + lw / 2, d - 0.4, dev(1, "c_yel", "c_q"), radius=True))
    for off, hh in lobes:
        lx = cx + off * (c - a)
        top = d - (d - b - 2) * hh
        n = 4 if hh > 0.9 else 3
        for j in range(n):
            yy = top + (d - top) * (j + 0.6) / (n + 0.3)
            pump.append(dot(lx, yy, board_px(5.5 if abs(off) < 0.1 else 4.5), dev(1, "c_bg", "c_qd")))
    pump.append(rect(cx - percent_of_width(2.5), b - 0.5, cx + percent_of_width(2.5), b + 3, dev(1, "c_grass", "c_q")))
    return chunked(f"{tag}_pump", pump)

def art_tank(tag, board_px, percent_of_width, percent_of_height):
    """The hot-water tank: a white capsule with red dots."""
    a, b, c, d = TANK
    tank = [rect(a - percent_of_width(1.5), b - percent_of_height(1.5), c + percent_of_width(1.5), d + percent_of_height(1.5), dev(1, "c_bg", "c_q"), radius=True),
            rect(a, b, c, d, dev(1, "c_fg", "c_q"), radius=True)]
    for j in range(5):
        for i in (0, 1):
            tank.append(dot(a + (c - a) * (0.3 + 0.4 * i), b + (d - b) * (j + 0.5) / 5 + (1 if i else 0),
                            board_px(5), dev(1, "c_red", "c_qd")))
    return chunked(f"{tag}_tank", tank)

def art_car(tag, board_px):
    """The car: red with white polka dots; the parking spot outlined in dots when empty."""
    a, b, c, d = CAR
    car = [rect(a + 3, b, c - 5, b + 9, dev(0, "c_red", "c_q"), radius=True),
           rect(a, b + 6, c, d - 4, dev(0, "c_red", "c_q"), radius=True),
           rect(a + 4.5, b + 2, a + 8.5, b + 7, dev(0, "c_bg", "c_qd"), radius=True),
           rect(a + 9.5, b + 2, c - 6.5, b + 7, dev(0, "c_bg", "c_qd"), radius=True)]
    for (xx, yy, dd) in ((a + 2.5, b + 10.5, 6), (a + 7, b + 12.5, 7), (a + 11, b + 10, 5),
                         (a + 14.5, b + 12.5, 7), (c - 2, b + 10.5, 5)):
        car.append(dot(xx, yy, board_px(dd), dev(0, "c_fg", "c_qd")))
    for xx in (a + 4.5, c - 4.5):
        car.append(dot(xx, d - 3.5, board_px(17), "c_bg"))
        car.append(dot(xx, d - 3.5, board_px(7), dev(0, "c_fg", "c_qd")))
    out = chunked(f"{tag}_car", car, hidden={"$": "ev_present", "eq": 0})
    spot = []
    for i in range(9):
        xx = a + (c - a) * i / 8
        spot += [dot(xx, b + 2, board_px(4), "c_red"), dot(xx, d - 1, board_px(4), "c_red")]
    for j in range(1, 5):
        yy = b + 2 + (d - 3 - b) * j / 5
        spot += [dot(a, yy, board_px(4), "c_red"), dot(c, yy, board_px(4), "c_red")]
    out += chunked(f"{tag}_spot", spot, hidden={"$": "ev_present", "eq": 1})
    # charging cable (plugged in)
    out.append(shapes(f"{tag}_cable", [{"type": "line", "points": CABLE, "class": "l_cable",
                                        "style": {"stroke-width": max(2, round(board_px(3)))}}],
                      hidden={"expr": "ev_present * ev_plugged < 1"}))
    return out

def art(width, height, scale, tag):
    board_px = lambda value: value * scale                          # base px -> this board's px
    percent_of_width = lambda value: value * scale / width * 100    # px -> percent of width
    percent_of_height = lambda value: value * scale / height * 100
    dice = random.Random(7)                   # sky then house draw from it: their order is the picture
    return (art_sky(tag, width, height, scale, board_px, dice)
            + art_ground(tag, board_px, percent_of_width, percent_of_height)
            + art_pole(tag, board_px, percent_of_width, percent_of_height)
            + art_house(tag, board_px, percent_of_height, dice)
            + art_roof(tag, board_px, percent_of_width)
            + art_garage(tag, board_px, percent_of_width)
            + art_devices(tag, board_px, percent_of_width, percent_of_height)
            + art_pump(tag, board_px, percent_of_width)
            + art_tank(tag, board_px, percent_of_width, percent_of_height)
            + art_car(tag, board_px))

WX = (WBOX[0] + WBOX[2]) / 2
CABLE = [[r2(WX), WBOX[3]], [r2(WX), 79], [CAR[0] + 1, 79]]

# ----------------------------------------------------------------- flows
def head(tip, d, W, H, s, cls, L=12, hw=7, hidden=None):
    x, y = tip
    Lx, Ly, hx, hy = L * s / W * 100, L * s / H * 100, hw * s / W * 100, hw * s / H * 100
    pts = {"r": [[x, y], [x - Lx, y - hy], [x - Lx, y + hy]],
           "l": [[x, y], [x + Lx, y - hy], [x + Lx, y + hy]],
           "d": [[x, y], [x - hx, y - Ly], [x + hx, y - Ly]],
           "u": [[x, y], [x - hx, y + Ly], [x + hx, y + Ly]]}[d]
    n = {"type": "polygon", "points": [[r2(a), r2(b)] for a, b in pts], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def along(path, step, W, H):
    out, carry = [], step / 2
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        dx, dy = (x1 - x0) * W / 100, (y1 - y0) * H / 100
        seg = (dx * dx + dy * dy) ** 0.5
        t = carry
        while t < seg - 6:
            out.append((x0 + (x1 - x0) * t / seg, y0 + (y1 - y0) * t / seg))
            t += step
        carry = t - seg
    return out

WEIGHTS = [  # stroke px, dot px, spacing px, hidden-when (besides the gate)
    (3, 0, 0, "{k} >= 2"),
    (6, 3, 11, "({k} < 2) + ({k} >= 6)"),
    (10, 5, 14, "{k} < 6"),
]

def flow(fid, path, key, heads, gate, kind="e"):
    """A flow line in three weights with a dark (or white) halo, dots strung along it
    and arrowheads. Emitted for both art sizes."""
    out = []
    line_c, halo_c, dot_c, head_c = (("l_yel", "l_halo", "c_bg", "p_yel") if kind == "e"
                                     else ("l_red", "l_halo_h", "c_fg", "p_heat"))
    pts = [[r2(x), r2(y)] for x, y in path]
    for tag, (W, H, s) in BOARDS.items():
        ch = []
        for wi, (sw, dd, spc, hid) in enumerate(WEIGHTS):
            wh = {"expr": hid.format(k=key)}
            ch += [{"type": "line", "points": pts, "class": halo_c, "hidden": wh,
                    "style": {"stroke-width": round((sw + 4) * s)}},
                   {"type": "line", "points": pts, "class": line_c, "hidden": wh,
                    "style": {"stroke-width": round(sw * s)}}]
            if dd:
                for x, y in along(path, spc * s, W, H):
                    ch.append(dot(x, y, dd * s, dot_c, hidden=wh))
            big = 1 + 0.25 * wi
            for (tip, d, hh) in heads:
                h = wh if hh is None else {"expr": f"({hid.format(k=key)}) + ({hh})"}
                ch.append(head(tip, d, W, H, s, head_c, L=12 * big, hw=7 * big, hidden=h))
        hidden = {"expr": gate}
        n = shapes(f"{fid}_{tag}", ch)
        if tag == "base":
            n["hidden"] = hidden; n["when"] = {"wide": {"hidden": True}}
        else:
            n["hidden"] = True; n["when"] = {"wide": {"hidden": hidden}}
        out.append(n)
    return out

E_FLOWS = (
    flow("f_pv", [(53, 33.5), (66.7, 33.5), (66.7, 46.5)], "pv_kw", [((66.7, 46.5), "d", None)], "pv_kw < 0.05")
    + flow("f_home", [(64.4, 52.5), (47, 52.5)], "home_kw", [((46, 52.5), "l", None)], "home_kw < 0.05")
    + flow("f_bat", [(66.7, 58), (66.7, 66)], "bat_kw",
           [((66.7, 66), "d", "bat_dir != 1"), ((66.7, 58), "u", "bat_dir == 1")],
           "bat_kw < 0.05")
    + flow("f_grid", [(POLE_X + 2, 48), (HOUSE[0], 48)], "grid_kw",
           [((HOUSE[0], 48), "r", "grid_dir != 1"), ((POLE_X + 2, 48), "l", "grid_dir == 1")],
           "grid_kw < 0.05")
    + flow("f_ev", [(69, 62.5), (75, 62.5)], "ev_kw", [((75, 62.5), "r", None)],
           "ev_present * ev_plugged * ev_kw < 0.05")
    + flow("f_car", CABLE, "ev_kw", [((CAR[0] + 1, 79), "r", None)], "ev_present * ev_plugged * ev_kw < 0.05")
)
H_FLOWS = (
    flow("f_z1", [(PUMP[2] - 0.5, 82.5), (36, 82.5)], "hp_kw", [((37, 82.5), "r", None)], "hp_on * z1_on < 1", "h")
    + flow("f_z2", [(PUMP[2] - 0.5, 74), (20.8, 74), (20.8, 60.3), (36, 60.3)], "hp_kw", [((37, 60.3), "r", None)],
           "hp_on * z2_on < 1", "h")
    + flow("f_dhw", [(12, GROUND), (12, 92), (59.25, 92), (59.25, GROUND + 0.5)], "hp_kw",
           [((59.25, 85.5), "u", None)], "hp_on * dhw_on < 1", "h")
)

# ----------------------------------------------------------------- readings
def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

def lab(text, cls, lid=None, hidden=None):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n

def vrow(rid, value, unit, hidden=None):
    n = {"type": "row", "gap": "0.5mm", "align": "end", "children": [lab(value, "val", rid), lab(unit, "cap")]}
    if hidden is not None: n["hidden"] = hidden
    return n

def plate(pid, at, rows, cls="plate", hidden=None, direction="col"):
    n = {"type": direction, "id": pid, "class": cls, "at": list(at), "align": "center", "gap": 0 if direction == "col" else "1.5mm",
         "children": rows}
    if hidden is not None: n["hidden"] = hidden
    return n

def lead(pts):
    return {"type": "line", "points": [[r2(x), r2(y)] for x, y in pts], "class": "l_lead"}

ev_on = "ev_present * ev_plugged * ev_kw < 0.05"
energy_labels = [
    plate("pl_pv", (10, 26.5), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "cap")]),
    plate("pl_inv", (77, 38), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "cap")]),
    plate("pl_home", (37, 52.5), [vrow("home", num("home_kw", 0, 99.9), "kW"), lab("Home", "cap")]),
    plate("pl_bat", (66.7, 93), [vrow("batp", num("bat_pct", 0, 100, 1), "%"),
                                 vrow("batk", num("bat_kw", 0, 99.9), "kW"), lab("Battery", "cap")], direction="row"),
    plate("pl_grid", (POLE_X + 4, 93), [lab("Grid", "cap")]),
    plate("pl_nocar", (89.5, 77), [lab("No car", "cap", "nocar")], hidden={"$": "ev_present", "eq": 1}),
    plate("pl_ev", (91.5, 33), hidden={"$": "ev_present", "eq": 0}, rows=[
        vrow("evkw", num("ev_kw", 0, 22), "kW", {"expr": ev_on}),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%", {"$": "ev_present", "eq": 0}),
        lab("Charging", "cap", "ev_chg", {"expr": ev_on}),
        lab("Plugged in", "cap", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Unplugged", "cap", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
        lab("Car", "cap", "ev_name")]),
    shapes("leads_e", [lead([(72.5, 42), (69, 48)]), lead([(16.5, 30), (28, 32)])]),
    shapes("lead_ev", [lead([(91.5, 43.5), (91.5, 48)])], hidden={"expr": "ev_present < 1"}),
]

def zone_plate(pid, at, n, spkey):
    return plate(pid, at, [
        {"type": "row", "gap": "0.5mm", "align": "end", "children": [
            lab("set", "cap"), lab(num(spkey, 5, 35), "val", f"{pid}_sp"), lab("°C", "cap")]},
        lab(f"Zone {n}", "cap")], cls="plate_h")

heat_labels = [
    plate("pl_hp", (11, 59.5), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "cap")], cls="plate_h"),
    zone_plate("pl_z2", (30, 51.5), 2, "z2_sp"),
    zone_plate("pl_z1", (29.5, 73.5), 1, "z1_sp"),
    plate("pl_dhw", (48.5, 74), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "cap")], cls="plate_h"),
]

# ----------------------------------------------------------------- header
HEAD_Y = 10.4

def bar(bid, children, justify, y=HEAD_Y):
    """A full-width row across the top: tabs start left, the hero ends right."""
    return {"type": "row", "id": bid, "at": [50, y], "width": "100%", "padding": "1mm", "gap": "1.5mm",
            "justify": justify, "align": "center", "children": children}

def tab(tid, text, v):
    return {"type": "row", "id": tid, "height": "8mm", "padding": "1.3mm", "align": "center",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, ["tabt", {"$": "view", "eq": v, "then": "tabt_on"}])]}

hero_e = {"type": "row", "id": "hero_e", "gap": "2mm", "align": "center", "padding": "1.2mm",
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              {"type": "col", "gap": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hcap", "hero_sub")]},
              {"type": "row", "gap": "0.6mm", "align": "end", "children": [
                  lab(num("grid_kw", 0, 99.9), "hnum", "grid"), lab("kW", "htit")]}]}

def zone_hero(n, key, onkey):
    return {"type": "col", "gap": 0, "align": "start", "children": [
        lab({"$": onkey, "eq": 1, "then": f"Zone {n} · heating", "else": f"Zone {n} · idle"}, "hcap", f"zh{n}"),
        {"type": "row", "gap": "0.5mm", "align": "end", "children": [
            lab(num(key, 0, 99.9), "hnum", f"z{n}t"), lab("°C", "hval")]}]}

hero_h = {"type": "row", "id": "hero_h", "gap": "1.2mm", "align": "center", "padding": "0.7mm", "class": "zone",
          "children": [zone_hero(1, "z1_t", "z1_on"),
                       {"type": "box", "width": 7, "height": 7, "style": {"background-color": "bg", "border-radius": 7}},
                       zone_hero(2, "z2_t", "z2_on")]}

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": hidden, "children": children}

art_base = group("art_base", art(*BOARDS["base"], "b"), False)
art_base["when"] = {"wide": {"hidden": True}}
art_wide = group("art_wide", art(*BOARDS["wide"], "w"), True)
art_wide["when"] = {"wide": {"hidden": False}}

root_children = [
    art_base, art_wide,
    group("energy", E_FLOWS + energy_labels + [bar("bar_e", [hero_e], "end", 12)], {"$": "view", "ne": 0}),
    group("heat", H_FLOWS + heat_labels + [dict(bar("bar_h", [hero_h], "end", 12.2), padding="0.5mm")], {"$": "view", "ne": 1}),
    bar("tabs", [tab("tab_e", "Energy", 0), tab("tab_h", "Heat pump", 1)], "start"),
]

doc = {"lumilang": 1, "id": "kusama_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "bg"}, "children": root_children}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o and o.get("class") not in ("plate", "plate_h") and "padding" not in o:
            o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)

def count(o):
    if isinstance(o, dict): return sum(count(v) for v in o.values()) + 0
    if isinstance(o, list): return sum(count(v) for v in o)
    return 1

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
