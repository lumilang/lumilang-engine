#!/usr/bin/env python3
"""lever_espresso: a lever machine in morning light, cut open where that tells something. Everything is touched where it is."""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main, tidy   # noqa: E402
from plate import DISC, MM, Group, ease, num, number, number_component, pct, round_, size, text, width   # noqa: E402

EN = {"cups": ("cup", "s"), "water": "water", "beans": "beans", "days": ("day", "s"), "lime": "until descaling", "today": "today", "wake": "tomorrow", "of": "of", "ready": "ready", "off": "off",
      "sizes": ("Ristretto", "Espresso", "Double"), "min": "min", "none": ("no", "answer"), "fill": "fill water", "x": (16, 112, 216)}
DE = {"cups": ("Tasse", "n"), "water": "Wasser", "beans": "Bohnen", "days": ("Tag", "e"), "lime": "bis Entkalken", "today": "heute", "wake": "morgen", "of": "von", "ready": "bereit", "off": "aus",
      "sizes": ("Ristretto", "Espresso", "Doppelt"), "min": "min", "none": ("keine", "Antwort"), "fill": "Tank leer", "x": (16, 128, 250)}

mm = lambda px: num(px * MM, 3) + "mm"
flat = lambda c, **m: {"fill-color": c, "background-color": c, **m}
ramp = lambda a, b, **m: {"background-color": a, "gradient-to": b, "gradient-direction": "to-right", **m}
stroke = lambda c, w, **m: {"stroke-color": c, "stroke-width": mm(w), **m}
# The stream from the first drop to the pale end, a 16 bit panel's own colours, no step over 3 CIEDE2000.
POUR = """291008 291408 311408 311808 391C08 412008 4A2410 522810 5A2C10 623010 6A3410 733C18 7B4018 7B4418 834818 8B4C18 945018 
945520 9C5920 A45D20 A46120 AC6520 AC6929 B46D29 B47129 BD7529 BD7931 C57D31 C58131 CD8939 D59141 DE994A DE9D4A DEA55A E6AE62 E6B26A EEBA73 EEBE73 EEC27B""".split()
CLASSES = {
    "tile": flat("#B4CFAC"), "tile2": flat("#ABC8A3"), "tile3": flat("#BDD6B5"), "grout": flat("#D3E2CA"), "sun": flat("#FFF9DC", opacity=36), "shade": flat("#33584A", opacity=22),
    "marble": flat("#F4F1E8"), "marble2": flat("#DDD8CB"), "marble3": flat("#FFFEFA"),
    "enamel": {"background-color": "#FFF7E3", "gradient-via": "#F8ECD2", "gradient-to": "#E0CDA8", "gradient-direction": "to-right", "border-radius": mm(30)},
    "plinth": {"background-color": "#F6E9CE", "gradient-via": "#E8D7B4", "gradient-to": "#D3BE97", "gradient-direction": "to-right"}, "gloss": flat("#FFFFFF", opacity=80), "lip": flat("#CDB98F"),
    "chrome": flat("#D5DEDC"), "chrome1": flat("#FBFDFC"), "chrome2": flat("#9FAFAE"), "chrome3": flat("#54656A"), "chrome4": flat("#2F3D44"),
    "ch_a": ramp("#7F908F", "#F8FBFA"), "ch_b": ramp("#F8FBFA", "#B9C7C5"), "ch_c": ramp("#5A6B6F", "#A9B8B6"), "ch_d": ramp("#A9B8B6", "#43535A"),
    "wall": flat("#C8743C"), "wall2": flat("#8F4A24"), "glass": flat("#DCEBE6"), "water": flat("#8FCBDD"), "water2": flat("#BDE4ED"), "bubble": flat("#E9F7FA"), "mark": flat("#2B6E88"),
    "coil": flat("#80604F"), "coil1": flat("#FF5A36"), "crust": flat("#F7F3E6"), "ink": flat("#1E2E2A"), "ink2": flat("#394A43"), "alarm": flat("#96190F"),
    "red": flat("#D63E2C"), "red2": flat("#A52A1F"), "red3": flat("#F48A70"), "wood": flat("#3B2A22"), "wood2": flat("#6B4A38"), "dial": flat("#FFFDF5"), "zone": flat("#8FC19B"),
    "bean": flat("#5A3016"), "bean2": flat("#3C1D0C"), "bean3": flat("#8A522A"), "cup": flat("#FFFFFF"), "cup2": flat("#D3DAD4"), "cup3": flat("#E9EDE8"),
    "c0": flat("#2A120A"), "c1": flat("#54290F"), "c2": flat("#8F5420"), "c3": flat("#C98A3C"), "c4": flat("#E6B261"), "c5": flat("#F4D597"),
    "l_shaft": stroke("#C3CFCD", 8), "l_shine": stroke("#FFFFFF", 2), "l_grip": stroke("#D63E2C", 24), "l_gripl": stroke("#F48A70", 5), "l_sh": stroke("#33584A", 9, opacity=22), "l_sh2": stroke("#33584A", 23, opacity=22),
    "l_needle": stroke("#D63E2C", 3), "l_hand": stroke("#1E2E2A", 4), "l_hand2": stroke("#1E2E2A", 2), "l_tick": stroke("#1E2E2A", 2), "l_wand": stroke("#C3CFCD", 8), "l_wand3": stroke("#5F7074", 11), "l_aim": stroke("#1E2E2A", 1.5), "veil": flat("#D5E0CF", opacity=62),
}
RAMPS = {   # named by a number, which `tidy` can't see
    "k": {"fill-color": "#" + POUR[0]}, "v": {"fill-color": "#FFFFFF", "opacity": 0},
    **{f"k{k}": {"fill-color": "#" + c} for k, c in enumerate(POUR)},
    **{f"v{k}": {"fill-color": "#FFFFFF", "opacity": q} for k, q in enumerate((78, 74, 69, 63, 57, 51, 45, 39, 33, 27, 22, 17, 12, 8, 5, 2))},
}
STATE = {"online": 1, "on": 1, "temp": 93, "goal": 93, "ready": 0, "bar": 0, "sec": 0, "gram": 0, "aim": 30, "flow": 0, "shot": 0, "water": 7, "beans": 12, "lime": 12, "today": 3, "now": 604, "wake": 405, "timer": 1,
         "steam": 0, "pull": 0, "nod": 0, "aside": 0, "cup": 1, "p0": 0, "p1": 0, "p2": 0}

MORE = {   # the other states, each a picture of its own
    "shot": {"pull": 100, "shot": 1, "sec": 21, "gram": 22, "flow": 90, "bar": 90}, "needs": {"water": 0, "beans": 1, "lime": 0, "timer": 0}, "heating": {"temp": 58, "ready": 4, "steam": 60, "cup": 0, "aim": 20},
    "off": {"on": 0, "temp": 24, "today": 0}, "no_answer": {"online": 0}}

def wall(g):
    g.box("grout", 0, 0, 480, 410)
    q = "((k*5+i*3+k*i)%7)"; tiles = g.each(7, name="k"); tiles.each(8).box(f"{{{q} == 5 ? 'tile3' : {q} == 0 || {q} == 3 ? 'tile2' : 'tile'}}", "i*62+24", "k*62+10", 60, 60, a=(50, 50))
    for x, y in ((214, 0), (322, 42)):                                                   # daylight from the left: the window, two panes by two
        for j in (0, 1): g.poly("sun", [(x, max(0, y - 46 + j * 114)), (x + 98, max(0, y - 8 + j * 114)), (x + 98, y + 96 + j * 114), (x, y + 58 + j * 114)])
    g.box("marble", 0, 404, 480, 76); g.box("marble3", 0, 404, 480, 5); g.box("marble2", 0, 475, 480, 5)
    g.path("shade", round_(256, 290, 30, 30, 0, 0), 0, 130, 262, 274, 256, 290); g.path("shade", round_(84, 116, 4), 292, 154, 84, 116); g.box("marble2", 0, 404, 418, 5)
def upright(g, x, y, w, h):
    """A polished cylinder: grey, the window, the dark kitchen, a rim of light."""
    g.box("ch_a", x, y, w * .22, h); g.box("ch_b", x + w * .22, y, w * .3, h); g.box("ch_c", x + w * .52, y, w * .2, h); g.box("ch_d", x + w * .72, y, w * .28, h)
def hopper(g):
    g.path("chrome2", "M0 0L60 0L60 45L47 71L13 71L0 45Z", 6, 41, 60, 71); g.path("glass", "M0 0L56 0L56 44L44 70L12 70L0 44Z", 8, 41, 56, 70); g.box("lip", 4, 36, 64, 7)
    row, spread = "floor(i/5)", "(floor(i/5) == 0 ? 6 : floor(i/5) == 1 ? 8 : 10)"          # a cup of coffee is two and a half beans here
    g.each(40).disc("{7*i%3 == 0 ? 'bean' : 7*i%3 == 1 ? 'bean2' : 'bean3'}", f"36+(i%5-2)*{spread}+37*i%7*0.4", f"106-{row}*7.5+23*i%5*0.4", 6, 4.2, hide="beans*2.5 < i + 0.5")
    g.box("gloss", 14, 48, 4, 36)
def tank(g):
    x, y, w, h = 14, 152, 46, 214
    g.path("lip", round_(54, 222, 15), x - 4, y - 4, 54, 222); g.path("glass", round_(w, h, 12), x, y, w, h)
    lv = "(8+full*24)"; g.path("water", round_(w, 176, 0, 0, 12, 12), x, f"{y + h}-{lv}", w, lv, w, 176); g.box("water2", x, f"{y + h}-{lv}", w, 4)
    for k in range(1, 9): g.box("mark", x + w - (18 if k == 4 or k == 8 else 12), y + h - 8 - k * 24, 18 if k == 4 or k == 8 else 12, 2)
    g.box("gloss", x + 6, y + 10, 4, h - 24)
def boiler(g):
    x, y, w, h = 76, 138, 148, 92
    g.path("wall2", round_(w, h, 46), x, y, w, h); g.path("wall", round_(w - 3, h - 4, 44), x, y, w - 3, h - 4)
    g.path("glass", round_(w - 16, h - 16, 38), x + 8, y + 8, w - 16, h - 16); g.path("water", "M0 0L132 0L132 26C132 47 115 64 94 64L38 64C17 64 0 47 0 26Z", x + 8, y + 20, 132, 64); g.box("water2", x + 9, y + 20, 130, 3)
    g.path("{on && temp < goal - 0.5 ? 'coil1' : 'coil'}", round_(84, 6, 3), x + 32, y + 73, 84, 6)
    g.each(12).disc("crust", f"{x + 35}+i*7.1", f"{y + 73}+5*i%3", "3+7*i%3*0.7", 2.6, hide="lime > 5*i%12*2.4 + 1")
def gauge(g):
    x, y, r = 118, 306, 47; a = lambda b: math.radians(135 + b * 22.5); at = lambda q, b: (x + q * math.cos(a(b)), y + q * math.sin(a(b)))
    g.disc("shade", x + 6, y + 8, r); g.disc("chrome3", x + 1, y + 2, r); g.disc("chrome2", x, y, r); g.disc("chrome1", x - 1, y - 1, r - 2); g.disc("chrome2", x, y, r - 5); g.disc("dial", x, y, r - 6)
    g.poly("zone", [at(q, b) for q, bs in ((38, (8, 8.5, 9, 9.5, 10)), (31, (10, 9.5, 9, 8.5, 8))) for b in bs])
    t = "(135+k*22.5)"; g.each(13, name="k").line("l_tick", [(f"{x}+38*cos{t}", f"{y}+38*sin{t}"), (f"{x}+(k%3 ? 32 : 28)*cos{t}", f"{y}+(k%3 ? 32 : 28)*sin{t}")])
    text(g, "ink2", "bar", x, y + 34, 15, "middle")
def head(g, x=318):
    g.box("ch_c", 230, 162, 50, 38); g.box("chrome1", 230, 166, 50, 7)
    g.path("chrome3", round_(72, 24, 9, 9, 0, 0), x - 36, 122, 72, 24); upright(g, x - 33, 126, 66, 18); upright(g, x - 42, 144, 84, 92); g.box("chrome3", x - 42, 142, 84, 3); g.box("gloss", x - 42, 145, 84, 2)
    g.path("chrome3", round_(44, 78, 8), x - 22, 152, 44, 78); g.path("glass", round_(38, 72, 5), x - 19, 155, 38, 72)
    upright(g, x - 49, 232, 98, 20); g.box("chrome3", x - 49, 251, 98, 3); upright(g, x - 38, 254, 76, 11); g.box("bean2", x - 35, 265, 70, 3)
    g.path("wood", "M0 3L18 3C30 3 40 0 60 0L92 0C103 0 103 18 92 18L60 18C40 18 30 15 18 15L0 15Z", x + 49, 233, 102, 18); g.path("wood2", round_(46, 4, 2), x + 98, 236, 46, 4)
def tray(g):
    g.box("gloss", 0, 378, 404, 2); g.box("lip", 0, 402, 405, 2)
    g.box("chrome3", 262, 379, 128, 7)
    for k in range(12): g.box("chrome1", 267 + k * 10, 379, 6, 2)

LEV = "lev+nod*7"; X, Y = 318, 134
def lever(g, dx=0, dy=0):
    g.b["lev"] = ease("pull", 800); s = f"(({LEV})*0.0112-0.95)"
    at = lambda q, x=0, y=0: (f"{X + dx + x}+{q}*sqrt(1-{s}*{s})", f"{Y + dy + y}+{q}*{s}")
    return at
def lever_shadow(g): at = lever(g, 27, 20); g.line("l_sh", [at(0), at(80)]); g.line("l_sh2", [at(86), at(116)])
def lever_arm(g):
    at = lever(g)
    g.line("l_shaft", [at(0), at(80)]); g.line("l_shine", [at(0, -1, -2), at(76, -1, -2)]); g.line("l_grip", [at(86), at(116)]); g.disc("red", *at(86), 12); g.disc("red", *at(116), 12); g.line("l_gripl", [at(86, -5, -3), at(114, -5, -3)])
    g.disc("chrome3", X, Y, 12); g.disc("chrome1", X - 1, Y - 1, 9); g.disc("chrome2", X, Y, 5)
def piston(g):
    g.b["lev"] = ease("pull", 800); y = "(160+lev*0.3)"
    g.box("water", X - 19, y, 38, f"214-{y}", hide="lev < 4"); g.box("bean2", X - 19, 212, 38, 14); g.box("bean3", X - 19, 212, 38, 2); g.box("chrome3", X - 19, y, 38, 9); g.box("chrome1", X - 19, y, 38, 2); g.box("chrome2", X - 4, 155, 8, f"{y}-155")

CUPS = [(25, 46, 98), (33, 59, 98), (44, 75, 190)]   # half width, height, place on the machine
def way(k):
    """How far cup k is on its way down, 0 to 1. `e`: its turn under the spout; `p`: a finger brings it down, and the one below goes up as much (`q`)."""
    return f"(e{k}*q{k}+p{k}*0.01-e{k}*p{k}*0.01)"
def cup(g, k):
    r, h, home = CUPS[k]; w = 2 * r; d = way(k); x0 = f"({home}+92*{way(2)})" if k == 1 else home
    x = f"{x0}*(1-{d}*{d})+{X}*{d}*{d}"; y = f"112+266*{d}"
    bowl = f"M0 0L{w} 0C{w} {.55 * h:.0f} {1.776 * r:.0f} {h} {1.5 * r:.0f} {h}L{.5 * r:.0f} {h}C{.224 * r:.0f} {h} 0 {.55 * h:.0f} 0 0Z"; dark = f"M0 0L{r * .5:.0f} 0C{r * .5:.0f} {.55 * h:.0f} {.276 * r:.0f} {h} 0 {h}L{-r * .3:.0f} {h}C{r * .1:.0f} {h * .9:.0f} 0 {.4 * h:.0f} 0 0Z"
    g.path("shade", DISC, f"{x}+6", y, 2.2 * r, 8, 100, 100, a=(50, 50), hide=f"{d} > 0.03 && {d} < 0.97")
    ring = h * .24; g.path("cup2", "M50 0C78 0 100 22 100 50C100 78 78 100 50 100C22 100 0 78 0 50C0 22 22 0 50 0ZM50 24C36 24 24 36 24 50C24 64 36 76 50 76C64 76 76 64 76 50C76 36 64 24 50 24Z", f"{x}+{r + ring * .5}", f"{y}-{h * .62:.1f}", 2 * ring, 2 * ring, 100, 100, a=(50, 50))
    g.path("cup", bowl, x, y, w, h, a=(50, 100)); g.path("cup2", dark, f"{x}+{r * .2:.1f}", f"{y}-{h}", r * .8, h, view=[round(-r * .3), 0, round(r * .8), h]); g.box("red", x, f"{y}-{h - 5}", w - 2, 3, a=(50, 0))
def coffee(g):
    """The cup under the spout cut open: the coffee with its crema, and the stream into it."""
    big, small = "cup == 2", "cup == 0"
    g.b["r"] = "{%s ? 40 : %s ? 21.5 : 29}" % (big, small); g.b["tall"] = "{%s ? 72 : %s ? 43 : 56}" % (big, small)
    g.b["top"] = ease("(gram > 0) * min(0.96, 0.05 + 0.68 * gram / aim)", 260, "linear"); g.b["here"] = "{1 - min(1, max(max(p0,p1),p2)*(p0*(cup==0)+p1*(cup==1)+p2*(cup==2)==0)/3)}"; g.b["foam"] = ease("shot == 2 ? 0.2 : 0.62", 2000, "ease-out"); g.b["run"] = ease("flow", 260, "linear"); g.b["s"] = ease("sec", 260, "linear")
    for c, up, down in (("c0", "0.03", "top*here"), ("c1", "top*here*(1-foam)", "top*here"), ("c2", "top*here*(1-foam*0.62)", "top*here"), ("c3", "top*here*(1-foam*0.36)", "top*here"), ("c4", "top*here*(1-foam*0.17)", "top*here")):
        f = f"({up}+({down}-{up})*i/5)"; q = f"r*(0.5+0.5*sqrt(1-(1-{f})*(1-{f})))"; back = f.replace("*i/5", "*(5-i)/5"); q2 = q.replace(f, back)
        side = lambda sign, q, f: {"repeat": {"count": 6, "x": pct(f"{X}{sign}{q}"), "y": pct(f"375-tall*{f}")}}
        g.add({"type": "polygon", "class": c, "points": [side("-", q, f), side("+", q2, back)]}, "gram < 0.3 || here == 0")
    surface = "(375-tall*top*here)"; tone = f"{{s < 6 ? 'k' : 'k{{min(floor((s-6)*2),{len(POUR) - 1})}}'}}"
    neck = "(279+run*0.28)"; g.poly(tone, [(f"{X}-0.6-run*0.022", neck), (f"{X}+0.6+run*0.022", neck), (f"{X}+0.4+run*0.012", surface), (f"{X}-0.4-run*0.012", surface)], "run < 12")
    g.path(tone, "M0 0L64 0C60 9 38 12 34.5 40L29.5 40C26 12 4 9 0 0Z", X, 268, "run*0.68", "14+run*0.28", 64, 40, a=(50, 0), hide="run < 9")
    late = "(5.2+i*0.4)"; g.each(7).disc(tone, f"{X - 28}+5*i%7*9", 268, f"clamp((s-{late})*2.4,0,4)*clamp(3-run*0.06,0,1)", hide=f"run > 49 || shot != 1 || s < {late}")
    for k in (0, 1): u = f"((g.uptime/600+{k * .5})%1)"; g.disc(tone, X + (2 - 5 * k), f"272+({surface}-272)*{u}*{u}", 2.4, 3.4, hide="s < 6 || run > 14 || run < 2")
    for k in range(3): u = f"((g.uptime/360+{num(k / 3)})%1)"; g.disc("c2", f"{X}+{k - 1}*run*0.014", f"296+({surface}-300)*{u}", 1, 6, hide=f"run < 60 || s > 24 || gram < 1")
    g.line("l_aim", [(f"{X}-r*0.99", "375-tall*0.73"), (f"{X}-r*0.99+9", "375-tall*0.73")], "here < 1"); g.line("l_aim", [(f"{X}+r*0.99", "375-tall*0.73"), (f"{X}+r*0.99-9", "375-tall*0.73")], "here < 1")
def steam(g):
    u = "((g.uptime/1800+5*i%12/12)%1)"
    g.each(12).disc(f"{{steam == 0 ? 'v' : 'v{{floor({u}*16)}}'}}", f"252+{u}*((7*i%12-5.5)*8+10)", f"356-{u}*(200+5*i%7*14)", f"6+{u}*(34+7*i%5*4)*(0.6+steam*0.005)", hide="steam < i*8 + 1")
def knob(g):
    x, y, r = 196, 300, 27; A = "(steam*2.7-135)"
    for c, q in (("l_wand3", 0), ("l_wand", 0), ("l_shine", -2)): g.line(c, [(x + 20, y + 6 + q), (246 + q, y + 14 + q)]); g.line(c, [(246 + q, y + 14 + q), (252 + q, 352)])
    g.disc("shade", x + 6, y + 8, r); g.disc("chrome3", x + 1, y + 2, r + 1); g.disc("chrome", x, y, r + 1); g.disc("red2", x + 1, y + 1, r - 3); g.disc("red", x, y, r - 3)
    g.each(10).disc("red2", f"{x}+{r - 3}*cos({A}+i*36+18)", f"{y}+{r - 3}*sin({A}+i*36+18)", 3)
    g.disc("red3", x - 7, y - 9, 8, 5); g.line("l_shine", [(f"{x}+9*cos({A}-90)", f"{y}+9*sin({A}-90)"), (f"{x}+20*cos({A}-90)", f"{y}+20*sin({A}-90)")])
CX, CY = 438, 46
def clock(g, w):
    x, y, r = CX, CY, 35
    g.disc("shade", x + 7, y + 8, r); g.disc("red2", x + 1, y + 1, r); g.disc("red", x, y, r); g.disc("dial", x, y, r - 4)
    g.each(12).disc("ink2", f"{x}+26*cos(i*30)", f"{y}+26*sin(i*30)", "i%3 ? 1.5 : 2.5")
    for v, q, c in (("now*0.5-90", 14, "l_hand"), ("now*6-90", 22, "l_hand2")): g.line(c, [(x, y), (f"{x}+{q}*cos({v})", f"{y}+{q}*sin({v})")])
    g.line("l_needle", [(x, y), (f"{x}+25*cos(wake*0.5-90)", f"{y}+25*sin(wake*0.5-90)")], "timer == 0"); g.disc("red2", x, y, 3.5); text(g, "ink", w["wake"], x, 98, 15, "middle", hide="timer == 0"); text(g, "ink2", w["off"], x, 98, 15, "middle", hide="timer")

def words(g, w):
    """What the counter and the right hand say; the figures are widgets of their own."""
    N = []
    def counted(ident, key, x, unit, label, low):
        c = f"{{{key} < {low} ? 'alarm' : 'ink'}}"; N.append(number(ident, key, c, x, 440, 23, 2, left=True))
        place = f"{x + 18.4:g}+12.88*({key} >= 9.5)"; text(g, c, unit[0], place, 440, 23, w="SemiBold"); text(g, c, unit[1], f"{place}+{width(unit[0], 23, 'SemiBold'):.2f}", 440, 23, w="SemiBold", hide=f"{key} == 1")
        text(g, "ink2", label, x, 461, 16)
    a, b, c = w["x"]; counted("n_water", "water", a, w["cups"], w["water"], 2); counted("n_beans", "beans", b, w["cups"], w["beans"], 2); counted("n_lime", "lime", c, w["days"], w["lime"], 3)
    N.append(number("n_today", "today", "ink", 396, 440, 23, 2, left=True)); text(g, "ink2", w["today"], 396, 461, 16)
    N.append(number("n_temp", "temp", "{on ? 'ink' : 'ink2'}", 170, 205, 46, 2, rolls=True)); text(g, "{on ? 'ink' : 'ink2'}", "°", 170, 205, 46, w="SemiBold")
    # the hour of tomorrow
    N.append(number("n_hour", "floor(round(wake/5)/12)%12", "{timer ? 'ink' : 'ink2'}", CX - 2, 122, 24, 2)); N.append(number("n_minute", "(round(wake/5)*5)%60", "{timer ? 'ink' : 'ink2'}", CX + 31, 122, 24, 2, least=1)); text(g, "{timer ? 'ink' : 'ink2'}", ":", CX + 1, 121, 24, "middle", "SemiBold")
    return N

def beside(w):
    """Beside the cup: the shot as it runs, or what a shot would be. Built only while it shows."""
    x = 397; g = Group("running"); text(g, "ink", "s", x + 49, 312, 20); text(g, "ink", "g", x + 49, 350, 20); a = x + 5 + text(g, "ink2", w["of"], x + 1, 371, 16); text(g, "ink2", "g", a + 22, 371, 16)
    running = [g.node(), number("n_sec", "sec", "ink", x + 45, 312, 40, rolls=True), number("n_gram", "gram", "ink", x + 45, 350, 40, rolls=True), number("n_of", "aim", "ink2", a, 371, 16, left=True)]
    g = Group("waiting"); text(g, "ink", "g", x + 46, 336, 34, w="SemiBold")
    for k, name in enumerate(w["sizes"]): text(g, "ink", name, x, 300, 18, w="SemiBold", hide=f"cup != {k}")
    text(g, "ink2", w["off"], x, 360, 16, hide="on"); text(g, "ink2", w["ready"], x, 360, 16, hide="!on || ready > 0 || water < 1"); text(g, "alarm", w["fill"], x, 360, 16, hide="!on || ready > 0 || water >= 1")
    text(g, "ink2", w["min"], f"{x + 13.5}+9.52*(ready >= 9.5)", 360, 16, hide="!on || ready == 0")
    waiting = [g.node(), number("n_aim", "aim", "ink", x, 336, 34, left=True), number("n_ready", "ready", "ink2", x, 360, 17, left=True, hide="!on || ready == 0")]
    full = lambda i, hide, inside: {"type": "box", "id": i, "width": "100%", "height": "100%", "at": [50, 50], "hidden": "{%s}" % hide, "children": inside}
    return [full("shot", "!shot || !online", running), full("order", "shot || !online", waiting)]

def touch():
    """The glass over it: where a finger lands. A second part, `aside`, keeps a pull that starts sideways: nothing reads it.
    The first part's `ease` times the way home."""
    aside = {"set": "aside", "min": 0, "max": 100, "travel": mm(200), "ease": {"timing-function": "ease-out", "duration": 260}}
    box = lambda i, x, y, w, h, **m: {"type": "box", "id": i, "width": size(w), "height": size(h), "at": [pct(x), pct(y)], **m}
    out = []
    dead = {"disabled": "{!online}"}
    for k, (r, h, home) in enumerate(CUPS):
        out.append(box(f"cup{k}", "cup == 2 ? 190 : 98" if k == 1 else home, 110 - h / 2, max(2 * r, 50), max(h, 50), disabled=f"{{!online || cup == {k}}}", drag={"mode": "relative", "x": aside, "y": {"set": f"p{k}", "min": 0, "max": 100, "step": 100, "travel": mm(266)}}, on={"drag-end": "cup.set"},
            children=[{"type": "box", "id": f"take{k}", "width": "fill", "height": "fill", "style": {"while": [{"state": "pressed", "background-opacity": 0}]}, "on": {"tap": {"set": {"cup": k}, "emit": "cup.set"}}}]))
    s = "(pull*0.0112-0.95)"
    out.append(box("lever", f"{X}+100*sqrt(1-{s}*{s})", f"{Y}+100*{s}", 64, 64, drag={"mode": "relative", "slop": "1mm", "x": aside, "y": {"set": "pull", "min": 0, "max": 100, "step": 100, "travel": mm(112), "threshold": 50}}, on={"threshold": "shot.start", "drag-end": "shot.stop"}, **dead))
    out.append(box("steam", 200, 302, 66, 66, drag={"mode": "relative", "angle": {"set": "steam", "min": 0, "max": 100, "step": 1, "min-angle": 135, "max-angle": 45}}, on={"drag": "steam.set", "drag-end": "steam.set"}, **dead))
    out.append(box("clock", CX, CY, 84, 84, drag={"mode": "relative", "slop": "1mm", "angle": {"set": "wake", "min": 0, "max": 720, "step": 5, "cyclic": True}}, on={"drag-end": "wake.set"}, **dead))
    out.append(box("timer", CX, 112, 84, 48, style={"while": [{"state": "pressed", "background-opacity": 0}]}, on={"tap": {"set": {"timer": "{!timer}"}, "emit": "timer.set"}}, **dead))
    out.append(box("power", 146, 184, 150, 90, style={"while": [{"state": "pressed", "background-opacity": 0}]}, on={"tap": {"set": {"on": "{!on}"}, "emit": "power.set"}}, **dead))
    return out

def build(w):
    back = Group("kitchen"); wall(back); shadow = Group("lever_shadow"); lever_shadow(shadow)
    machine = Group("machine"); machine.b["full"] = ease("water", 900); hopper(machine); tank(machine); boiler(machine); gauge(machine); head(machine); tray(machine)
    hour = Group("hour"); clock(hour, w); say = Group("words"); figures = words(say, w)
    needle = Group("needle"); needle.b["now"] = ease("bar", 300, "linear"); a = "(135+now*2.25)"
    needle.line("l_needle", [(f"118-10*cos({a})", f"306-10*sin({a})"), (f"118+33*cos({a})", f"306+33*sin({a})")]); needle.disc("ink", 118, 306, 5)
    inside = Group("piston"); piston(inside); wheel = Group("knob"); knob(wheel); cups = Group("cups"); cups.b.update({f"e{k}": ease(f"cup == {k}", 620) for k in range(3)}); cups.b.update({f"q{k}": "{1-max(%s)*0.01}" % ",".join(f"p{j}" for j in range(3) if j != k) for k in range(3)})
    for k in (2, 1, 0): cup(cups, k)
    pour = Group("pour"); coffee(pour); arm = Group("arm"); lever_arm(arm); cloud = Group("cloud"); steam(cloud)
    last = Group("silent"); last.box("veil", 0, 0, 480, 480)
    for k, t in enumerate(w["none"]): text(last, "ink", t, 397, 306 + k * 24, 20, w="SemiBold")
    enamel = [{"type": "box", "class": "enamel", "width": size(256), "height": size(292), "at": [pct(108), pct(258)]}, {"type": "box", "class": "plinth", "width": size(410), "height": size(26), "at": [pct(200), pct(391)]}]
    doc = tidy({"lumilang": 1, "id": "lever_espresso", "classes": dict(CLASSES), "components": {"figure": number_component(2, False), "rolling": number_component(2, True)},
        "root": {"type": "box", "width": "fill", "height": "fill", "children": [back.node(), shadow.node(), *enamel, machine.node(), hour.node(), say.node(), *figures, *beside(w), needle.node(), inside.node(), wheel.node(), cups.node(), pour.node(hidden="{!shot || !online}"), arm.node(), cloud.node(hidden="{steam == 0 || !online || !on}"), last.node(hidden="{online}"), *touch()]}})
    doc["classes"].update(RAMPS); return doc

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: build(EN), STATE, docs={"de": lambda: build(DE)}, extra={f"lever_espresso-{name}.state.json": {**STATE, **more} for name, more in MORE.items()}))
