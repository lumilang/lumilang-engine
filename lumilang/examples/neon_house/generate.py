#!/usr/bin/env python3
"""Generate neon_house.lumi.json - Japanese neon: a night street, every flow a neon tube."""
import random
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480.0, 320.0
def X(px): return round(px / W * 100, 2)
def Y(py): return round(py / H * 100, 2)
def P(x, y): return [X(x), Y(y)]
def pts(seq): return [P(x, y) for x, y in seq]

# ---------------------------------------------------------------- palette
C = dict(
    ink="#05071a", navy="#070b24", sky_top="#060a22", sky_low="#2b1046",
    far="#0e1436", far2="#121a44", winb="#2e3a78", winw="#7a5a26", winp="#5c2457",
    wall="#121635", wall2="#191e44", trim="#2a3266", glass="#0b0e26",
    pink="#ff3ea5", pink_g="#5e1748", pink_d="#3a1a46",
    cyan="#35f2ff", cyan_g="#0d4562", cyan_d="#163552",
    amber="#ffb534", amber_g="#5e3c0e", amber_d="#3a2c1e",
    green="#4dff9a", green_g="#0f4c34", red="#ff4d5e", red_g="#5a1622",
    white="#f4f6ff", lav="#aab4ff", rain="#3a4a96", quiet="#232a58", quiet_e="#323a6c",
    lantern="#ff5a3c", lantern_g="#5a1c14",
)

CLASSES = {
    # text
    "val": {"font": "label", "color": C["white"], "text-align": "end"},
    "unit": {"font": "caption", "color": C["lav"]},
    "nm_a": {"font": "caption", "color": C["amber"]},
    "nm_c": {"font": "caption", "color": C["cyan"]},
    "nm_p": {"font": "caption", "color": C["pink"]},
    "bat_t": {"font": "caption", "color": C["navy"]},
    "hnum_ok": {"font": "numeral", "color": C["green"]},
    "hnum_bad": {"font": "numeral", "color": C["red"]},
    "hnum_p": {"font": "numeral", "color": C["white"]},
    "htit_ok": {"font": "title", "color": C["green"]},
    "htit_bad": {"font": "title", "color": C["red"]},
    "hcap": {"font": "caption", "color": C["lav"]},
    "htit_p": {"font": "title", "color": C["pink"]},
    "hcap_p": {"font": "caption", "color": C["pink"]},
    # header
    "band": {"background-color": C["ink"]},
    "tab": {"background-color": C["navy"], "border-color": C["cyan_d"], "border-width": 2,
            "border-radius": "1.5mm",
            "while": [{"state": "pressed", "background-color": C["pink_d"]}]},
    "tab_on": {"background-color": C["pink_d"], "border-color": C["pink"]},
    "tabt": {"font": "body", "color": C["lav"]},
    "tabt_on": {"font": "body", "color": C["white"]},
    "hero_ok": {"background-color": C["navy"], "border-color": C["green"], "border-width": 2, "border-radius": "1.5mm"},
    "hero_bad": {"background-color": C["navy"], "border-color": C["red"], "border-width": 2, "border-radius": "1.5mm"},
    "hero_z": {"background-color": C["navy"], "border-color": C["pink"], "border-width": 2, "border-radius": "1.5mm"},
}

def cls_fill(name, col, stroke=None, sw=None):
    fill_style = {"fill-color": col}
    if stroke: fill_style.update({"stroke-color": stroke, "stroke-width": sw or 1})
    CLASSES[name] = fill_style
def cls_line(name, colour, width): CLASSES[name] = {"stroke-color": colour, "stroke-width": width}
def cls_box(name, col, radius=None, opacity=None, border=None, bw=None):
    fill_style = {"background-color": col}
    if radius is not None: fill_style["border-radius"] = radius
    if opacity is not None: fill_style["opacity"] = opacity
    if border: fill_style.update({"border-color": border, "border-width": bw or 1})
    CLASSES[name] = fill_style

for n, c in [("f_ink", C["ink"]), ("f_far", C["far"]), ("f_far2", C["far2"]), ("f_wall", C["wall"]),
             ("f_wall2", C["wall2"]), ("f_trim", C["trim"]), ("f_glass", C["glass"]),
             ("f_quiet", C["quiet"]), ("f_pink", C["pink"]), ("f_cyan", C["cyan"]),
             ("f_amber", C["amber"]), ("f_pink_d", C["pink_d"]), ("f_cyan_d", C["cyan_d"]),
             ("f_amber_d", C["amber_d"]), ("f_pink_g", C["pink_g"])]:
    cls_fill(n, c)
cls_fill("f_board", "#12081f", C["trim"], 1)
cls_fill("pv_on", "#2a1e0c", C["amber"], 1)
cls_fill("pv_off", C["quiet"], C["quiet_e"], 1)
cls_fill("dev_c", "#0c1c3c", C["cyan"], 2)
cls_fill("dev_p", "#1e0f30", C["pink"], 2)
cls_fill("dev_off", C["quiet"], C["quiet_e"], 1)
cls_fill("car_on", "#0c1838", C["cyan"], 2)
cls_fill("car_glass", "#13284e")
cls_fill("glass_off", "#1a2048")
for n, c, w in [("l_wire", "#2a3266", 1), ("l_rain", C["rain"], 1), ("l_trim", C["trim"], 1),
                ("l_cell_a", "#8a5a14", 1), ("l_cell_q", C["quiet_e"], 1),
                ("l_amber", C["amber"], 2), ("l_amber_g", C["amber_g"], 6),
                ("l_pink", C["pink"], 2), ("l_pink_g", C["pink_g"], 6),
                ("l_cyan", C["cyan"], 2), ("l_cyan_g", C["cyan_g"], 6),
                ("l_dim", "#3a3048", 2), ("l_quiet", C["quiet_e"], 2),
                ("l_refl_c", "#1b5a78", 2), ("l_refl_p", "#6a2058", 2), ("l_refl_a", "#6a4818", 2),
                ("l_cable", C["cyan"], 2), ("l_cable_q", C["quiet_e"], 2), ("l_bay", "#3a4688", 2)]:
    cls_line(n, c, w)
cls_box("b_winb", C["winb"]); cls_box("b_winw", C["winw"]); cls_box("b_winp", C["winp"])
cls_box("b_red", "#ff2a3a", "2mm")
cls_box("halo_c", C["cyan_g"], "6mm", 70); cls_box("halo_p", C["pink_g"], "6mm", 70)
cls_box("halo_a", C["amber_g"], "6mm", 70); cls_box("halo_l", C["lantern_g"], "6mm", 80)
cls_box("lantern", C["lantern"], "3mm"); cls_line("lantern_rib_l", "#a8281c", 1)
cls_box("wheel", "#05061a", "3mm", None, C["quiet_e"], 2)
cls_box("fan_on", "#1e0f30", "4mm", None, C["pink"], 2)
cls_box("fan_off", C["quiet"], "4mm", None, C["quiet_e"], 1)
cls_box("seg_on", C["cyan"]); cls_box("seg_off", "#1a2a48")

def dev(view, on, off):
    return {"$": "view", "eq": view, "then": on, "else": off}

# ---------------------------------------------------------------- primitives
def poly(p, cls, hidden=None):
    n = {"type": "polygon", "points": pts(p), "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, cls, hidden=None):
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], cls, hidden)

def line(p, cls, hidden=None, sw=None):
    n = {"type": "line", "points": pts(p), "class": cls}
    if sw: n["style"] = {"stroke-width": sw}
    if hidden is not None: n["hidden"] = hidden
    return n

def dot(x, y, w, h, cls, hidden=None):
    """A box child of a shapes group, sized in px (stays round on every board)."""
    n = {"type": "box", "at": P(x, y), "width": w, "height": h, "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def shapes(sid, ch, hidden=None):
    assert len(ch) <= _art.SHAPES_MAX, (sid, len(ch))
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n

def chunked(prefix, ch, hidden=None):
    return [shapes(f"{prefix}{i}", ch[k:k + _art.SHAPES_MAX], hidden) for i, k in enumerate(range(0, len(ch), _art.SHAPES_MAX))]

# ---------------------------------------------------------------- glyphs as neon tubes
GLYPHS = {
    "日": [[(0.18, 0.02), (0.82, 0.02), (0.82, 0.98), (0.18, 0.98), (0.18, 0.02)], [(0.18, 0.5), (0.82, 0.5)]],
    "光": [[(0.5, 0.0), (0.5, 0.4)], [(0.18, 0.1), (0.3, 0.34)], [(0.84, 0.08), (0.7, 0.34)],
           [(0.02, 0.44), (0.98, 0.44)], [(0.38, 0.44), (0.33, 0.76), (0.04, 0.98)],
           [(0.62, 0.44), (0.62, 0.9), (0.7, 0.98), (0.98, 0.98), (0.98, 0.82)]],
    "車": [[(0.1, 0.06), (0.9, 0.06)], [(0.2, 0.2), (0.8, 0.2), (0.8, 0.66), (0.2, 0.66), (0.2, 0.2)],
           [(0.2, 0.43), (0.8, 0.43)], [(0.02, 0.83), (0.98, 0.83)], [(0.5, 0.0), (0.5, 1.0)]],
    "火": [[(0.16, 0.26), (0.3, 0.5)], [(0.86, 0.22), (0.7, 0.46)],
           [(0.5, 0.0), (0.5, 0.48), (0.36, 0.76), (0.04, 0.98)], [(0.52, 0.56), (0.74, 0.84), (0.98, 0.98)]],
    "ゆ": [[(0.14, 0.12), (0.1, 0.62), (0.16, 0.8), (0.3, 0.42), (0.55, 0.26), (0.82, 0.32),
            (0.92, 0.52), (0.8, 0.72), (0.55, 0.76)], [(0.55, 0.06), (0.58, 0.6), (0.5, 0.86), (0.3, 1.0)]],
}

def glyph(ch, x, y, s, core, glow):
    """Neon character in an s x s px cell at (x, y): a wide dim tube under a bright one."""
    out = []
    for stroke in GLYPHS[ch]:
        p = [(x + u * s, y + v * s) for u, v in stroke]
        out.append(line(p, glow))
    for stroke in GLYPHS[ch]:
        p = [(x + u * s, y + v * s) for u, v in stroke]
        out.append(line(p, core))
    return out

def sign(text, x0, y0, w, cell, on_view, col):
    """A vertical signboard with stacked neon characters; dark in the other view."""
    hgt = 6 + len(text) * (cell + 6)
    ch = [dot(x0 + w / 2, y0 + hgt / 2, w + 10, hgt + 10, dev(on_view, f"halo_{col[0]}", "f_ink_box")),
          rect(x0, y0, x0 + w, y0 + hgt, "f_board")]
    core, glow = dev(on_view, f"l_{col}", "l_dim"), dev(on_view, f"l_{col}_g", "l_quiet")
    for i, c in enumerate(text):
        ch += glyph(c, x0 + (w - cell) / 2, y0 + 6 + i * (cell + 6), cell, core, glow)
    return ch
cls_box("f_ink_box", C["navy"], "6mm", 0)

# ---------------------------------------------------------------- backdrop
rnd = random.Random(7)
back = [
    # far skyline (two layers)
    poly([(0, 292), (0, 96), (26, 96), (26, 70), (58, 70), (58, 104), (96, 104), (96, 82),
          (150, 82), (150, 64), (188, 64), (188, 92), (232, 92), (232, 292)], "f_far"),
    poly([(232, 292), (232, 74), (262, 74), (262, 60), (300, 60), (300, 86), (352, 86), (352, 70),
          (392, 70), (392, 98), (426, 98), (426, 66), (466, 66), (466, 90), (480, 90), (480, 292)], "f_far"),
    poly([(60, 292), (60, 118), (110, 118), (110, 292)], "f_far2"),
    poly([(380, 292), (380, 112), (440, 112), (440, 292)], "f_far2"),
    # distant billboards, plain neon frames (no words: original, nothing copied)
    rect(158, 70, 182, 86, "f_pink_d"), rect(270, 66, 292, 80, "f_cyan_d"),
    rect(432, 74, 460, 86, "f_amber_d"), rect(360, 76, 386, 82, "f_pink_d"),
    dot(281, 60, 3, 3, "b_red"),
]
# lit windows of the far towers
wins = []
for (x0, x1, y0, y1) in [(2, 24, 102, 140), (30, 56, 76, 96), (100, 146, 88, 100), (152, 186, 92, 100),
                         (236, 260, 82, 100), (304, 348, 92, 100), (356, 388, 86, 100), (428, 464, 92, 100),
                         (384, 436, 118, 150), (62, 108, 124, 138)]:
    for _ in range(4):
        wx, wy = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        wins.append(dot(round(wx), round(wy), 3, 4, rnd.choice(["b_winb", "b_winb", "b_winw", "b_winp"])))
back += wins

# street and its wet reflections
street = [
    rect(0, 290, 480, 320, "f_ink"),
    line([(0, 291), (480, 291)], "l_trim"),
    # reflections under the vending machine, the lanterns, the signs and the car lights
    line([(296, 296), (296, 314)], "l_refl_c"), line([(306, 298), (306, 318)], "l_refl_c"),
    line([(316, 296), (316, 310)], "l_refl_c"),
    line([(250, 300), (250, 312)], "l_refl_p"), line([(252, 296), (252, 308)], "l_refl_p"),
    line([(32, 298), (32, 312)], "l_refl_p"), line([(58, 300), (58, 306)], "l_refl_p"),
    line([(334, 300), (334, 316)], "l_refl_a"), line([(338, 304), (338, 312)], "l_refl_a"),
    line([(150, 300), (190, 300)], "l_trim"), line([(200, 308), (236, 308)], "l_trim"),
    line([(400, 304), (446, 304)], "l_trim"), line([(70, 312), (96, 312)], "l_trim"),
    line([(420, 296), (420, 302)], "l_refl_c"), line([(372, 296), (372, 304)], "l_refl_p"),
]

# rain: short slanted streaks, kept out of every reading's box
KEEP_OUT = [(0, 0, 480, 60), (140, 88, 262, 112), (100, 66, 168, 96), (318, 150, 430, 182),
            (6, 214, 106, 252), (40, 140, 100, 158), (110, 140, 280, 292), (282, 150, 480, 292)]
rain = []
while len(rain) < 60:
    rx, ry = rnd.uniform(4, 476), rnd.uniform(64, 286)
    if any(a - 4 <= rx <= c + 4 and b - 12 <= ry <= d + 2 for a, b, c, d in KEEP_OUT): continue
    rain.append(line([(round(rx), round(ry)), (round(rx) - 3, round(ry) + 10)], "l_rain"))

# ---------------------------------------------------------------- utility pole (grid)
pole = [
    rect(16, 66, 22, 290, "f_trim"),
    rect(4, 78, 38, 82, "f_trim"), rect(8, 90, 32, 93, "f_trim"),
    dot(6, 76, 3, 4, "b_winb"), dot(36, 76, 3, 4, "b_winb"), dot(10, 88, 3, 4, "b_winb"), dot(30, 88, 3, 4, "b_winb"),
    line([(6, 78), (0, 82)], "l_wire"), line([(10, 90), (0, 95)], "l_wire"),
    line([(36, 78), (60, 92), (84, 110), (110, 140)], "l_wire"),
    line([(30, 90), (60, 108), (86, 126), (110, 146)], "l_wire"),
    line([(36, 78), (120, 70), (200, 76), (262, 70)], "l_wire"),
    rect(22, 104, 36, 128, dev(0, "dev_c", "dev_off")),
    line([(25, 110), (33, 110)], dev(0, "l_cyan", "l_quiet")),
]
pole += sign("火", 22, 172, 22, 16, 1, "pink")

# ---------------------------------------------------------------- house
house = [
    rect(110, 142, 270, 150, "f_trim"),                       # parapet
    rect(110, 150, 270, 290, "f_wall"),
    rect(110, 212, 270, 217, "f_trim"),                       # floor slab / eave
    rect(118, 158, 262, 205, "f_glass"),                      # upper window band (zone 2)
    line([(118, 158), (262, 158), (262, 205), (118, 205), (118, 158)], "l_trim"),
    rect(118, 224, 230, 282, "f_glass"),                      # ground floor window (zone 1)
    line([(118, 224), (230, 224), (230, 282), (118, 282), (118, 224)], "l_trim"),
    rect(236, 222, 264, 290, "f_wall2"),                      # door
    # noren: three cloth strips in the doorway
    rect(237, 238, 245, 258, "f_pink_d"), rect(246, 238, 254, 258, "f_pink_d"), rect(255, 238, 263, 258, "f_pink_d"),
    line([(236, 238), (264, 238)], "l_pink"),
    # paper lanterns under the eave
    dot(250, 226, 26, 26, "halo_l"), dot(250, 227, 12, 15, "lantern"),
    line([(245, 223), (255, 223)], "lantern_rib_l"), line([(245, 231), (255, 231)], "lantern_rib_l"),
    # rooftop water tank (hot water) on legs
    line([(122, 132), (122, 142)], "l_trim"), line([(144, 132), (144, 142)], "l_trim"),
    dot(133, 114, 52, 56, "halo_p", {"expr": "(view == 1) * dhw_on < 1"}),
    rect(116, 96, 150, 132, dev(1, "dev_p", "dev_off")),
    line([(116, 106), (150, 106)], dev(1, "l_pink_g", "l_quiet")),
    line([(116, 122), (150, 122)], dev(1, "l_pink_g", "l_quiet")),
]
house += glyph("ゆ", 125, 104, 16, dev(1, "l_white", "l_dim"), dev(1, "l_pink", "l_quiet"))
cls_line("l_white", "#ffe6f4", 2)

# solar: two tilted racks of cells on the roof
solar = []
for x0 in (156, 204):
    q = [(x0 + 4, 112), (x0 + 44, 112), (x0 + 40, 140), (x0, 140)]
    solar.append(poly(q, dev(0, "pv_on", "pv_off")))
    for t in (1 / 3, 2 / 3):
        solar.append(line([(x0 + 4 + (0 - 4) * t, 112 + 28 * t), (x0 + 44 + (40 - 44) * t, 112 + 28 * t)],
                          dev(0, "l_cell_a", "l_cell_q")))
    for k in (1, 2, 3):
        solar.append(line([(x0 + 4 + 10 * k, 112), (x0 + 10 * k, 140)], dev(0, "l_cell_a", "l_cell_q")))

# inverter, battery (vending machine), carport, wallbox, car
alley = [
    dot(303, 250, 74, 96, dev(0, "halo_c", "f_ink_box")),     # vending-machine glow
    rect(288, 156, 318, 190, dev(0, "dev_c", "dev_off")),     # inverter
    rect(294, 162, 312, 170, dev(0, "f_cyan_d", "f_quiet")),
    line([(296, 180), (310, 180)], dev(0, "l_cyan", "l_quiet")),
    rect(274, 212, 332, 290, dev(0, "dev_c", "dev_off")),     # battery = vending machine
    rect(278, 216, 328, 229, dev(0, "f_cyan", "f_quiet")),    # lit header strip
    rect(296, 278, 310, 284, dev(0, "f_cyan_d", "f_quiet")),  # dispenser slot
    # carport
    rect(346, 186, 480, 194, "f_trim"),
    rect(352, 194, 358, 290, "f_trim"), rect(470, 194, 476, 290, "f_trim"),
    rect(344, 222, 362, 250, dev(0, "dev_c", "dev_off")),     # wallbox
    rect(348, 228, 358, 234, dev(0, "f_cyan_d", "f_quiet")),
]
alley += sign("日光", 324, 94, 22, 16, 0, "amber")
alley += sign("車", 454, 198, 22, 16, 0, "cyan")

# battery level: five product rows in the machine's window
bat_segs = [dot(287 + i * 8, 270, 6, 10, dev(0, "seg_on", "f_quiet"),
                {"expr": f"bat_pct < {i * 20 + 10}"}) for i in range(5)]
bat_segs += [dot(287 + i * 8, 270, 6, 10, "seg_off", {"expr": f"bat_pct >= {i * 20 + 10}"}) for i in range(5)]

car = [
    poly([(368, 284), (368, 268), (378, 260), (392, 250), (440, 248), (456, 250), (466, 262), (472, 274), (472, 284)],
         dev(0, "car_on", "dev_off")),
    poly([(394, 254), (436, 252), (450, 254), (458, 264), (384, 264)], dev(0, "car_glass", "glass_off")),
    line([(420, 252), (420, 264)], dev(0, "l_cyan_g", "l_quiet")),
    dot(388, 285, 16, 16, "wheel"), dot(452, 285, 16, 16, "wheel"),
    dot(469, 270, 4, 5, dev(0, "seg_on", "f_quiet")),         # headlight
    dot(370, 272, 3, 5, dev(0, "b_red", "f_quiet")),          # tail light
]
cable = [line([(353, 250), (356, 262), (361, 270), (368, 270)], dev(0, "l_cable", "l_cable_q"))]
bay = [line(p, "l_bay") for p in ([(366, 252), (366, 288), (376, 288)], [(474, 252), (474, 288), (464, 288)],
                                   [(366, 252), (376, 252)], [(474, 252), (464, 252)])]

# heat pump outdoor unit with its fan
hp = [
    rect(28, 252, 76, 290, dev(1, "dev_p", "dev_off")),
    dot(45, 271, 26, 26, dev(1, "fan_on", "fan_off")),
    line([(45, 260), (45, 282)], dev(1, "l_pink_g", "l_quiet")), line([(34, 271), (56, 271)], dev(1, "l_pink_g", "l_quiet")),
    line([(63, 258), (63, 284)], "l_trim"), line([(69, 258), (69, 284)], "l_trim"),
]

# ---------------------------------------------------------------- flows
def head(tip, d, cls, hidden=None, L=11, hw=7):
    x, y = tip
    if d == "r": p = [(x, y), (x - L, y - hw), (x - L, y + hw)]
    if d == "l": p = [(x, y), (x + L, y - hw), (x + L, y + hw)]
    if d == "d": p = [(x, y), (x - hw, y - L), (x + hw, y - L)]
    if d == "u": p = [(x, y), (x - hw, y + L), (x + hw, y + L)]
    return poly(p, cls, hidden)

STEPS = (("2", "6", "{k} >= 2"), ("4", "10", "({k} < 2) + ({k} >= 6)"), ("6", "14", "{k} < 6"))
def flow(fid, path, key, heads, col, gate):
    """Neon tube in three weights (thin < 2 kW, medium to 6 kW, thick above):
    a wide dim glow under a bright core, with arrowheads."""
    ch = []
    for _core, glow, hid in STEPS:
        ch.append(line(path, f"l_{col}_g", {"expr": hid.format(k=key)}, sw=int(glow)))
    for core, _glow, hid in STEPS:
        ch.append(line(path, f"l_{col}", {"expr": hid.format(k=key)}, sw=int(core)))
    ch += heads
    return shapes(fid, ch, {"expr": gate})

f_pv = flow("f_pv", [(250, 126), (300, 126), (300, 144)], "pv_kw", [head((300, 155), "d", "f_amber")], "amber", "pv_kw < 0.05")
f_home = flow("f_home", [(288, 176), (276, 176)], "home_kw",
              [head((265, 176), "l", "f_cyan", L=10)], "cyan", "home_kw < 0.05")
f_bat = flow("f_bat", [(300, 192), (300, 210)], "bat_kw",
             [head((300, 212), "d", "f_cyan", {"$": "bat_dir", "ne": 1}),
              head((300, 190), "u", "f_cyan", {"$": "bat_dir", "eq": 1})], "cyan", "bat_kw < 0.05")
f_grid = flow("f_grid", [(29, 130), (29, 170), (100, 170)], "grid_kw",
              [head((110, 170), "r", "f_cyan", {"$": "grid_dir", "ne": 1}, L=10),
               head((29, 129), "u", "f_cyan", {"$": "grid_dir", "eq": 1})], "cyan", "grid_kw < 0.05")
f_ev = flow("f_ev", [(318, 184), (338, 184), (338, 236), (336, 236)], "ev_kw",
            [head((344, 236), "r", "f_cyan", L=8, hw=6)], "cyan", "ev_present * ev_plugged * ev_kw < 0.05")
f_car = shapes("f_car", [line([(353, 250), (356, 262), (361, 270), (362, 270)], "l_cyan", sw=3),
                         head((368, 270), "r", "f_cyan", L=8, hw=5)],
               {"expr": "ev_present * ev_plugged * ev_kw < 0.05"})

f_dhw = flow("f_dhw", [(76, 258), (84, 258), (84, 114), (106, 114)], "hp_kw",
             [head((115, 114), "r", "f_pink", L=10)], "pink", "hp_on * dhw_on < 1")
f_z2 = flow("f_z2", [(76, 268), (98, 268), (98, 182), (101, 182)], "hp_kw",
            [head((110, 182), "r", "f_pink", L=10)], "pink", "hp_on * z2_on < 1")
f_z1 = flow("f_z1", [(76, 280), (101, 280)], "hp_kw", [head((110, 280), "r", "f_pink", L=10)], "pink", "hp_on * z1_on < 1")

# ---------------------------------------------------------------- labels
def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}

def lab(text, cls, lid=None, hidden=None, at=None):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    if at is not None: n["at"] = at
    return n

def reading(rid, at, value, unit, name, ncls, hidden=None, two=False):
    """Value first, unit, then the device's name; one row, or name below with two=True."""
    vrow = {"type": "row", "gap": "0.6mm", "align": "end", "padding": 0,
            "children": [lab(value, "val", rid), lab(unit, "unit")]}
    if two:
        n = {"type": "col", "align": "center", "gap": 0, "padding": 0, "children": [vrow, lab(name, ncls)]}
    else:
        vrow["children"].append(lab(name, ncls))
        vrow["gap"] = "0.8mm"
        n = vrow
    n["at"] = P(*at)
    if hidden is not None: n["hidden"] = hidden
    return n

# upper-floor blinds in the energy view (warm lit slats)
blinds = [rect(119, 225, 229, 281, "f_amber_d"),
          line([(122, 266), (226, 266)], "l_amber_g", sw=3),
          dot(150, 236, 8, 8, "lamp"), dot(174, 236, 8, 8, "lamp"), dot(198, 236, 8, 8, "lamp"),
          dot(136, 172, 10, 10, "lamp_d"), dot(244, 172, 10, 10, "lamp_d")]
cls_box("lamp", C["amber"], "2mm"); cls_box("lamp_d", C["amber_g"], "2mm")

energy_labels = [
    reading("pv", (202, 100), num("pv_kw", 0, 99.9), "kW", "Solar", "nm_a"),
    # text is fixed px: on the wide board a second copy sits nearer the inverter
    dict(reading("inv", (378, 168), num("inv_kw", 0, 99.9), "kW", "Inverter", "nm_c"),
         when={"wide": {"hidden": True}}),
    dict(reading("inv_w", (358, 168), num("inv_kw", 0, 99.9), "kW", "Inverter", "nm_c"),
         hidden=True, when={"wide": {"hidden": False}}),
    lab("Grid", "nm_c", "gridname", at=P(68, 150)),
    reading("home", (190, 182), num("home_kw", 0, 99.9), "kW", "Home", "nm_c", two=True),
    {"type": "col", "at": P(303, 246), "align": "center", "gap": 0, "padding": 0, "children": [
        {"type": "row", "gap": "0.3mm", "align": "end", "padding": 0, "children": [
            lab(num("bat_pct", 0, 100, 1), "val", "batp"), lab("%", "unit")]},
        {"type": "row", "gap": "0.3mm", "align": "end", "padding": 0, "children": [
            lab(num("bat_kw", 0, 99.9), "val", "batk"), lab("kW", "unit")]}]},
    lab("Battery", "bat_t", "batname", at=P(303, 222)),
    {"type": "col", "at": P(404, 220), "align": "center", "gap": 0, "padding": 0, "children": [
        {"type": "row", "id": "ev_l1", "gap": "0.6mm", "align": "end", "padding": 0,
         "hidden": {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}, "children": [
            lab(num("ev_kw", 0, 22), "val", "evkw"), lab("kW", "unit")]},
        {"type": "row", "id": "ev_l2", "gap": "0.6mm", "align": "end", "padding": 0,
         "hidden": {"$": "ev_present", "eq": 0}, "children": [
            lab(num("ev_soc", 0, 100, 1), "val", "evsoc"), lab("%", "unit")]},
        lab("Charging", "nm_c", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Plugged in", "nm_c", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Not plugged in", "nm_c", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})]},
    lab("No car", "unit", "nocar", {"$": "ev_present", "eq": 1}, at=P(420, 270)),
]

def zone(zid, at, n, on_key, sp_key):
    return {"type": "col", "at": P(*at), "align": "center", "gap": 0, "padding": 0, "children": [
        {"type": "row", "gap": "1.2mm", "padding": 0, "children": [
            lab(f"Zone {n}", "nm_p"),
            lab({"$": on_key, "eq": 1, "then": "heating", "else": "idle"}, "unit", f"{zid}st")]},
        {"type": "row", "gap": "0.6mm", "align": "end", "padding": 0, "children": [
            lab("set", "unit"), lab(num(sp_key, 5, 35), "val", f"{zid}sp"), lab("°C", "unit")]}]}

heat_labels = [
    reading("hp", (42, 234), num("hp_kw", 0, 99.9), "kW", "Heat pump", "nm_p", two=True),
    reading("dhw", (133, 80), num("dhw_t", 0, 99, 1), "°C", "Hot water", "nm_p", two=True),
    zone("z2", (190, 182), 2, "z2_on", "z2_sp"),
    zone("z1", (174, 254), 1, "z1_on", "z1_sp"),
]
# rooms glow pink while they are heated; the tank glows while it heats water
heat_glow = shapes("hglow", [
    rect(119, 159, 261, 204, "f_pink_g", {"$": "z2_on", "eq": 0}),
    line([(118, 158), (262, 158), (262, 205), (118, 205), (118, 158)], "l_pink", {"$": "z2_on", "eq": 0}),
    rect(119, 225, 229, 281, "f_pink_g", {"$": "z1_on", "eq": 0}),
    line([(118, 224), (230, 224), (230, 282), (118, 282), (118, 224)], "l_pink", {"$": "z1_on", "eq": 0}),
])

# ---------------------------------------------------------------- header
def tab(tid, cx, wpc, text, v):
    return {"type": "box", "id": tid, "at": [cx, 9], "width": f"{wpc}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, ["tabt", {"$": "view", "eq": v, "then": "tabt_on"}], at=[50, 50])]}

hero_e = {"type": "box", "id": "hero_e", "at": [67, 9], "width": "63%", "height": "15%",
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              {"type": "col", "at": [27, 50], "align": "start", "gap": 0, "padding": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"},
                      {"$": "grid_dir", "eq": 1, "then": "htit_bad", "else": "htit_ok"}, "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hcap", "hero_sub")]},
              {"type": "row", "at": [76, 50], "gap": "0.8mm", "align": "end", "padding": 0, "children": [
                  lab(num("grid_kw", 0, 99.9), {"$": "grid_dir", "eq": 1, "then": "hnum_bad", "else": "hnum_ok"}, "grid"),
                  lab("kW", {"$": "grid_dir", "eq": 1, "then": "htit_bad", "else": "htit_ok"})]}]}

def zone_hero(zid, cx, n, key):
    return {"type": "box", "at": [cx, 9], "width": "32%", "height": "15%", "class": "hero_z", "children": [
        {"type": "row", "at": [50, 50], "gap": "0.8mm", "align": "center", "padding": 0, "children": [
            {"type": "col", "align": "center", "gap": 0, "padding": 0, "children": [
                lab("Zone", "hcap"), lab(str(n), "htit_p")]},
            lab(num(key, 0, 99.9), "hnum_p", zid),
            lab("°C", "hcap_p")]}]}

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "padding": 0, "hidden": hidden, "children": children}

root_children = [
    *chunked("sky", back),
    shapes("rain", rain),
    shapes("street", street),
    *chunked("pole", pole),
    *chunked("house", house),
    shapes("solar", solar),
    *chunked("alley", alley),
    shapes("batlvl", bat_segs),
    shapes("bay", bay, {"$": "ev_present", "eq": 1}),
    shapes("car", car, {"$": "ev_present", "eq": 0}),
    shapes("cable", cable, {"expr": "ev_present * ev_plugged < 1"}),
    shapes("hpunit", hp),
    {"type": "box", "id": "hdr", "at": [50, 9], "width": "100%", "height": "18%", "class": "band"},
    shapes("hdrline", [line([(0, 57), (480, 57)], "l_pink_g", sw=4), line([(0, 57), (480, 57)], "l_pink", sw=1)]),
    tab("tab_e", 7.5, 13, "Energy", 0),
    tab("tab_h", 24.5, 19, "Heat pump", 1),
    group("energy", [shapes("blinds", blinds), f_pv, f_home, f_bat, f_grid, f_ev, f_car,
                     hero_e, *energy_labels], {"$": "view", "ne": 0}),
    group("heat", [heat_glow, f_dhw, f_z2, f_z1,
                   zone_hero("z1t", 50.5, 1, "z1_t"), zone_hero("z2t", 83.5, 2, "z2_t"),
                   *heat_labels], {"$": "view", "ne": 1}),
]

doc = {"lumilang": 1, "id": "neon_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": C["sky_top"], "gradient-to": C["sky_low"],
                          "gradient-direction": "to-bottom"},
                "children": root_children}}

# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "16.14": "#31f3ff",
    "17.6": "#081431",
    "17.7": "#080829",
    "17.8": {"$": "z2_on", "eq": 1, "then": "#5a144a", "else": "#080c21"},
    "17.9": {"$": "z1_on", "eq": 1, "then": "#5a144a", "else": "#080c21"},
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
