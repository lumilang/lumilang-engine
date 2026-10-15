"""A node's hit shape in a tree dump (UI-88): the panel's own pixel test, and the geometry uicheck grades it by.

`contains` is lumilang/engine/lumilang_hit_math.h's hit_test() in Python integers, so the model resolves a press where the
device does (test_hit_golden.py holds it and outline_contains to the C on a grid, UI-103). Units are 1/100 % of the
node's box; a dumped `hit` is a list of one-key objects
`{"poly": [x, y, ...]}`, `{"circle": [cx, cy, r]}`, `{"ellipse": [cx, cy, rx, ry]}`.
"""

import math
import struct

ONE = 10000
SIDES = 48   # a circle or ellipse as a polygon for overlap and gap: inscribed, so never larger than the shape


def _toward_zero(value, box_size):
    return value // box_size if value >= 0 else -(-value // box_size)


def _unit(px, py, w, h):
    return _toward_zero((2 * px + 1) * (ONE // 2), w), _toward_zero((2 * py + 1) * (ONE // 2), h)


def _cross(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])


def _ring(flat):
    return [(flat[i], flat[i + 1]) for i in range(0, len(flat), 2)]


def contains(hit, w, h, px, py):
    """Whether pixel (px, py) of a w x h box (counted from its top left) is in the union; edges are inside."""
    if w < 1 or h < 1:
        return False
    u = _unit(px, py, w, h)
    for piece in hit:
        (kind, v), = piece.items()
        if kind == "poly":
            ring = _ring(v)
            sign = 1 if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(ring, ring[1:] + ring[:1])) >= 0 else -1
            if all(_cross(a, b, u) * sign >= 0 for a, b in zip(ring, ring[1:] + ring[:1])):
                return True
            continue
        if kind == "circle":
            side = min(w, h)
            cx, cy, rx, ry = v[0], v[1], (v[2] * side + w // 2) // w, (v[2] * side + h // 2) // h
        else:
            cx, cy, rx, ry = v
        dx, dy = u[0] - cx, u[1] - cy
        if rx > 0 and ry > 0 and (dx * ry) ** 2 + (dy * rx) ** 2 <= (rx * ry) ** 2:
            return True
    return False


def polygons(hit, x, y, w, h):
    """The union's convex pieces as polygons in panel pixels (float), a circle and an ellipse as SIDES-gons."""
    out = []
    for piece in hit:
        (kind, v), = piece.items()
        if kind == "poly":
            out.append([(x + a * w / ONE, y + b * h / ONE) for a, b in _ring(v)])
            continue
        if kind == "circle":
            side = min(w, h)
            cx, cy, rx, ry = v[0] * w / ONE, v[1] * h / ONE, v[2] * side / ONE, v[2] * side / ONE
        else:
            cx, cy, rx, ry = v[0] * w / ONE, v[1] * h / ONE, v[2] * w / ONE, v[3] * h / ONE
        out.append([(x + cx + rx * math.cos(2 * math.pi * i / SIDES), y + cy + ry * math.sin(2 * math.pi * i / SIDES))
                    for i in range(SIDES)])
    return out


def rect_poly(x, y, w, h):
    return [(x, y), (x + w, y), (x + w, y + h), (x, y + h)]


def _area(p):
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1])) / 2


def clip(subject, clipper):
    """The part of convex `subject` inside convex `clipper` (Sutherland-Hodgman); either winding."""
    if _area(clipper) < 0:
        clipper = clipper[::-1]
    out = subject
    for a, b in zip(clipper, clipper[1:] + clipper[:1]):
        if not out:
            break
        src, out = out, []
        side = [(b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0]) for q in src]
        for i, q in enumerate(src):
            j = (i + 1) % len(src)
            if side[i] >= 0:
                out.append(q)
            if (side[i] >= 0) != (side[j] >= 0):
                t = side[i] / (side[i] - side[j])
                out.append((q[0] + t * (src[j][0] - q[0]), q[1] + t * (src[j][1] - q[1])))
    return out


def overlap_area(a, b):
    """Pixels two regions (lists of convex polygons) share; a piece pair counted once, so overlapping pieces of one shape add up."""
    return sum(abs(_area(clip(p, q))) for p in a for q in b if len(p) >= 3 and len(q) >= 3)


def _seg_dist(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = 0 if dx == dy == 0 else max(0, min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


def gap(a, b):
    """The shortest distance between two regions' outlines; 0 once they touch or overlap."""
    if overlap_area(a, b) > 0:
        return 0.0
    best = math.inf
    for p in a:
        for q in b:
            for u, v in zip(p, p[1:] + p[:1]):
                best = min(best, *(_seg_dist(c, u, v) for c in q)) if q else best
            for u, v in zip(q, q[1:] + q[:1]):
                best = min(best, *(_seg_dist(c, u, v) for c in p)) if p else best
    return best


BIG = 1e12   # "no outside here yet": squared pixels, far past any panel


def _edt1(f, n):
    """Felzenszwalb's 1-D squared distance transform of f[0..n)."""
    v, z, k = [0] * n, [0.0] * (n + 1), 0
    z[0], z[1] = -BIG * 10, BIG * 10
    for q in range(1, n):
        while True:
            s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2 * q - 2 * v[k])
            if s <= z[k]:
                k -= 1
            else:
                break
        k += 1
        v[k] = q
        z[k], z[k + 1] = s, BIG * 10
    d, k = [0.0] * n, 0
    for q in range(n):
        while z[k + 1] < q:
            k += 1
        d[q] = (q - v[k]) ** 2 + f[v[k]]
    return d


def _distances(inside, x, y, w, h, rect):
    """Squared distance from each pixel of the shape inside `rect` to the nearest pixel outside it, on a grid with a ring of
    outside round it: (cols, nx, ny, x1, y1), cols[i][j] for column i, row j, 0 outside, and (x1, y1) the grid's pixel 1, 1."""
    rx, ry, rw, rh = rect
    x1, y1, x2, y2 = max(x, rx), max(y, ry), min(x + w, rx + rw), min(y + h, ry + rh)
    if x2 <= x1 or y2 <= y1:
        return None
    nx, ny = x2 - x1 + 2, y2 - y1 + 2
    g = [[BIG if 0 < i < nx - 1 and 0 < j < ny - 1 and inside(x1 + i - 1, y1 + j - 1) else 0.0
          for i in range(nx)] for j in range(ny)]
    g = [_edt1(row, nx) for row in g]
    return [_edt1([g[j][i] for j in range(ny)], ny) for i in range(nx)], nx, ny, x1, y1


def _widest(cols, nx, ny):
    """Radius, in px, of the widest disc the grid holds: the best few cells measured at half-pixel offsets, to the edges of
    the pixels outside, so an even-sided rectangle reads whole."""
    cells = sorted(((cols[i][j], i, j) for i in range(1, nx - 1) for j in range(1, ny - 1) if cols[i][j] > 0), reverse=True)
    r = 0.0
    for d, i, j in cells[:8]:
        reach = math.sqrt(d) + 2
        for ox in (-0.5, 0, 0.5):
            for oy in (-0.5, 0, 0.5):
                cx, cy, near = i + ox, j + oy, reach
                for qi in range(max(0, int(cx - reach)), min(nx, int(cx + reach) + 2)):
                    for qj in range(max(0, int(cy - reach)), min(ny, int(cy + reach) + 2)):
                        if cols[qi][qj] == 0:
                            near = min(near, math.hypot(max(abs(cx - qi) - 0.5, 0), max(abs(cy - qj) - 0.5, 0)))
                r = max(r, near)
    return r


def pole(hit, x, y, w, h, rect):
    """pole_of() a convex-pieces `hit` of the w x h box at (x, y)."""
    return pole_of(lambda px, py: contains(hit, w, h, px - x, py - y), x, y, w, h, rect)


def pole_of(inside, x, y, w, h, rect):
    """The widest disc inside the shape and `rect` (x, y, w, h clipping it): (cx, cy, diameter in px).

    The centre is the pixel furthest from any outside, nearest the box middle on a tie; nothing outside `rect` counts."""
    found = _distances(inside, x, y, w, h, rect)
    if not found:
        return x + w // 2, y + h // 2, 0
    cols, nx, ny, x1, y1 = found
    mid = (x + w / 2, y + h / 2)
    cells = [(cols[i][j], i, j) for i in range(1, nx - 1) for j in range(1, ny - 1) if cols[i][j] > 0]
    if not cells:
        return x + w // 2, y + h // 2, 0
    top = max(c[0] for c in cells)
    _, ai, aj = min((c for c in cells if c[0] == top), key=lambda c: math.hypot(x1 + c[1] - 1 - mid[0], y1 + c[2] - 1 - mid[1]))
    return x1 + ai - 1, y1 + aj - 1, 2 * _widest(cols, nx, ny)


def _float32(value):
    return struct.unpack("f", struct.pack("f", value))[0]


def outline_contains(pts, px, py, pad, pad_y=None):
    """Whether pixel (px, py) of the box is inside the ring `pts` (flat x, y px of the box, even-odd) or within `pad` px
    across and `pad_y` (default `pad`) down of its outline: lumilang_hit_math.h's hit_outline() on doubled coordinates, a
    pixel by its centre, with y stretched in float as lumilang_hit.inc's polygon_covers() does, integer for integer."""
    stretch = _float32(pad / pad_y) if pad_y and pad_y != pad else None

    def down(length):   # lroundf(length * stretch): half away from zero
        return length if stretch is None else int(math.copysign(math.floor(abs(_float32(length * stretch)) + 0.5), length))

    ring = [(2 * pts[i], down(2 * pts[i + 1])) for i in range(0, len(pts), 2)]
    ux0, uy0, r, inside = 2 * px + 1, down(2 * py + 1), 2 * pad, False
    for i, (bx, by) in enumerate(ring):
        ax, ay = ring[i - 1]
        dx, dy, ux, uy = bx - ax, by - ay, ux0 - ax, uy0 - ay
        cr = dx * uy - dy * ux
        if (ay > uy0) != (by > uy0) and (cr < 0 if ay > by else cr > 0):
            inside = not inside
        if r <= 0:
            continue
        len2, t = dx * dx + dy * dy, ux * dx + uy * dy
        if 0 < t < len2:
            if abs(cr) * 16 <= r * math.isqrt(len2 << 8):
                return True
        else:
            if t >= len2 and len2:
                ux, uy = ux0 - bx, uy0 - by
            if ux * ux + uy * uy <= r * r:
                return True
    return inside


class Region:
    """A touchable area as a pixel predicate over a bounding box (x1, y1, x2, y2), x2 and y2 exclusive."""

    def __init__(self, bbox, has):
        self.bbox, self.has = bbox, has

    def pixels(self, clip=None):
        x1, y1, x2, y2 = self.bbox
        if clip:
            x1, y1, x2, y2 = max(x1, clip[0]), max(y1, clip[1]), min(x2, clip[2]), min(y2, clip[3])
        return [(x, y) for y in range(y1, y2) for x in range(x1, x2) if self.has(x, y)]


def raster_overlap(a, b):
    """Pixels two regions share."""
    clip = (max(a.bbox[0], b.bbox[0]), max(a.bbox[1], b.bbox[1]), min(a.bbox[2], b.bbox[2]), min(a.bbox[3], b.bbox[3]))
    return len(a.pixels(clip)) if clip[0] < clip[2] and clip[1] < clip[3] and b.pixels(clip) else 0


def _rim(region):
    on = set(region.pixels())
    return [p for p in on if any((p[0] + dx, p[1] + dy) not in on for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]


def raster_gap(a, b):
    """The shortest distance between two regions' outlines, rim pixel to rim pixel; 0 once they share a pixel."""
    if raster_overlap(a, b):
        return 0.0
    ra, rb = _rim(a), _rim(b)
    return min((math.hypot(p[0] - q[0], p[1] - q[1]) for p in ra for q in rb), default=math.inf)
