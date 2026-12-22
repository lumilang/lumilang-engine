"""The drawing kit parts.py uses: shapely geometry as `path` children of an 800x480 shapes group, shading as repeats of
strokes, words as font outlines hinted to whole pixels. Needs shapely, fontTools and matplotlib; generate.py needs none."""
import functools
import json
import math
import os
import tempfile
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from matplotlib import ft2font as F
from shapely import affinity
from shapely.geometry import Point, Polygon, MultiPolygon, LineString, box as sbox
from shapely.geometry.polygon import orient
from shapely.ops import unary_union

FONTS = Path(os.environ.get('BIN_DAY_FONTS', '.'))      # the folder holding Brico.ttf (Bricolage Grotesque, SIL OFL 1.1)
CACHE = Path(tempfile.gettempdir()) / 'bin_day_fonts'
W, H = 800, 480
MAXCMD = 240


# ---- geometry helpers -------------------------------------------------------------------------------------------------
def R(x, y, w, h): return sbox(x, y, x + w, y + h)
def P(*pts): return Polygon(pts)
def C(x, y, r, n=None): return Point(x, y).buffer(r, quad_segs=n or max(4, int(r / 2)))
def ring(x, y, r, lw): return C(x, y, r).difference(C(x, y, r - lw))
def U(*g): return unary_union([x for x in g if x is not None and not x.is_empty])
def line(pts, lw, cap=2): return LineString(pts).buffer(lw / 2, cap_style=cap, join_style=2)
def move(g, dx, dy): return affinity.translate(g, dx, dy)
def scale(g, s, origin=(0, 0)): return affinity.scale(g, s, s, origin=origin)


def hatch(region, angle=0, pitch=4, lw=1, phase=0, taper=None):
    """parallel lines clipped to region; taper(t) in 0..1 across the region scales the line width (woodcut swell)"""
    if region.is_empty: return region
    minx, miny, maxx, maxy = region.bounds
    cx, cy = (minx + maxx) / 2, (miny + maxy) / 2
    L = math.hypot(maxx - minx, maxy - miny) / 2 + pitch
    out = []
    n = int(L / pitch) + 1
    for k in range(-n, n + 1):
        off = k * pitch + phase
        t = (off + L) / (2 * L)
        w = lw * (taper(t) if taper else 1)
        if w < 0.6: continue
        out.append(R(cx - L, cy + off - w / 2, 2 * L, w))
    g = affinity.rotate(U(*out), angle, origin=(cx, cy))
    return g.intersection(region)


def _box(xs, ys):
    minx, maxx, miny, maxy = min(xs), max(xs), min(ys), max(ys)
    cx = 2 * round((minx + maxx) / 4); cy = 6 * round((miny + maxy) / 12)
    hw = max(1, math.ceil(max(cx - minx, maxx - cx))); hh = max(1, math.ceil(max(cy - miny, maxy - cy)))
    return cx - hw, cy - hh, 2 * hw, 2 * hh, [round(cx / 8, 2), round(cy * 100 / 480, 2)]


def _e(v0, dv, n):
    """expression v0 + dv * (k + 0.5) / n, rounded"""
    a = round(v0 + dv * 0.5 / n, 3); b = round(dv / n, 4)
    return '{' + f'{a} + {b} * k' + '}' if b else a


def _poly_expr(c, scale=1.0, n=1):
    """c0 + c1 t + c2 t^2 with t = (i + .5) / n, times scale, as an expression"""
    c0, c1, c2 = (v * scale for v in c)
    c0 += c1 * 0.5 / n + c2 * 0.25 / n / n          # expand in i
    c1, c2 = c1 / n + c2 / n / n, c2 / n / n         # t = (i + .5)/n -> c0' + c1' i + c2' i^2
    c1 = c1  # (c2 * 2 * .5 / n / n folded above via c1 + c2 / n^2)
    parts = [f'{round(c0, 2):g}']
    if abs(c1) > 1e-4: parts.append(f'{round(c1, 3):g} * i')
    if abs(c2) > 1e-5: parts.append(f'{c2:.2g} * i * i')
    return ' + '.join(parts).replace('+ -', '- ')


def lines(p0, p1, q0, q1, n, w=1, ink='ink', a=(0, 0), b=(1, 1)):
    """n strokes from edge p0->p1 to edge q0->q1 (stroke i at t=(i+.5)/n), each from fraction a(t) to b(t) of its way;
    a and b are (value at t=0, value at t=1). One repeat: each stroke is a line across its own moving box."""
    def endpoint(f):
        out = []
        for c in (0, 1):
            P0, dP = p0[c], p1[c] - p0[c]; D0 = q0[c] - p0[c]; dD = (q1[c] - p1[c]) - (q0[c] - p0[c])
            f0, df = f[0], f[1] - f[0]
            out.append((P0 + f0 * D0, dP + f0 * dD + df * D0, df * dD))
        return out
    A, B = endpoint(a), endpoint(b)
    ev = lambda c, t: c[0] + c[1] * t + c[2] * t * t
    ts = [(k + 0.5) / n for k in range(n)]
    dxs = [ev(B[0], t) - ev(A[0], t) for t in ts]; dys = [ev(B[1], t) - ev(A[1], t) for t in ts]
    flat = max(abs(d) for d in dys) < 0.75; upright = max(abs(d) for d in dxs) < 0.75
    same = sum(dx * dy for dx, dy in zip(dxs, dys)) >= 0
    # with i for k: centre = (A + B) / 2 in percent of the 800x480 group; size = |B - A|
    mid = [tuple((A[c][j] + B[c][j]) / 2 for j in range(3)) for c in (0, 1)]
    dif = [tuple((B[c][j] - A[c][j]) for j in range(3)) for c in (0, 1)]
    if all(dxs[0] * d >= 0 for d in dxs): sx = 1 if dxs[0] >= 0 else -1
    else: sx = 0
    if all(dys[0] * d >= 0 for d in dys): sy = 1 if dys[0] >= 0 else -1
    else: sy = 0
    def size(c, sgn):
        e = _poly_expr(tuple(v * (sgn or 1) for v in dif[c]), 1, n)
        return '{' + (f'max(1, {e})' if sgn else f'max(1, abs({e}))') + '}'
    at = ['{' + _poly_expr(mid[0], 100 / 800, n) + '}', '{' + _poly_expr(mid[1], 100 / 480, n) + '}']
    if flat: pts, width, height = [[0, 50], [100, 50]], size(0, sx), 2
    elif upright: pts, width, height = [[50, 0], [50, 100]], 2, size(1, sy)
    else:
        pts = [[0, 0], [100, 100]] if same else [[0, 100], [100, 0]]
        width, height = size(0, sx), size(1, sy)
    cls = ('l' if ink == 'ink' else 'w') + str(w)
    return {'type': 'repeat', 'count': n, 'children': [
        {'type': 'line', 'class': cls, 'width': width, 'height': height, 'at': at, 'points': pts}]}


def quad_lines(quad, pitch, w=1, ink='ink', direction='h', a=(0, 0), b=(1, 1), inset=0):
    """hatch a four-corner face [tl, tr, br, bl]: 'h' strokes run left edge -> right edge, 'v' top -> bottom"""
    tl, tr, br, bl = quad
    if inset:
        cx = sum(p[0] for p in quad) / 4; cy = sum(p[1] for p in quad) / 4
        sh = lambda p: (p[0] + (cx - p[0]) * inset, p[1] + (cy - p[1]) * inset)
        tl, tr, br, bl = map(sh, (tl, tr, br, bl))
    if direction == 'h':
        span = max(math.hypot(bl[0] - tl[0], bl[1] - tl[1]), math.hypot(br[0] - tr[0], br[1] - tr[1]))
        return lines(tl, bl, tr, br, max(1, int(span / pitch)), w, ink, a, b)
    span = max(math.hypot(tr[0] - tl[0], tr[1] - tl[1]), math.hypot(br[0] - bl[0], br[1] - bl[1]))
    return lines(tl, tr, bl, br, max(1, int(span / pitch)), w, ink, a, b)


def crosshatch(region, pitch=4, lw=1, a=45, b=-45): return U(hatch(region, a, pitch, lw), hatch(region, b, pitch, lw))


# ---- words -------------------------------------------------------------------------------------------------------------
@functools.lru_cache(None)
def face(font, axes):
    CACHE.mkdir(exist_ok=True)
    name = font + ''.join(f'-{k}{v}' for k, v in axes) + '.ttf'
    p = CACHE / name
    if not p.exists():
        f = TTFont(FONTS / f'{font}.ttf')
        if axes: f = instancer.instantiateVariableFont(f, dict(axes))
        f.save(p)
    return F.FT2Font(str(p))


def _glyph(font, axes, ch, size):
    f = face(font, axes)
    f.set_size(size, 72)
    g = f.load_char(ord(ch), flags=F.LoadFlags.FORCE_AUTOHINT | F.LoadFlags.TARGET_MONO)
    v, c = f.get_path()
    rings, cur = [], []
    k = 0
    while k < len(c):
        code = c[k]
        if code == 1:
            if len(cur) > 2: rings.append(cur)
            cur = [tuple(v[k])]; k += 1
        elif code == 2: cur.append(tuple(v[k])); k += 1
        elif code == 3:
            a, b = v[k], v[k + 1]; p0 = cur[-1]
            seg = max(2, min(8, int(math.hypot(b[0] - p0[0], b[1] - p0[1]) / 3)))
            for s in range(1, seg + 1):
                t = s / seg
                cur.append(((1 - t) ** 2 * p0[0] + 2 * t * (1 - t) * a[0] + t * t * b[0],
                            (1 - t) ** 2 * p0[1] + 2 * t * (1 - t) * a[1] + t * t * b[1]))
            k += 2
        else: k += 1
    if len(cur) > 2: rings.append(cur)
    def signed(r):
        return sum(r[k][0] * r[(k + 1) % len(r)][1] - r[(k + 1) % len(r)][0] * r[k][1] for k in range(len(r))) / 2
    if not rings: return Polygon(), g.horiAdvance / 64
    flipped = [[(x, -y) for x, y in r] for r in rings]
    areas = [signed(r) for r in flipped]
    outer_sign = 1 if areas[max(range(len(areas)), key=lambda k: abs(areas[k]))] > 0 else -1
    adds = [Polygon(r).buffer(0) for r, a in zip(flipped, areas) if a * outer_sign > 0]
    holes = [Polygon(r).buffer(0) for r, a in zip(flipped, areas) if a * outer_sign <= 0]
    geom = unary_union(adds).difference(unary_union(holes)) if holes else unary_union(adds)
    return geom, g.horiAdvance / 64


KERN = {'Ta': -.06, 'To': -.06, 'Te': -.05, 'Pa': -.03, 'Wo': -.03, 'We': -.03, 'Ya': -.03, 'yo': 0, 'r.': -.04}


def word(s, size, font='Hanken', axes=(('wght', 700),), x=0, y=0, track=0, align='start', tab=False):
    """(geometry, width): baseline at y; align start/center/end about x"""
    parts, pen = [], 0.0
    digit_adv = max(_glyph(font, axes, d, size)[1] for d in '0123456789') if tab else 0
    for at, ch in enumerate(s):
        g, adv = _glyph(font, axes, ch, size)
        ox = pen
        if tab and ch.isdigit(): ox += (digit_adv - adv) / 2; adv = digit_adv
        if not g.is_empty: parts.append(affinity.translate(g, ox, 0))
        pen += adv + track + size * KERN.get(s[at:at + 2], 0)
    width = pen - track
    dx = {'start': 0, 'center': -width / 2, 'end': -width}[align]
    g = affinity.translate(U(*parts), x + dx, y).simplify(0.2)
    return g, width


def word_d(s, size, font='Hanken', axes=(('wght', 700),), x=0, y=0, align='start', track=0):
    """a word as path data with curves kept: [(d, (minx, miny, maxx, maxy), commands)] one per letter, and the width"""
    f = face(font, axes)
    pen, glyphs = 0.0, []
    for at, ch in enumerate(s):
        f.set_size(size, 72)
        g = f.load_char(ord(ch), flags=F.LoadFlags.FORCE_AUTOHINT | F.LoadFlags.TARGET_MONO)
        v, c = f.get_path()
        glyphs.append((pen, v, c))
        pen += g.horiAdvance / 64 + track + size * KERN.get(s[at:at + 2], 0)
    width = pen - track
    dx = x + {'start': 0, 'center': -width / 2, 'end': -width}[align]
    out = []
    for ox, v, c in glyphs:
        P_ = lambda p: (p[0] + ox + dx, y - p[1])
        d, mode, cmds, pts = '', '', 0, []
        k = 0
        while k < len(c):
            code = c[k]
            if code == 1:
                if d and mode != 'Z': d += 'Z'; cmds += 1
                q = P_(v[k]); d += f'M{_num(q[0])} {_num(q[1])}'; mode = 'M'; cur = q; pts.append(q); cmds += 1; k += 1
            elif code == 2:
                q = P_(v[k]); d += ('L' if mode == 'C' else ' ') + f'{_num(q[0])} {_num(q[1])}'; mode = 'L' if mode == 'C' else mode; cur = q; pts.append(q); cmds += 1; k += 1
            elif code == 3:
                c1, e = P_(v[k]), P_(v[k + 1])
                a1 = (cur[0] + 2 / 3 * (c1[0] - cur[0]), cur[1] + 2 / 3 * (c1[1] - cur[1]))
                a2 = (e[0] + 2 / 3 * (c1[0] - e[0]), e[1] + 2 / 3 * (c1[1] - e[1]))
                d += ('C' if mode != 'C' else ' ') + ' '.join(f'{_num(p[0])} {_num(p[1])}' for p in (a1, a2, e)); mode = 'C'; cur = e; pts.append(e); cmds += 1; k += 2
            elif code == 79:
                d += 'Z'; mode = 'Z'; cmds += 1; k += 1
            else: k += 1
        if d and mode != 'Z': d += 'Z'
        if pts:
            xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
            out.append((d, (min(xs) - 1, min(ys) - 1, max(xs) + 1, max(ys) + 1), cmds))
    return out, width


def fit(s, size, maxw, **kw):
    """largest size <= size at which s fits maxw"""
    while size > 10 and word_d(s, size, **kw)[1] > maxw: size -= 2
    return size


# ---- emit ----------------------------------------------------------------------------------------------------------------
def _num(v):
    v = round(v)
    return str(int(v)) if v == int(v) else str(v)


def _poly_d(p):
    p = orient(p, 1.0)
    d, cmds = '', 0
    for r in [p.exterior, *p.interiors]:
        pts = list(r.coords)[:-1]
        q = []
        for x, y in pts:
            t = (_num(x), _num(y))
            if not q or q[-1] != t: q.append(t)
        if len(q) < 3: continue
        d += 'M' + ' '.join(f'{a} {b}' for a, b in q) + 'Z'
        cmds += len(q) + 1
    return d, cmds


def polys(g):
    if g.is_empty: return []
    if isinstance(g, Polygon): return [g]
    if hasattr(g, 'geoms'):
        out = []
        for x in g.geoms: out += polys(x)
        return out
    return []


class Scene:
    """children of one full-screen shapes group"""
    def __init__(self, binding=None):
        self.children = []
        self.binding = binding or {}

    def add(self, g, ink='ink', hidden=None, tol=0.0):
        """fill geometry in ink ('ink' or 'paper'); splits into paths of <= MAXCMD commands with tight pixel boxes"""
        if g is None or g.is_empty: return
        if tol: g = g.simplify(tol)
        chunk, cmds, groups = [], 0, []
        for p in polys(g):
            d, n = _poly_d(p)
            if not d: continue
            if n > MAXCMD:
                p2 = p.simplify(0.6)
                d, n = _poly_d(p2)
                if n > MAXCMD:  # cut in two and retry
                    minx, miny, maxx, maxy = p.bounds
                    if maxx - minx > maxy - miny: halves = [R(minx - 1, miny - 1, (maxx - minx) / 2 + 1, maxy - miny + 2), R((minx + maxx) / 2, miny - 1, (maxx - minx) / 2 + 2, maxy - miny + 2)]
                    else: halves = [R(minx - 1, miny - 1, maxx - minx + 2, (maxy - miny) / 2 + 1), R(minx - 1, (miny + maxy) / 2, maxx - minx + 2, (maxy - miny) / 2 + 2)]
                    for hh in halves: self.add(p.intersection(hh), ink, hidden)
                    continue
                p = p2
            if cmds + n > MAXCMD and chunk:
                groups.append(chunk); chunk, cmds = [], 0
            chunk.append((p, d)); cmds += n
        if chunk: groups.append(chunk)
        for grp in groups:
            minx = min(p.bounds[0] for p, _ in grp); miny = min(p.bounds[1] for p, _ in grp)
            maxx = max(p.bounds[2] for p, _ in grp); maxy = max(p.bounds[3] for p, _ in grp)
            cx = 2 * round((minx + maxx) / 4)
            cy = 6 * round((miny + maxy) / 12)
            hw = math.ceil(max(cx - minx, maxx - cx)) + 1
            hh = math.ceil(max(cy - miny, maxy - cy)) + 1
            node = {'type': 'path', 'class': ink, 'd': ''.join(d for _, d in grp),
                    'view': [cx - hw, cy - hh, 2 * hw, 2 * hh], 'width': 2 * hw, 'height': 2 * hh,
                    'at': [round(cx / 8, 2), round(cy * 100 / 480, 2)]}
            if hidden: node['hidden'] = hidden
            self.children.append(node)

    def layers(self, layers, hidden=None):
        for ink, g in layers:
            if ink == 'node':
                n = dict(g)
                if hidden:
                    if n['type'] == 'repeat': n['children'] = [dict(c, hidden=hidden) for c in n['children']]
                    else: n['hidden'] = hidden
                self.children.append(n)
            else: self.add(g, ink, hidden)

    def label(self, text, x, y, cls, hidden=None, anchor='center'):
        """a label centred on x, y; anchor start/end treats x as its left/right edge (needs a reserve width guess)"""
        n = {'type': 'label', 'class': cls, 'text': text, 'at': [round(x / 8, 2), round(y * 100 / 480, 2)]}
        if hidden: n['hidden'] = hidden
        self.children.append(n)


    def add_d(self, parts, ink='ink', hidden=None):
        """pre-made path data [(d, bbox, commands)], merged into paths of <= MAXCMD commands"""
        groups, cur, n = [], [], 0
        for part in parts:
            if n + part[2] > MAXCMD and cur: groups.append(cur); cur, n = [], 0
            cur.append(part); n += part[2]
        if cur: groups.append(cur)
        for grp in groups:
            minx = min(b[0] for _, b, _ in grp); miny = min(b[1] for _, b, _ in grp)
            maxx = max(b[2] for _, b, _ in grp); maxy = max(b[3] for _, b, _ in grp)
            cx = 2 * round((minx + maxx) / 4); cy = 6 * round((miny + maxy) / 12)
            hw = math.ceil(max(cx - minx, maxx - cx)) + 1; hh = math.ceil(max(cy - miny, maxy - cy)) + 1
            node = {'type': 'path', 'class': ink, 'd': ''.join(d for d, _, _ in grp),
                    'view': [cx - hw, cy - hh, 2 * hw, 2 * hh], 'width': 2 * hw, 'height': 2 * hh,
                    'at': [round(cx / 8, 2), round(cy * 100 / 480, 2)]}
            if hidden: node['hidden'] = hidden
            self.children.append(node)

    def take(self, start):
        """remove and return the children added since start"""
        got = self.children[start:]; del self.children[start:]
        return got

    def repeat(self, nodes, count, dx=0, dy=0, binding=None, cols=None):
        """nodes drawn for instance 0, repeated count times dx, dy px apart (cols: wrap into rows of cols)"""
        kids = []
        for n in nodes:
            n = json.loads(json.dumps(n))
            x0, y0 = n['at']
            if cols:
                n['at'] = ['{' + f'{x0} + (i % {cols}) * {round(dx / 8, 4)}' + '}', '{' + f'{y0} + floor(i / {cols}) * {round(dy * 100 / 480, 4)}' + '}']
            else:
                n['at'] = ['{' + f'{x0} + i * {round(dx / 8, 4)}' + '}' if dx else x0, '{' + f'{y0} + i * {round(dy * 100 / 480, 4)}' + '}' if dy else y0]
            kids.append(n)
        r = {'type': 'repeat', 'count': count, 'children': kids}
        if binding: r['binding'] = {k: {'$': v} for k, v in binding.items()}
        self.children.append(r)


def document(id_, scene, under=(), over=(), classes=None):
    cl = {'ink': {'fill-color': 'fg'}, 'paper': {'fill-color': 'bg'},
          **{f'l{w}': {'stroke-color': 'fg', 'stroke-width': w} for w in (1, 2, 3, 4)},
          **{f'w{w}': {'stroke-color': 'bg', 'stroke-width': w} for w in (1, 2, 3, 4)},
          'small': {'font': 'label', 'color': 'fg'}, 'smallw': {'font': 'label', 'color': 'bg'}}
    cl.update(classes or {})
    scenes = scene if isinstance(scene, (list, tuple)) else [scene]
    kids = list(under) + [dict({'type': 'shapes', 'width': 800, 'height': 480, 'at': [50, 50], 'children': sc.children}, **({'binding': sc.binding} if sc.binding else {})) for sc in scenes if sc.children] + list(over)
    return {'lumilang': 1, 'id': id_, 'classes': cl,
            'root': {'type': 'box', 'width': '100%', 'height': '100%', 'style': {'background-color': 'bg'}, 'children': kids}}


def save(doc, path):
    Path(path).write_text(json.dumps(doc, ensure_ascii=False, separators=(',', ':')))
    return Path(path).stat().st_size
