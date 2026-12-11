#!/usr/bin/env python3
"""Generate parking_apron.lumi.json - a garage parking aid as an airport
marshaller on a wet stand at night: his lit wands are the signal.

One state key, `d`, the distance to the stop line in cm (above 0 still to go, below 0 past it).
Zones: d > 100 keep coming; 15 < d <= 100 slow down; -15 <= d <= 15 stop; d < -15 back up.

All geometry is written in px of the 800x480 board and turned into percent here. The marshaller lives in a
4:3 frame (640x480 on that board, 428x320 and 320x240 on the smaller ones) so he keeps his proportions.
"""
import hashlib
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import tidy  # noqa: E402
from _parking import ellipse_arc, parking  # noqa: E402

# ---------------------------------------------------------------- palette (art in hex: a night picture)
SKY_TOP, SKY_MID, SKY_LOW = '#02040a', '#07112a', '#14284a'
TAR_FAR, TAR_MID, TAR_NEAR = '#1a2b4b', '#0a111f', '#04060b'
HAZE, HAZE_HOT = '#27467e', '#3d68b0'
INK = '#060a15'
YELLOW = '#e2bb1e'
BLUE, BLUE_HOT, BLUE_HALO = '#3f7dff', '#d8e8ff', '#1f55e0'
LIME, LIME_SHADE, LIME_LOW = '#70841a', '#566712', '#4d5c10'
TAPE, TAPE_LOW = '#bcc6d6', '#76839b'
NAVY, NAVY_RIM = '#111a2e', '#1e2c4d'
SKIN, SKIN_SHADE = '#b58a6c', '#74523f'
GLOVE, GLOVE_HI = '#161d2c', '#2c3854'
GO, SLOW, STOP = ('#22e08a', '#e4fff1'), ('#ff9f1c', '#fff1cf'), ('#ff2f22', '#ffe3de')   # core, hot
PILL = '60mm'

classes = {}


def C(**props):
    """A class for this exact paint; its name follows from the paint, so a rebuild keeps the names."""
    p = {k.replace('_', '-'): v for k, v in props.items()}
    digest = hashlib.md5(json.dumps(p, sort_keys=True).encode()).hexdigest()
    n = 3
    while classes.get('c' + digest[:n], p) != p:      # two paints with the same short name: lengthen this one
        n += 1
    classes['c' + digest[:n]] = p
    return 'c' + digest[:n]


def fill(color, op=None):
    return C(fill_color=color) if op is None else C(fill_color=color, opacity=op)


def r2(v):
    v = round(float(v), 2)
    return int(v) if v == int(v) else v


def r1(v):
    v = round(float(v), 1)
    return int(v) if v == int(v) else v


def pct(v):
    return '%s%%' % r2(min(100.0, max(0.01, v)))


def mix(a, b, t):
    a = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    b = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return '#%02x%02x%02x' % tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


class Frame:
    """A box of the 800x480 picture, in px: x0, y0 its top left, w and h its size. Turns px into percent."""

    def __init__(self, x0, y0, w, h):
        self.x0, self.y0, self.w, self.h = x0, y0, w, h

    def x(self, px):
        return (px - self.x0) / self.w * 100.0

    def y(self, px):
        return (px - self.y0) / self.h * 100.0

    def pt(self, p):
        return [r1(min(100.0, max(0.0, self.x(p[0])))), r1(min(100.0, max(0.0, self.y(p[1]))))]

    def poly(self, pts, color, op=None, **kw):
        return dict({'type': 'polygon', 'class': fill(color, op), 'points': [self.pt(p) for p in pts]}, **kw)

    def box(self, cx, cy, w, h, color, op=None, rad=None, cls=None, **kw):
        paint = {'background_color': color}
        if op is not None:
            paint['opacity'] = op
        if rad:
            paint['border_radius'] = rad
        node = {'type': 'box', 'class': cls or C(**paint), 'at': [r2(self.x(cx)), r2(self.y(cy))],
                'width': pct(w / self.w * 100.0), 'height': pct(h / self.h * 100.0)}
        return dict({k: v for k, v in node.items() if v != '100%'}, **kw)

    def glow(self, cx, cy, w, h, color, op, **kw):
        """A soft light as a plain box (never a shapes child): the ellipse inscribed in the box, so a round
        light is a square box."""
        return dict({'type': 'box', 'class': C(background_color=color, background_opacity=op, fill_glow=100),
                     'at': [r2(self.x(cx)), r2(self.y(cy))],
                     'width': pct(w / self.w * 100.0), 'height': pct(h / self.h * 100.0)}, **kw)


ROOT = Frame(0, 0, 800, 480)
FIG = Frame(80, 0, 640, 480)          # the marshaller's frame
CX = 400.0
HOR = 288.0                            # horizon, behind his chest
BAR_Y = 405.0                          # the stop bar


def sized(node, **kw):
    """kw: key=(compact, regular, wide), as a base value and a when patch."""
    for k, v in kw.items():
        node[k.replace('_', '-')] = v[0]
    node['when'] = {'regular': {k.replace('_', '-'): v[1] for k, v in kw.items()},
                    'wide': {k.replace('_', '-'): v[2] for k, v in kw.items()}}
    return node


# ---------------------------------------------------------------- the night: sky, wet tarmac, far world
# ten bar lamps in one repeat: i 0-4 right of the centre line, 5-9 left, outermost first; 55 px apart
LAMP_X = '{50+(1-2*floor(i/5))*(40.63-6.88*(i%5))}'
LAMP_LIT = 'd>100-17*(i%5)'            # hidden test: a pair lights for every 17 cm of the slow zone
# eight blue edge lights in one repeat: four a side, each 0.68 times as far down the picture as the last
EQ = 'pow(0.68,i%4)'
EDGE_X = '{50+(1-2*floor(i/4))*39.5*%s}' % EQ
EDGE_Y = '60+20.83*%s' % EQ


def edge(dy, w, h, cls):
    """A part of an edge light: dy px under it, w by h px, all scaled with its nearness."""
    y = '{%s+%s*%s}' % (EDGE_Y, r2(dy / 4.8), EQ) if dy else '{%s}' % EDGE_Y
    return {'type': 'box', 'class': cls, 'at': {'x': EDGE_X, 'y': y},
            'width': '{(%s+%s*%s)*1%%}' % (r2(w[0] / 8.0), r2(w[1] / 8.0), EQ),
            'height': '{(%s+%s*%s)*1%%}' % (r2(h[0] / 4.8), r2(h[1] / 4.8), EQ)}


def backdrop_glows():
    return [
        ROOT.glow(CX, HOR, 400, 400, HAZE, 52),           # haze on the horizon: his cap and shoulders get an edge
        ROOT.glow(CX, HOR + 4, 216, 216, HAZE_HOT, 38),
        ROOT.glow(770, 229, 46, 46, '#bcd4ff', 28),       # the far mast
        ROOT.glow(52, 196, 20, 20, '#ff5a4a', 34),        # the tower's obstruction light
        {'type': 'repeat', 'count': 8, 'children': [
            edge(0, (8, 30), (8, 30), C(background_color=BLUE_HALO, background_opacity=56, fill_glow=100))]},
    ]


def backdrop():
    s = []
    R = ROOT
    for x, y, op in [(34, 30, 60), (150, 44, 60), (232, 22, 40), (268, 92, 40), (322, 40, 60),
                     (486, 26, 40), (548, 66, 40), (40, 130, 40)]:
        s.append(R.box(x, y, 2, 2, '#b9c9ea', op))
    # three thin bands of cloud, lit from below by the airfield
    for pts in ([(20, 250), (150, 244), (300, 247), (250, 252), (90, 254)],
                [(500, 231), (620, 225), (790, 229), (730, 234), (560, 236)]):
        s.append(R.poly(pts, HAZE_HOT, 7))
    # control tower, far left, low
    s.append(R.poly([(47, 284), (49, 226), (55, 226), (57, 284)], INK))
    s.append(R.poly([(40, 226), (37, 212), (67, 212), (64, 226)], INK))
    s.append(R.box(52, 219, 23, 6, '#7fb6e8', 42))
    s.append(R.box(52, 210.5, 34, 4, INK))
    s.append(R.box(52, 203, 1.6, 13, INK))
    s.append(R.box(52, 196, 2.6, 2.6, '#ff8a7a'))
    # one floodlight mast, far right, under the sign
    s.append(R.box(770, 257, 2.2, 56, INK))
    s.append(R.box(770, 229, 15, 4.5, INK))
    s.append(R.box(770, 231.5, 12, 3, '#eef4ff'))
    # tail fin of a parked aircraft
    s.append(R.poly([(688, 285), (721, 240), (737, 240), (729, 285)], INK))
    s.append(R.poly([(688, 285), (721, 240), (725, 240), (694, 285)], NAVY_RIM))
    # terminal roofline and a broken row of warm windows
    s.append(R.poly([(0, 292), (0, 281), (46, 281), (46, 277), (150, 277), (150, 283), (262, 283), (262, 274),
                     (330, 274), (330, 281), (500, 281), (500, 278), (590, 278), (590, 284), (800, 284),
                     (800, 292)], INK))
    s.append({'type': 'repeat', 'count': 22, 'children': [
        {'type': 'box', 'class': C(background_color='#ffd9a3', opacity=40), 'at': {'x': '{2+i*4.5}', 'y': 59.7},
         'width': '1.4%', 'height': '0.42%', 'hidden': '{i%5==3||abs(i-10.5)<2}'}]})
    # wet sheen: two hairline glints along the horizon
    s.append(R.box(CX, 293.5, 800, 1.5, '#4a6ca8', 26))
    s.append(R.box(CX, 299, 800, 1, '#4a6ca8', 13))
    # stand boundary lines, converging on the vanishing point
    for sg in (-1, 1):
        s.append(R.poly([(CX + sg * 3.10 * 6, 294), (CX + sg * 3.22 * 6, 294),
                         (CX + sg * 400, HOR + 400 / 3.22), (CX + sg * 400, HOR + 400 / 3.10)], '#7b8aa8', 20))
    # the mast's light on the wet ground
    for y, w, op in [(297, 14, 22), (304, 10, 13), (313, 7, 7)]:
        s.append(R.box(770, y, w, 2, '#bcd4ff', op))
    # stop bar: thin worn paint, broken where the lamps sit
    lamps = [105 + 55 * k for k in range(5)]
    cuts = sorted([-372] + [sg * x + e for sg in (-1, 1) for x in lamps for e in (-29, 29)] + [372])
    for a, b in zip(cuts[0::2], cuts[1::2]):
        if b - a > 6 and not (a < 0 < b):
            s.append(R.poly([(CX + a, BAR_Y - 2.6), (CX + b, BAR_Y - 2.6), (CX + b + 1, BAR_Y + 3),
                             (CX + a - 1, BAR_Y + 3)], '#8f7a1d', 62))
    # ten lamp housings: steel ring, dark lens, a glint
    s.append({'type': 'repeat', 'count': 10, 'children': [
        lamp_part(0, 50, 20, C(background_color='#3f4758', border_radius=PILL)),
        lamp_part(0, 44, 15, C(background_color='#080b11', border_radius=PILL)),
        lamp_part(0.5, 34, 10, C(background_color='#141b29', border_radius=PILL)),
        lamp_part(-2, 10, 2.6, C(background_color='#3a4660', border_radius=PILL), dx=-1)]})
    # blue edge lights: a few glints on the wet ground under each, the core, a hot point
    s.append({'type': 'repeat', 'count': 8, 'children': [
        edge(11, (2, 9), (0.8, 1.6), C(background_color=BLUE, opacity=44)),
        edge(18, (1.6, 7), (0.8, 1.6), C(background_color=BLUE, opacity=26)),
        edge(27, (1.2, 5), (0.8, 1.4), C(background_color=BLUE, opacity=13)),
        edge(0, (4.4, 6.8), (4.4, 6.8), C(background_color=BLUE, border_radius=PILL)),
        edge(0, (2, 3), (2, 3), C(background_color=BLUE_HOT, border_radius=PILL))]})
    return s


def lamp_part(dy, w, h, cls, dx=0, frame=ROOT, **kw):
    """A part of a bar lamp, in the repeat over the ten lamps: dy px under the bar, w by h px."""
    x = LAMP_X if not dx else LAMP_X[:-1] + '%+g}' % dx
    return dict({'type': 'box', 'class': cls, 'at': {'x': x, 'y': r2(frame.y(BAR_Y + dy))},
                 'width': pct(w / frame.w * 100.0), 'height': pct(h / frame.h * 100.0)}, **kw)


for z, (core, hot) in (('s', SLOW), ('r', STOP)):
    classes.update({
        z + '2': {'background-color': core, 'border-radius': PILL, 'opacity': 13},
        z + '1': {'background-color': core, 'border-radius': PILL, 'opacity': 30},
        z + 'c': {'background-color': core, 'border-radius': PILL},
        z + 'h': {'background-color': hot, 'border-radius': PILL},
        z + 'a': {'background-color': core, 'border-radius': PILL, 'opacity': 46},
        z + 'b': {'background-color': core, 'border-radius': PILL, 'opacity': 30},
        z + 'd': {'background-color': core, 'border-radius': PILL, 'opacity': 18},
        z + 'e': {'background-color': core, 'border-radius': PILL, 'opacity': 9},
    })


def lamps():
    """The lit bar: amber lamps close on the centre line through the slow zone, a pair for every 17 cm; at
    and past the line all ten are red. Under each lit lamp its light lies broken on the wet ground."""
    def pick(part):
        return "{d>15?'s%s':'r%s'}" % (part, part)
    lit = '{%s}' % LAMP_LIT
    still = '{%s||d<-15}' % LAMP_LIT           # past the line the hot centres flash, in a group of their own
    kids = [lamp_part(0, 104, 44, pick('2'), hidden=lit),
            lamp_part(0, 72, 29, pick('1'), hidden=lit),
            lamp_part(0, 40, 12.5, pick('c'), hidden=lit),
            lamp_part(-0.6, 21, 5, pick('h'), hidden=still)]
    for dy, w, h, part in [(16, 31, 3.5, 'a'), (24.5, 26, 4, 'b'), (35, 20, 4.5, 'd'), (47.5, 14, 5, 'e')]:
        kids.append(lamp_part(dy, w, h, pick(part), hidden=still))
    return {'type': 'shapes', 'at': [50, 50], 'width': '100%', 'height': '100%', 'hidden': '{d>100}',
            'children': [{'type': 'repeat', 'count': 10, 'children': kids}]}


STRIP = Frame(0, 384, 800, 96)        # the ground in front of the bar: the only part that moves past the line


def back_ground():
    """Past the line: chevrons light one after another toward the nose, and the bar flashes with them.
    The beat is 300 ms; in step 3 of 4 everything is lit, in step 0 nothing."""
    step = 'floor(g.uptime/300)%4'
    kids = [{'type': 'repeat', 'count': 10, 'children': [
        lamp_part(-0.6, 21, 5, 'rh', frame=STRIP, hidden='{%s==0}' % step)]}]
    for n, (y, w, h, th, xc) in enumerate([(425, 46, 11, 7, 206), (446, 70, 16, 10, 240)]):
        for sg in (-1, 1):
            x = CX + sg * xc
            kids.append(STRIP.poly([(x - w, y), (x, y + h), (x + w, y), (x + w, y + th), (x, y + h + th),
                                    (x - w, y + th)], '#ffc9bf', 88, hidden='{%s<%d}' % (step, n + 1)))
    return {'type': 'shapes', 'at': [50, r2(ROOT.y(STRIP.y0 + STRIP.h / 2))], 'width': '100%',
            'height': pct(STRIP.h / 4.8), 'hidden': '{d>=-15}', 'children': kids}


# ---------------------------------------------------------------- the marshaller
UNIT = 6.72                 # one unit of the figure's own grid, in px of the 800x480 board
SX, SY = 54.0, 270.0        # shoulder joint, px from the centre line and from the top
UPPER, FORE, WAND = 70.5, 64.0, 198.0


def T(dx, y):
    """A point of the figure's grid in px (dx from the centre line, shoulders at y 44)."""
    return (CX + dx * UNIT, SY + (y - 44.0) * UNIT)


def FP(half, color, op=None, **kw):
    """A polygon from its right half, points (dx, y) in units, mirrored to the left."""
    return FIG.poly([T(dx, y) for dx, y in half] + [T(-dx, y) for dx, y in reversed(half)], color, op, **kw)


def FB(dx, y, w, h, color, op=None, rad=None):
    x, yy = T(dx, y)
    return FIG.box(x, yy, w * UNIT, h * UNIT, color, op, rad)


TORSO = [(2.4, 41.6), (5.6, 42.3), (8.7, 44.8), (8.5, 48.5), (7.7, 54), (7.1, 60.5), (7.5, 65.2), (3, 66)]
THIGH_RIM = [(7.4, 63), (7.7, 70), (7.9, 78), (6.7, 78), (6.5, 70), (6.3, 63)]


def torso():
    s = []
    # thighs, cut by the bottom edge; a lighter outer plane
    for sg in (-1, 1):
        s.append(FIG.poly([T(sg * dx, y) for dx, y in
                           [(1.5, 63.5), (7.4, 63), (7.7, 70), (7.9, 78), (2.7, 78), (2.0, 70)]], NAVY))
        s.append(FIG.poly([T(sg * dx, y) for dx, y in THIGH_RIM], NAVY_RIM))
    # neck, then the jacket: a shade plane on one side, darker below the waist band
    s.append(FIG.poly([T(-1.9, 39.4), T(1.9, 39.4), T(2.4, 42), T(-2.4, 42)], SKIN_SHADE))
    s.append(FP(TORSO, LIME))
    s.append(FIG.poly([T(dx, y) for dx, y in [(4.6, 42.1), (5.6, 42.3), (8.7, 44.8), (8.5, 48.5), (7.7, 54),
                                             (7.1, 60.5), (7.5, 65.2), (4.4, 65.8), (4.9, 54)]], LIME_SHADE, 70))
    s.append(FP([(7.1, 60.5), (7.5, 65.2), (3, 66)], LIME_LOW, 80))
    s.append(FIG.poly([T(-2.4, 41.6), T(2.4, 41.6), T(0, 46.2)], NAVY))
    for sg in (-1, 1):
        s.append(FIG.poly([T(sg * 2.3, 41.5), T(sg * 3.7, 42.0), T(sg * 1.5, 46.9), T(sg * 0.2, 45.9)],
                          mix(LIME, '#ffffff', 0.16) if sg < 0 else LIME))
    # retroreflective tape: two braces, chest band, waist band, each band with a shade line under it
    for sg in (-1, 1):
        s.append(FIG.poly([T(sg * 3.2, 42.0), T(sg * 5.0, 42.5), T(sg * 5.2, 53.2), T(sg * 3.4, 53.2)],
                          TAPE if sg < 0 else mix(TAPE, TAPE_LOW, 0.5)))
    s.append(FP([(7.8, 53.2), (7.6, 55.0)], TAPE))
    s.append(FP([(7.6, 55.0), (7.55, 55.45)], TAPE_LOW))
    s.append(FP([(7.3, 58.4), (7.12, 60.2)], TAPE))
    s.append(FP([(7.12, 60.2), (7.1, 60.6)], TAPE_LOW))
    s.append(FB(0, 55.6, 0.28, 19.2, LIME_SHADE))
    # a radio microphone clipped to his chest
    s.append(FB(6.5, 45.9, 0.3, 1.9, INK))
    s.append(FB(6.2, 47.9, 1.6, 2.7, INK))
    s.append(FB(6.2, 47.3, 1.0, 0.45, '#3a4660'))
    return s


def head():
    """Ear-defender band, face with one plane of shadow, cap, brim and its shadow, ear cups, shoulders."""
    s = []
    hy = 37.5
    s.append(FIG.poly([T(dx, y) for dx, y in ellipse_arc(0, 37.6, 5.3, 6.4, 180, 360, 7)]
                      + [T(dx, y) for dx, y in ellipse_arc(0, 37.6, 4.7, 5.8, 360, 180, 7)], '#8f720d'))
    s.append(FIG.poly([T(dx, y) for dx, y in ellipse_arc(0, hy, 3.5, 4.4, 0, 337.5, 16)], SKIN))
    s.append(FIG.poly([T(dx, y) for dx, y in ellipse_arc(0, hy, 3.5, 4.4, -80, 80, 9)]
                      + [T(0.25, 41.6), T(0.25, 40.0), T(-0.55, 39.55), T(-0.75, 39.0), T(0.3, 38.2),
                         T(0.3, 34.2)], SKIN_SHADE))
    s.append(FB(-0.2, 40.5, 1.7, 0.26, SKIN_SHADE))
    s.append(FIG.poly([T(dx, y) for dx, y in ellipse_arc(0, 36.0, 3.85, 4.75, 180, 360, 9)], '#0f1930'))
    s.append(FP([(4.2, 35.5), (4.9, 36.8)], INK))
    s.append(FB(0, 37.6, 6.5, 1.6, '#2b1f20', 60))
    for sg in (-1, 1):
        s.append(FB(sg * 4.75, 38.0, 2.7, 5.0, '#c9a216' if sg < 0 else '#a8860f', rad=PILL))
        s.append(FB(sg * 5.2, 38.0, 1.1, 3.5, '#8f720d', rad=PILL))
        s.append(FIG.box(CX + sg * SX, SY, 31, 31, LIME if sg < 0 else LIME_SHADE, rad=PILL))
    return s


def capsule(t0, t1, r0, r1_, c0, c1):
    return [(t0 - c0, -r0 * 0.55), (t0, -r0), (t1, -r1_), (t1 + c1, -r1_ * 0.55), (t1 + c1, r1_ * 0.55),
            (t1, r1_), (t0, r0), (t0 - c0, r0 * 0.55)]


# limb parts in their own axes: t along the limb from its joint, r across it (px)
P_UPPER = capsule(0, UPPER, 15, 13, 9, 9)
P_FORE = capsule(0, 60, 13, 10.5, 8, 5)
P_CUFF = [(40, -12), (51, -11.3), (51, 11.3), (40, 12)]
P_GRIP = [(-17, -5), (-14, -6.5), (28, -6.5), (28, 6.5), (-14, 6.5), (-17, 5)]
P_COLLAR = [(26, -12), (34, -14), (34, 14), (26, 12)]
P_CONE = [(34, -14), (WAND, -10.5), (WAND + 5, -8), (WAND + 8, -3), (WAND + 8, 3), (WAND + 5, 8),
          (WAND, 10.5), (34, 14)]
P_HOT = [(40, 0), (47, -5.4), (WAND - 5, -4), (WAND + 2, 0), (WAND - 5, 4), (47, 5.4)]
P_HALO1 = [(27, -11), (36, -18.5), (WAND + 2, -15.5), (WAND + 13, -8), (WAND + 13, 8), (WAND + 2, 15.5),
           (36, 18.5), (27, 11)]
P_HALO2 = [(21, -15), (33, -25), (WAND + 4, -21.5), (WAND + 19, -11), (WAND + 19, 11), (WAND + 4, 21.5),
           (33, 25), (21, 15)]
P_HALO3 = [(14, -19), (30, -32.5), (WAND + 5, -28), (WAND + 26, -14), (WAND + 26, 14), (WAND + 5, 28),
           (30, 32.5), (14, 19)]
P_FIST = [(-13, -8), (-8, -14), (8, -14), (13, -8), (13, 8), (8, 14), (-8, 14), (-13, 8)]
P_THUMB = [(-7, -1), (8, 3), (10.5, -2.5), (-4.5, -7)]
# the boxes the moving parts turn in: (t of the box centre, width across, height along), px
B_UPPER, B_FORE = (35.0, 34.0, 90.0), (28.5, 28.0, 77.0)
B_GRIP, B_LIT = (8.0, 30.0, 56.0), (120.0, 68.0, 216.0)      # the handle with its fist; the lit cone and its halos
PIVOT = 30.0                # the beckoning cone turns about its collar, this far along the wand from the hand


def direction(deg):
    a = math.radians(deg)
    return math.sin(a), -math.cos(a)      # 0 is straight up, positive leans outward (clockwise on the right)


def joints(a, v):
    ux, uy = direction(a)
    vx, vy = direction(v)
    ex, ey = SX + UPPER * ux, SY + UPPER * uy
    return (SX, SY), (ex, ey), (ex + FORE * vx, ey + FORE * vy)


def place(pts, pivot, deg, sg):
    """Limb points (t, r) at a pivot (px from the centre line, y), turned by deg; sg -1 mirrors to the left."""
    dx, dy = direction(deg)
    return [(CX + sg * (pivot[0] + t * dx - r * dy), pivot[1] + t * dy + r * dx) for t, r in pts]


def looks(core, hot):
    """The paints of one zone: three halos from the widest in, cone, hot core, lit sleeve, lit cuff, thumb, rim."""
    return {'3': fill(core, 11), '2': fill(core, 25), '1': fill(core, 46), 'c': fill(core), 'h': fill(hot),
            's': fill(mix(LIME, core, 0.14)), 't': fill(mix(TAPE, core, 0.45)),
            'm': fill(mix(GLOVE_HI, core, 0.1)), 'r': fill(core, 32)}


LOOK = {'g': looks(*GO), 's': looks(*SLOW), 'r': looks(*STOP)}
UP_L, UP_R = fill(LIME), fill(mix(LIME, LIME_SHADE, 0.6))
K_GRIP, K_COLLAR, K_FIST = fill('#1b2231'), fill('#9aa6bc'), fill(GLOVE)
LIT_PARTS = [(P_HALO3, '3'), (P_HALO2, '2'), (P_HALO1, '1'), (P_CONE, 'c'), (P_HOT, 'h')]
GRIP_PARTS = [(P_GRIP, K_GRIP), (P_COLLAR, K_COLLAR), (P_FIST, K_FIST), (P_THUMB, 'm')]
WAND_PARTS = LIT_PARTS[:3] + GRIP_PARTS[:2] + LIT_PARTS[3:] + GRIP_PARTS[2:]


def cls_of(key, zone):
    """A class name for a part: a fixed one, or the zone's paint; zone 'gs' picks green or amber by d."""
    if len(key) > 1:
        return key
    if zone == 'gs':
        return "{d>100?'%s':'%s'}" % (LOOK['g'][key], LOOK['s'][key])
    return LOOK[zone][key]


def lit(pts, zone, key, **kw):
    return dict({'type': 'polygon', 'class': cls_of(key, zone), 'points': [FIG.pt(p) for p in pts]}, **kw)


def arms_static(a, v, zone, cuffs=True):
    """Upper arms, forearms and cuffs at a fixed pose, as literal shapes."""
    sh, el, _ = joints(a, v)
    s = [lit(place(P_UPPER, sh, a, sg), zone, UP_L if sg < 0 else UP_R) for sg in (-1, 1)]
    for sg in (-1, 1):
        s.append(lit(place(P_FORE, el, v, sg), zone, 's'))
        if cuffs:
            s.append(lit(place(P_CUFF, el, v, sg), zone, 't'))
    return s


def wands_static(a, v, w, zone):
    """Both wands and the fists on them at a fixed pose, back to front: halos of both, then the solids."""
    hand = joints(a, v)[2]
    return [lit(place(pts, hand, w, sg), zone, key) for pts, key in WAND_PARTS for sg in (-1, 1)]


def rims(zone):
    """The wands' colour picked up on the cap and the shoulders."""
    half = [(2.4, 41.6), (5.6, 42.3), (8.7, 44.8), (8.6, 45.9), (5.5, 43.3), (2.4, 42.6)]
    return [lit([T(dx, y) for dx, y in ellipse_arc(0, 36.0, 3.85, 4.75, 200, 340, 7)]
                + [T(dx, y) for dx, y in ellipse_arc(0, 36.9, 3.4, 4.2, 340, 200, 7)], zone, 'r'),
            lit([T(dx, y) for dx, y in half] + [T(-dx, y) for dx, y in reversed(half)], zone, 'r')]


# The pose. Angles in degrees from straight up, positive outward: a the upper arm, v the forearm, w the wand.
A_GO, V_GO = 143.0, 50.0
A_END, V_END = 120.0, -24.0            # the end of the slow zone: the tips meet over his cap
SLOW_T = 'clamp((100-d)/85,0,1)'
A_SLOW = '%s-%s*%s' % (r2(A_GO), r2(A_GO - A_END), SLOW_T)
V_SLOW = '%s-%s*%s' % (r2(V_GO), r2(V_GO - V_END), SLOW_T)
BECKON = '%s-14*(1-abs(g.uptime%%1200/600-1))' % r2(V_GO)     # the wrists flick the wands inward


def reach(hx, hy):
    """Arm angles that put the hand at hx, hy (px from the centre line, from the top), elbow outward."""
    dx, dy = hx - SX, hy - SY
    dist = math.hypot(dx, dy)
    at_s = math.degrees(math.acos((UPPER ** 2 + dist ** 2 - FORE ** 2) / (2 * UPPER * dist)))
    ang = math.radians(math.degrees(math.atan2(dy, dx)) - at_s * (1 if dy > 0 else -1))
    ex, ey = SX + UPPER * math.cos(ang), SY + UPPER * math.sin(ang)
    return math.degrees(math.atan2(ex - SX, -(ey - SY))), math.degrees(math.atan2(hx - ex, -(hy - ey)))


# stop: the wands cross at the middle of their lit length, over his cap
X_W, X_T, X_Y = -52.0, 120.0, 97.0
X_HAND = (-X_T * direction(X_W)[0], X_Y - X_T * direction(X_W)[1])
POSE_STOP = reach(*X_HAND) + (X_W,)
# back up: both fists at the chest, the wands level
POSE_BACK = reach(18.0, 306.0) + (90.0,)


def turning(frame, pts, cls, box, x, y, rot, sg):
    """A limb part as a polygon in its own box, placed and turned by expressions. x, y: the box centre in px
    as (constant, [(factor, 'sin(..)' or 'cos(..)'), ...]), x from the centre line; rot: the angle as text.
    sg 1 is his left arm (right in the picture), -1 the other; 0 builds both from a repeat of two."""
    tc, bw, bh = box
    pts = [[r1(50 + (sg or 1) * r / bw * 100.0), r1(50 - (t - tc) / bh * 100.0)] for t, r in pts]
    assert all(0 <= v <= 100 for p in pts for v in p), (box, pts)

    def expr(c, terms, scale):
        out = '%s' % r2(c)
        for f, fn in terms:
            out += '%s%s*%s' % ('+' if f * scale >= 0 else '-', r2(abs(f * scale)), fn)
        return out
    ex = expr(x[0] * 100.0 / frame.w, x[1], 100.0 / frame.w)
    mid = r2(frame.x(CX))
    node = {'type': 'polygon', 'class': cls, 'points': pts,
            'at': {'x': '{%s+(1-2*i)*(%s)}' % (mid, ex) if not sg else '{%s%s(%s)}' % (mid, '+' if sg > 0 else '-', ex),
                   'y': '{%s}' % expr(frame.y(y[0]), y[1], 100.0 / frame.h)},
            'width': pct(bw / frame.w * 100.0), 'height': pct(bh / frame.h * 100.0),
            'rotate': '{(1-2*i)*(%s)}' % rot if not sg else '{%s}' % (rot if sg > 0 else '-(%s)' % rot)}
    node = {k: v for k, v in node.items() if v != '100%'}
    return node if sg else {'type': 'repeat', 'count': 2, 'children': [node]}


SA, CA, SV, CV = ('%s(%s)' % (f, e) for e in (A_SLOW, V_SLOW) for f in ('sin', 'cos'))


def arms_moving():
    """Keep coming and slow down: the arms follow d. Each part is one polygon in a box of its own, carried
    round the chain by `at` and turned by `rotate`; green above 100 cm, amber below."""
    s = rims('gs')
    for sg in (-1, 1):
        s.append(turning(FIG, P_UPPER, UP_L if sg < 0 else UP_R, B_UPPER,
                         (SX, [(B_UPPER[0], SA)]), (SY, [(-B_UPPER[0], CA)]), A_SLOW, sg))
    for pts, key in ((P_FORE, 's'), (P_CUFF, 't')):
        s.append(turning(FIG, pts, cls_of(key, 'gs'), B_FORE, (SX, [(UPPER, SA), (B_FORE[0], SV)]),
                         (SY, [(-UPPER, CA), (-B_FORE[0], CV)]), V_SLOW, 0))
    return s


def hands_moving():
    """The wands' handles and the fists on them, drawn over the light: they hold still while the cones
    beckon."""
    out = FORE + B_GRIP[0]
    return [turning(FIG, pts, cls_of(key, 'gs'), B_GRIP, (SX, [(UPPER, SA), (out, SV)]),
                    (SY, [(-UPPER, CA), (-out, CV)]), V_SLOW, sg)
            for pts, key in GRIP_PARTS for sg in ((-1, 1) if pts is P_THUMB else (0,))]


def ground_glints():
    """Keep coming and slow down: each wand's colour lies in a few glints on the wet ground under it and
    slides with it; where the wands close over him the glints are behind him."""
    out = FORE + B_LIT[0]
    x = '{50+(1-2*i)*(%s+%s*%s+%s*%s)}' % (r2(SX / 6.4), r2(UPPER / 6.4), SA, r2(out / 6.4), SV)
    s = []
    for y, w, h, op in [(297.5, 92, 2.5, 20), (303.5, 72, 3, 14), (311.5, 50, 3.5, 9), (321.5, 30, 4, 5)]:
        s.append({'type': 'repeat', 'count': 2, 'children': [
            {'type': 'box', 'class': "{d>100?'%s':'%s'}" % (C(background_color=GO[0], opacity=op),
                                                         C(background_color=SLOW[0], opacity=op)),
             'at': {'x': x, 'y': r2(y / 4.8)}, 'width': pct(w / 6.4), 'height': pct(h / 4.8)}]})
    return s


def wands_moving():
    out = FORE + B_LIT[0]
    return [turning(FIG, pts, cls_of(key, 'gs'), B_LIT, (SX, [(UPPER, SA), (out, SV)]),
                    (SY, [(-UPPER, CA), (-out, CV)]), V_SLOW, 0) for pts, key in LIT_PARTS]


BECK = {1: Frame(CX + 116, 84, 204, 216), -1: Frame(CX - 320, 84, 204, 216)}


def beckon_group(sg):
    """One lit cone of the keep-coming pose in a small group of its own: only this reads the clock."""
    fr = BECK[sg]
    hand = joints(A_GO, V_GO)[2]
    ux, uy = direction(V_GO)
    px, py = hand[0] + PIVOT * ux, hand[1] + PIVOT * uy
    out = B_LIT[0] - PIVOT
    s = [turning(fr, pts, cls_of(key, 'g'), B_LIT, (px, [(out, 'sin(%s)' % BECKON)]),
                 (py, [(-out, 'cos(%s)' % BECKON)]), BECKON, sg) for pts, key in LIT_PARTS]
    return sized({'type': 'shapes', 'at': [r2(FIG.x(fr.x0 + fr.w / 2)), r2(FIG.y(fr.y0 + fr.h / 2))],
                  'hidden': '{d<=100||d>=350}', 'children': s}, width=(102, 136, 204), height=(108, 144, 216))


def group(children, hidden=None):
    g = {'type': 'shapes', 'at': [50, 50], 'width': '100%', 'height': '100%', 'children': children}
    if hidden:
        g['hidden'] = hidden
    return g


def figure():
    red = STOP[0]
    lit_legs = [FIG.poly([T(sg * dx, y) for dx, y in THIGH_RIM], red, 34) for sg in (-1, 1)]
    a, v, w = POSE_STOP
    cross = [(CX, X_Y - 19), (CX + 13, X_Y), (CX, X_Y + 19), (CX - 13, X_Y)]
    ab, vb, wb = POSE_BACK
    return [
        # stop only: the air behind him lit red by the crossed wands and the bar
        FIG.glow(CX, X_Y + 4, 470, 470, red, 56, hidden='{d>15||d<-15}'),
        FIG.glow(CX, X_Y, 250, 250, '#ff8a70', 44, hidden='{d>15||d<-15}'),
        group(ground_glints(), '{d<=15}'),
        group(torso() + head()),
        group(arms_moving(), '{d<=15}'),
        group(wands_moving(), '{d<=15||(d>100&&d<350)}'),
        beckon_group(-1), beckon_group(1),
        group(hands_moving(), '{d<=15}'),
        group([FP(TORSO, red, 21)] + lit_legs + rims('r') + arms_static(a, v, 'r') + wands_static(a, v, w, 'r')
              + [FIG.poly(cross, STOP[1])], '{d>15||d<-15}'),
        group(lit_legs + rims('r') + arms_static(ab, vb, 'r', cuffs=False) + wands_static(ab, vb, wb, 'r'),
              '{d>=-15}'),
    ]


# ---------------------------------------------------------------- the sign
SEG = {  # seven segments in a digit cell 0-1 wide and high: centre, kind, and which digits light it
    'a': ((0.5, 0.06), 'h', '%s!=1&&%s!=4'),
    'g': ((0.5, 0.5), 'h', '%s>1&&%s!=7'),
    'd': ((0.5, 0.94), 'h', '%s!=1&&%s!=4&&%s!=7'),
    'f': ((0.09, 0.28), 'v', '%s!=1&&%s!=2&&%s!=3&&%s!=7'),
    'b': ((0.91, 0.28), 'v', '%s!=5&&%s!=6'),
    'e': ((0.09, 0.72), 'v', '%s==0||%s==2||%s==6||%s==8'),
    'c': ((0.91, 0.72), 'v', '%s!=2'),
}


def led():
    """Three seven-segment digits and a minus bar; unlit segments stay as faint ghosts."""
    s = []
    half, tk = 0.34, 0.05

    def seg(x0, w, cx, cy, kind, cls):
        if kind == 'h':
            pts = [(cx - half, cy), (cx - half + 0.09, cy - tk), (cx + half - 0.09, cy - tk), (cx + half, cy),
                   (cx + half - 0.09, cy + tk), (cx - half + 0.09, cy + tk)]
        else:
            hv, tv = 0.19, 0.09
            pts = [(cx, cy - hv), (cx + tv, cy - hv + 0.05), (cx + tv, cy + hv - 0.05), (cx, cy + hv),
                   (cx - tv, cy + hv - 0.05), (cx - tv, cy - hv + 0.05)]
        return {'type': 'polygon', 'class': cls, 'points': [[r1(x0 + px * w), r1(py * 100)] for px, py in pts]}
    s.append(seg(0, 13, 0.5, 0.5, 'h', "{d<0?'on':'off'}"))
    # a shapes group reads a binding named w or h as its own size, so the digits are named for their place
    digits = (('hundreds', '&&abs(d)>=100'), ('tens', '&&abs(d)>=10'), ('ones', ''))
    for digit_index, (name, gate) in enumerate(digits):
        for (cx, cy), kind, rule in SEG.values():
            test = rule % ((name,) * rule.count('%s'))
            s.append(seg(17 + digit_index * 29.5, 24, cx, cy, kind, "{(%s)%s?'on':'off'}" % (test, gate)))
    return sized({'type': 'shapes', 'binding': {'hundreds': '{wrap(floor(abs(d)/100),10)}',
                                                'tens': '{wrap(floor(abs(d)/10),10)}', 'ones': '{wrap(abs(d),10)}'},
                  'children': s}, width=(52, 76, 100), height=(18, 32, 42))


def sign():
    words = [('COME', '{d<=100}', 'w_go'), ('SLOW', '{d>100||d<=15}', 'w_go'),
             ('STOP', '{d>15||d<-15}', 'w_red'), ('BACK', '{d>=-15}', 'w_red')]
    header = sized({'type': 'row', 'class': ['hdr', "{d<=15?'hdr_red':''}"], 'width': 'fill', 'justify': 'center',
                    'align': 'center', 'gap': 0,
                    'children': [{'type': 'label', 'class': c, 'text': t, 'hidden': h} for t, h, c in words]},
                   height=(26, 28, 30))
    unit = {'type': 'label', 'class': 'unit', 'text': 'cm', 'hidden': True, 'when': {'wide': {'hidden': False}}}
    field = {'type': 'col', 'width': 'fill', 'align': 'center', 'justify': 'center', 'gap': 0, 'hidden': True,
             'when': {'regular': {'hidden': False}, 'wide': {'hidden': False}}, 'children': [led(), unit]}
    plate = sized({'type': 'col', 'class': 'plate', 'at': [50, 57], 'height': 'hug', 'children': [header, field]},
                  width=(76, 92, 120), padding=(2, 4, 5), gap=(0, 3, 4))
    post = sized({'type': 'box', 'children': [
        {'type': 'box', 'class': 'rod', 'at': [26, 9], 'width': 3, 'height': '18%'},
        {'type': 'box', 'class': 'rod', 'at': [74, 9], 'width': 3, 'height': '18%'},
        plate]}, width=(76, 92, 120), height=(44, 92, 128), margin_right=(3, 8, 14))
    return {'type': 'row', 'at': [50, 50], 'width': '100%', 'height': '100%', 'justify': 'end',
            'align': 'start', 'gap': 0, 'children': [post]}


classes.update({
    'sky': {'background-color': SKY_TOP, 'gradient-to': SKY_LOW, 'gradient-direction': 'to-bottom',
            'gradient-via': SKY_MID, 'gradient-via-at': 55, 'fill-dither': True},
    'tarmac': {'background-color': TAR_FAR, 'gradient-to': TAR_NEAR, 'gradient-direction': 'to-bottom',
               'gradient-via': TAR_MID, 'gradient-via-at': 30, 'fill-dither': True,
               'fill-pattern': 'streaks', 'fill-angle': 90, 'fill-color': '#86a8de', 'fill-alpha': 6,
               'fill-level': 28, 'fill-pitch': 7, 'fill-jitter': 60, 'fill-seed': 11, 'fill-grain': 1},
    'wash': {'background-color': '#2a0a12', 'gradient-to': STOP[0], 'gradient-direction': 'to-bottom',
             'gradient-via': '#a81c1a', 'gradient-via-at': 55, 'background-opacity': 62, 'fill-dither': True},
    'flood': {'background-color': '#2a0a12', 'gradient-to': STOP[0], 'gradient-direction': 'to-bottom',
              'gradient-via': '#a81c1a', 'gradient-via-at': 45, 'background-opacity': 64, 'fill-dither': True},
    'plate': {'background-color': '#07090d', 'border-color': YELLOW, 'border-width': 2, 'border-radius': '1mm'},
    'hdr': {'border-radius': '0.5mm'},
    'hdr_red': {'background-color': '#c8161e'},
    'w_go': {'color': '#ffd21a', 'font': 'title'},
    'w_red': {'color': '#ffffff', 'font': 'title'},
    'rod': {'background-color': '#1a2238'},
    'on': {'fill-color': '#ffd21a'},
    'off': {'fill-color': '#15130a'},
    'unit': {'font': 'caption', 'color': '#d5ae31'},     # no dimmer: under contrast Lc 60 on the plate it is hard to read
})


def full(children, **kw):
    return dict({'type': 'box', 'at': [50, 50], 'width': '100%', 'height': '100%', 'children': children}, **kw)


def scene():
    """Back to front: the night (cached), red on the ground, the lit bar, the chevrons, the marshaller, the sign."""
    back = full([
        {'type': 'box', 'class': 'sky', 'at': [50, 30.25], 'width': '100%', 'height': '60.5%'},
        {'type': 'box', 'class': 'tarmac', 'at': [50, 80], 'width': '100%', 'height': '40%'}]
        + backdrop_glows()
        + [{'type': 'shapes', 'width': '100%', 'height': '100%', 'children': backdrop()}], cache=True)
    wash = {'type': 'box', 'class': 'wash', 'at': [50, 80.2], 'width': '100%', 'height': '39.6%',
            'hidden': '{d>15||d<-15}'}
    flood = {'type': 'box', 'class': 'flood', 'at': [50, 80], 'width': '100%', 'height': '40%',
             'hidden': '{d>=-15}'}
    fig = sized({'type': 'box', 'at': [50, 50], 'children': figure()}, width=(320, 428, 640),
                height=(240, 320, 480))
    return [back, wash, flood, lamps(), back_ground(), fig, sign()]


def build_doc():
    return tidy({
        'lumilang': 1, 'id': 'parking_apron',
        '_doc': 'd is the distance to the stop line in cm: above 0 still to go, below 0 past the line.',
        'classes': classes,
        'root': {'type': 'box', 'width': 'fill', 'height': 'fill', 'background-color': TAR_NEAR,
                 'children': scene()}})


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc))
