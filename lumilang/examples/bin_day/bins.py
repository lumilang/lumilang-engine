"""The five collections as drawings: engraved (hatched, for scenes), woodcut (black with white gouges, posters), icon (small, bold).
Shading is strokes in repeats (ink.quad_lines), so a hatched face costs a few bytes, not a polygon per line."""
import math
from shapely import affinity
from shapely.geometry import Polygon
from drawing import R, P, C, U, line, ring, quad_lines, lines

KINDS = ['rubbish', 'paper', 'organic', 'packaging', 'glass']   # state codes 1..5


def T(pts, x, y, H):
    return [(x + px * H, y + py * H) for px, py in pts]


def rot(pts, ang, o):
    a = math.radians(ang); c, s = math.cos(a), math.sin(a)
    return [(o[0] + (px - o[0]) * c - (py - o[1]) * s, o[1] + (px - o[0]) * s + (py - o[1]) * c) for px, py in pts]


FACES = {  # [tl, tr, br, bl] in bin heights, ground centre of the front face at 0,0
    'front': [(-0.30, -0.84), (0.30, -0.84), (0.25, -0.07), (-0.25, -0.07)],
    'side': [(0.30, -0.84), (0.46, -0.92), (0.39, -0.14), (0.25, -0.07)],
    'top': [(-0.17, -0.98), (0.49, -0.98), (0.33, -0.90), (-0.33, -0.90)],
    'lip': [(-0.33, -0.90), (0.33, -0.90), (0.33, -0.83), (-0.33, -0.83)],
    'lside': [(0.33, -0.90), (0.49, -0.98), (0.49, -0.91), (0.33, -0.83)],
    'handle': [(-0.20, -1.03), (0.50, -1.03), (0.50, -0.985), (-0.20, -0.985)],
    'plate': [(-0.13, -0.58), (0.13, -0.58), (0.13, -0.36), (-0.13, -0.36)],
    'kick': [(-0.22, -0.07), (0.22, -0.07), (0.22, 0.0), (-0.22, 0.0)],
}


def faces(x, y, H, lid_open=0):
    f = {k: T(v, x, y, H) for k, v in FACES.items()}
    if lid_open:
        pivot = (x + 0.49 * H, y - 0.94 * H)
        for k in ('top', 'lip', 'lside', 'handle'):
            f[k] = [(px, py - 0.03 * H) for px, py in rot(f[k], -lid_open, pivot)]
    return f


def _emblem(kind, cx, cy, s):
    """the plate's sign, s = plate height: (ink, paper-over-ink)"""
    if kind == 'paper':
        a = P((cx - .32 * s, cy - .30 * s), (cx + .32 * s, cy - .36 * s), (cx + .36 * s, cy + .30 * s), (cx - .28 * s, cy + .34 * s))
        return a, U(*[line([(cx - .20 * s, cy + k * s), (cx + .22 * s, cy + k * s - .03 * s)], max(1, s * .07)) for k in (-.16, -.03, .10, .22)])
    if kind == 'organic':
        return U(C(cx - .08 * s, cy, .26 * s).intersection(C(cx + .14 * s, cy - .12 * s, .30 * s)),
                 line([(cx - .30 * s, cy + .34 * s), (cx + .05 * s, cy - .02 * s)], max(1.2, s * .08))), None
    if kind == 'rubbish':
        return U(R(cx - .25 * s, cy - .28 * s, .5 * s, .1 * s),
                 P((cx - .2 * s, cy - .14 * s), (cx + .2 * s, cy - .14 * s), (cx + .15 * s, cy + .36 * s), (cx - .15 * s, cy + .36 * s))), None
    return None, None


def _shadow(x, y, H, w0=-0.26, w1=0.40, depth=0.10, skew=0.22, pitch=3):
    """a cast shadow on the ground, receding right: horizontal strokes in a parallelogram"""
    q = [(x + (w0 + skew) * H, y - depth * H), (x + (w1 + skew) * H, y - depth * H), (x + w1 * H, y + 0.02 * H), (x + w0 * H, y + 0.02 * H)]
    return quad_lines(q, pitch, 1)


def engraved_bin(kind, x, y, H):
    """a wheelie bin in three-quarter view, shaded with lines; [(ink, geometry or node)] back to front"""
    f = faces(x, y, H)
    lw = max(1.5, H / 75)
    poly = {k: Polygon(v) for k, v in f.items()}
    wheel = C(x + 0.40 * H, y - 0.075 * H, 0.075 * H)
    out = [('node', _shadow(x, y, H))]
    if kind == 'paper':   # sheets standing out under the raised lid
        for dx, ang, tall in [(-0.17, -9, 1.12), (0.03, 4, 1.17), (0.21, -3, 1.10)]:
            q = rot(T([(dx - 0.12, -tall), (dx + 0.12, -tall), (dx + 0.12, -0.80), (dx - 0.12, -0.80)], x, y, H), ang, (x + dx * H, y - 0.8 * H))
            s = Polygon(q)
            out += [('ink', s.buffer(lw / 2, join_style=2)), ('paper', s.buffer(-lw / 2, join_style=2)),
                    ('node', quad_lines(q, max(3, H / 45), 1, inset=0.22, b=(0.9, 0.6)))]
    sil = U(poly['front'], poly['side'], poly['top'], poly['lip'], poly['lside'], poly['handle'], wheel, poly['kick'])
    out.append(('ink', sil.buffer(lw / 2, join_style=2)))
    dark = {'rubbish': 2, 'organic': 1, 'paper': 0, 'glass': 1, 'packaging': 1}[kind]
    out.append(('paper', poly['front'].buffer(-lw / 2, join_style=2)))
    fq = f['front']
    if dark == 2:      # a dark bin: lines both ways
        out.append(('node', quad_lines(fq, 3, 2, inset=0.03)))
        out.append(('node', quad_lines(fq, 4, 1, direction='v', inset=0.03)))
    elif dark == 1:    # a mid-toned bin: even lines, heavier to the foot
        out.append(('node', quad_lines(fq, 3, 1, inset=0.03)))
        out.append(('node', quad_lines([fq[3], fq[2], fq[1], fq[0]], 3, 1, direction='v', inset=0.03, b=(0.35, 0.35))))
    else:              # a light bin: shade grows from the right edge and the foot
        out.append(('node', lines(fq[1], fq[2], fq[0], fq[3], int(H * 0.77 / 4), 1, b=(0.12, 0.85))))
    out.append(('paper', poly['side'].buffer(-lw / 2, join_style=2)))
    out.append(('node', quad_lines(f['side'], 3, 2, direction='v', inset=0.04)))
    # ribs, the shadow under the lid
    for ry in (-0.30, -0.66):
        out.append(('ink', line(T([(-0.30 + (0.84 + ry) * 0.065, ry), (0.30 - (0.84 + ry) * 0.065, ry)], x, y, H), lw)))
        out.append(('ink', line(T([(0.30 - (0.84 + ry) * 0.065, ry), (0.46 - (0.92 + ry) * 0.09, ry - 0.08)], x, y, H), lw)))
    out.append(('ink', Polygon(T([(-0.30, -0.84), (0.30, -0.84), (0.297, -0.80), (-0.297, -0.80)], x, y, H))))
    # plate and sign
    plate = poly['plate']
    out += [('ink', plate.buffer(lw * 0.6, join_style=2)), ('paper', plate.buffer(-lw * 0.5, join_style=2))]
    em, em2 = _emblem(kind, plate.centroid.x, plate.centroid.y, 0.22 * H)
    if em is not None:
        out.append(('ink', em))
        if em2 is not None: out.append(('paper', em2.intersection(em)))
    # lid
    out.append(('paper', poly['top'].buffer(-lw / 2, join_style=2)))
    out.append(('node', lines(f['top'][3], f['top'][0], f['top'][2], f['top'][1], max(2, int(0.08 * H / 4)), 1, b=(0.35, 0.95))))
    out.append(('paper', poly['lip'].buffer(-lw, join_style=2)))
    out.append(('node', quad_lines(f['lip'], 3, 1, inset=0.15)))
    out.append(('paper', poly['lside'].buffer(-lw / 2, join_style=2)))
    out.append(('node', quad_lines(f['lside'], 3, 2, direction='v', inset=0.1)))
    # wheel and the lit left edge
    out.append(('ink', wheel))
    out.append(('paper', ring(x + 0.40 * H, y - 0.075 * H, 0.05 * H, max(1, lw * 0.6))))
    out.append(('paper', line(T([(-0.27, -0.79), (-0.225, -0.11)], x, y, H), max(1.2, lw * 0.8))))
    return out


def engraved_sack(x, y, H):
    """a tied sack of packaging, gathered at the neck"""
    lw = max(1.5, H / 75)
    body = U(C(x, y - 0.33 * H, 0.33 * H).intersection(R(x - H, y - 0.75 * H, 2 * H, 0.75 * H)),
             R(x - 0.33 * H, y - 0.33 * H, 0.66 * H, 0.30 * H).buffer(0.03 * H),
             P(*T([(-0.30, -0.45), (-0.08, -0.82), (0.08, -0.82), (0.30, -0.45)], x, y, H)))
    body = body.intersection(R(x - H, y - 2 * H, 2 * H, 2 * H))
    ears = U(P(*T([(-0.06, -0.82), (-0.20, -1.0), (-0.10, -1.02), (0.0, -0.86)], x, y, H)),
             P(*T([(0.04, -0.84), (0.16, -1.04), (0.24, -0.98), (0.08, -0.80)], x, y, H)))
    knot = C(x, y - 0.83 * H, 0.05 * H)
    out = [('node', _shadow(x, y, H, -0.30, 0.42, 0.08, 0.20)), ('ink', U(body, ears, knot).buffer(lw / 2)), ('paper', body.buffer(-lw / 2)), ('paper', ears.buffer(-lw / 2))]
    inner = body.buffer(-lw)
    # the shaded right flank and the foot as strokes; folds as drawn lines
    out.append(('node', lines(*T([(0.10, -0.66), (0.33, -0.10), (0.18, -0.66), (0.40, -0.10)], x, y, H), int(0.56 * H / 3), 2)))
    out.append(('node', lines(*T([(-0.30, -0.14), (-0.30, -0.04), (0.33, -0.14), (0.33, -0.04)], x, y, H), max(2, int(0.1 * H / 3)), 1)))
    for a, m, b in [((-0.05, -0.78), (-0.16, -0.45), (-0.20, -0.12)), ((0.04, -0.76), (0.02, -0.40), (0.10, -0.10)), ((-0.12, -0.56), (-0.24, -0.38), (-0.28, -0.22))]:
        out.append(('ink', line(T([a, m, b], x, y, H), lw * 0.9).intersection(inner)))
    out.append(('ink', knot))
    return out


def engraved_crate(x, y, H):
    """a crate of empty bottles for the glass collection"""
    lw = max(1.5, H / 75)
    out = [('node', _shadow(x, y, H, -0.40, 0.55, 0.10, 0.20))]
    for k, bx in enumerate((-0.24, -0.04, 0.16, 0.30)):
        tall = (0.95, 0.80, 0.90, 0.70)[k]
        neck = T([(bx - 0.035, -tall), (bx + 0.035, -tall), (bx + 0.035, -tall + 0.20), (bx - 0.035, -tall + 0.20)], x, y, H)
        shoulder = T([(bx - 0.035, -tall + 0.20), (bx + 0.035, -tall + 0.20), (bx + 0.08, -tall + 0.34), (bx - 0.08, -tall + 0.34)], x, y, H)
        bod = T([(bx - 0.08, -tall + 0.33), (bx + 0.08, -tall + 0.33), (bx + 0.08, -0.05), (bx - 0.08, -0.05)], x, y, H)
        b = U(Polygon(neck), Polygon(shoulder), Polygon(bod))
        out += [('ink', b.buffer(lw / 2)), ('paper', b.buffer(-lw / 2)),
                ('node', quad_lines([bod[0], bod[1], bod[2], bod[3]], 3, 1, direction='v', a=(0.55, 0.55), inset=0.05)),
                ('ink', R(x + bx * H - 0.045 * H, y - tall * H - 0.02 * H, 0.09 * H, 0.04 * H))]
    crate = T([(-0.40, -0.42), (0.40, -0.42), (0.40, 0), (-0.40, 0)], x, y, H)
    side = T([(0.40, -0.42), (0.50, -0.48), (0.50, -0.05), (0.40, 0)], x, y, H)
    out += [('ink', U(Polygon(crate), Polygon(side)).buffer(lw / 2)), ('paper', Polygon(crate).buffer(-lw / 2)),
            ('paper', Polygon(side).buffer(-lw / 2)), ('node', quad_lines(side, 3, 2, direction='v', inset=0.1))]
    for k in range(3):
        out.append(('ink', R(x - 0.40 * H, y - (0.14 + k * 0.13) * H, 0.80 * H, lw * 1.2)))
    out.append(('ink', R(x - 0.12 * H, y - 0.36 * H, 0.24 * H, 0.06 * H).buffer(0.02 * H)))
    out.append(('node', lines(crate[1], crate[2], crate[0], crate[3], int(0.42 * H / 3), 1, b=(0.1, 0.7))))
    return out


def engraved(kind, x, y, H):
    if kind == 'packaging': return engraved_sack(x, y, H * 0.9)
    if kind == 'glass': return engraved_crate(x, y, H * 0.75)
    return engraved_bin(kind, x, y, H)


# ---- woodcut: one black mass, the light cut out in white strokes -------------------------------------------------------
def woodcut(kind, x, y, H):
    lw = max(2, H / 45)
    if kind in ('rubbish', 'paper', 'organic'):
        f = faces(x, y, H)
        poly = {k: Polygon(v) for k, v in f.items()}
        out = []
        if kind == 'paper':
            for dx, ang, tall in [(-0.17, -9, 1.12), (0.03, 4, 1.17), (0.21, -3, 1.10)]:
                q = rot(T([(dx - 0.12, -tall), (dx + 0.12, -tall), (dx + 0.12, -0.80), (dx - 0.12, -0.80)], x, y, H), ang, (x + dx * H, y - 0.8 * H))
                out += [('ink', Polygon(q).buffer(lw, join_style=2)), ('paper', Polygon(q)), ('node', quad_lines(q, lw * 1.8, 2, inset=0.2, b=(0.9, 0.5)))]
        sil = U(*poly.values(), C(x + 0.40 * H, y - 0.075 * H, 0.075 * H))
        out.append(('ink', sil))
        fq = f['front']
        # light from the upper left: white cuts from the left edge, long at the top, short at the foot
        out.append(('node', lines(fq[0], fq[3], fq[1], fq[2], int(0.77 * H / (lw * 2.4)), 3 if H > 200 else 2, 'paper', a=(0.04, 0.04), b=(0.75, 0.08))))
        out.append(('node', lines(f['top'][3], f['top'][0], f['top'][2], f['top'][1], max(2, int(0.08 * H / (lw * 1.6))), 2, 'paper', a=(0.05, 0.05), b=(0.9, 0.4))))
        out.append(('paper', line(T([(-0.33, -0.865), (0.33, -0.865)], x, y, H), lw * 0.8)))
        out.append(('paper', line(T([(0.30, -0.84), (0.25, -0.07)], x, y, H), lw * 0.5)))
        out.append(('paper', ring(x + 0.40 * H, y - 0.075 * H, 0.045 * H, lw * 0.7)))
        pl = poly['plate']
        out.append(('paper', pl.buffer(lw * 0.3, join_style=2)))
        em, em2 = _emblem(kind, pl.centroid.x, pl.centroid.y, 0.22 * H)
        if em is not None:
            out.append(('ink', em))
            if em2 is not None: out.append(('paper', em2.intersection(em)))
        return out
    if kind == 'packaging':
        g = engraved_sack(x, y, H * 0.9)
        body = g[2][1].buffer(-H / 150)
        out = [g[1]]
        Hs = H * 0.9
        out.append(('node', lines(*T([(-0.14, -0.62), (-0.30, -0.10), (0.06, -0.62), (0.05, -0.10)], x, y, Hs), int(0.54 * Hs / (lw * 2.4)), 3 if H > 200 else 2, 'paper', b=(0.7, 0.15))))
        for a, m, b in [((0.04, -0.76), (0.02, -0.40), (0.10, -0.10))]:
            out.append(('paper', line(T([a, m, b], x, y, Hs), lw * 0.7).intersection(body)))
        return out
    out = []
    for k, bx in enumerate((-0.22, 0.0, 0.22)):
        tall = (0.92, 1.0, 0.84)[k]
        b = U(R(x + bx * H - 0.04 * H, y - tall * H, 0.08 * H, 0.26 * H),
              P(*T([(bx - 0.04, -tall + 0.24), (bx + 0.04, -tall + 0.24), (bx + 0.10, -tall + 0.40), (bx - 0.10, -tall + 0.40)], x, y, H)),
              R(x + (bx - 0.10) * H, y - (tall - 0.39) * H, 0.20 * H, (tall - 0.39) * H))
        out.append(('ink', b.buffer(lw * 0.8)))
        out.append(('paper', line(T([(bx - 0.06, -tall + 0.44), (bx - 0.06, -0.08)], x, y, H), lw * 0.9)))
        out.append(('paper', line(T([(bx - 0.02, -tall + 0.04), (bx - 0.02, -tall + 0.22)], x, y, H), lw * 0.5)))
    return out


# ---- icons ---------------------------------------------------------------------------------------------------------------
def icon(kind, x, y, H, ink='ink', paper='paper'):
    """a small bold sign standing on (x, y), H tall"""
    lw = max(2, H / 14)
    if kind in ('rubbish', 'paper', 'organic'):
        body = P((x - 0.30 * H, y - 0.80 * H), (x + 0.30 * H, y - 0.80 * H), (x + 0.25 * H, y), (x - 0.25 * H, y))
        lid = R(x - 0.36 * H, y - 0.92 * H, 0.72 * H, 0.10 * H)
        handle = R(x - 0.12 * H, y - 1.0 * H, 0.24 * H, 0.06 * H)
        sil = U(body, lid, handle)
        if kind == 'rubbish':
            return [(ink, sil), (paper, R(x - 0.24 * H, y - 0.79 * H, 0.48 * H, lw * 0.45))]
        if kind == 'paper':
            sheets = U(affinity.rotate(R(x - 0.22 * H, y - 1.08 * H, 0.22 * H, 0.26 * H), -10), affinity.rotate(R(x + 0.02 * H, y - 1.06 * H, 0.2 * H, 0.24 * H), 8))
            lidr = affinity.translate(affinity.rotate(U(lid, handle), -8, origin=(x + 0.36 * H, y - 0.82 * H)), 0, -0.10 * H)
            return [(ink, sheets.buffer(lw / 2, join_style=2)), (paper, sheets.buffer(-lw / 3, join_style=2)), (ink, U(body, lidr)), (paper, body.buffer(-lw, join_style=2)),
                    (ink, U(*[R(x - 0.16 * H, y - (0.62 - k * 0.16) * H, 0.32 * H, lw * 0.7) for k in range(4)]))]
        leaf = C(x - 0.04 * H, y - 0.38 * H, 0.17 * H).intersection(C(x + 0.10 * H, y - 0.48 * H, 0.19 * H))
        return [(ink, sil), (paper, body.buffer(-lw, join_style=2)), (ink, U(leaf.buffer(lw * 0.2), line([(x - 0.18 * H, y - 0.18 * H), (x + 0.02 * H, y - 0.40 * H)], lw * 0.7)))]
    if kind == 'packaging':
        body = U(C(x, y - 0.32 * H, 0.32 * H).intersection(R(x - H, y - H, 2 * H, H)), P((x - 0.30 * H, y - 0.44 * H), (x - 0.07 * H, y - 0.80 * H), (x + 0.07 * H, y - 0.80 * H), (x + 0.30 * H, y - 0.44 * H)),
                 R(x - 0.32 * H, y - 0.32 * H, 0.64 * H, 0.32 * H))
        ears = U(P((x - 0.05 * H, y - 0.80 * H), (x - 0.22 * H, y - 1.0 * H), (x - 0.10 * H, y - 1.0 * H), (x, y - 0.86 * H)), P((x + 0.04 * H, y - 0.82 * H), (x + 0.16 * H, y - 1.0 * H), (x + 0.24 * H, y - 0.94 * H), (x + 0.07 * H, y - 0.78 * H)))
        return [(ink, U(body, ears)), (paper, line([(x - 0.04 * H, y - 0.70 * H), (x - 0.14 * H, y - 0.14 * H)], lw * 0.5))]
    out = []
    for bx, tall, w in ((-0.16, 1.0, 0.13), (0.17, 0.86, 0.15)):
        b = U(R(x + (bx - 0.045) * H, y - tall * H, 0.09 * H, 0.3 * H), P((x + (bx - 0.045) * H, y - (tall - 0.28) * H), (x + (bx + 0.045) * H, y - (tall - 0.28) * H), (x + (bx + w) * H, y - (tall - 0.46) * H), (x + (bx - w) * H, y - (tall - 0.46) * H)),
              R(x + (bx - w) * H, y - (tall - 0.46) * H, 2 * w * H, (tall - 0.46) * H))
        out.append((ink, b))
        out.append((paper, R(x + (bx - w * 0.55) * H, y - (tall - 0.52) * H, lw * 0.5, (tall - 0.62) * H)))
    return out
