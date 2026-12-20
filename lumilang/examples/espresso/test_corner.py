#!/usr/bin/env python3
"""Pixel-level regression for the UI-48 corner-clip apex defect
(research/ui48-corner-apex-defect.md): a closed fill's own boundary
segment, double-stroked, mixed the fill's colour into a clip-masked
corner pixel that should only ever be a bg<->border antialiasing blend -
a small sliver poking past where the border's antialiasing puts its own
edge.

    python3 lumilang/examples/espresso/test_corner.py

Reads the committed espresso-480.png directly - no render_harness build
needed, so this runs anywhere the committed PNG is checked out.
Self-referential: `bg`, `border` and `fill` are sampled from the image
itself (never hardcoded), and the check itself (`coverage_spread()`) is a
property of any two-colour antialiased edge, not a fixed pixel coordinate
- a theme or layout change does not need a matching edit here.
"""
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent.parent))
from displaysim import read_png  # noqa: E402

PNG = Path(__file__).absolute().parent / "espresso-480.png"

# Not 0: a border pixel next to the fill legitimately picks up a little of
# it from ordinary sequential compositing (border then fill, both at the
# same partial coverage) - inherent, measured up to ~0.81 even fixed. The
# double-composite bug measured ~1.07 on the same pixel - margin both ways.
SPREAD_THRESHOLD = 0.9

# A pixel holding less border than this is the water's soft surface against the empty tank, not the border's edge.
BORDER_SHARE_MIN = 0.1

# The tank's own quadrant: loose enough for a layout tweak, tight enough to
# exclude the "Stop" button and shot trend trace (see sample_reference_colours).
TANK_SEARCH_X, TANK_SEARCH_Y = range(0, 100), range(110, 200)


def dist2(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b))


def coverage_spread(px_colour, bg, border):
    """How inconsistent a pixel's three channels are with ONE shared
    antialiasing coverage fraction between `bg` and `border` alone.

    A clean two-colour blend is `bg + t * (border - bg)` for a SINGLE t
    shared by every channel - solving t per channel independently and
    comparing them is exactly the fingerprint the UI-48 apex bug left: a
    channel pulled toward the fill colour (which has a much lower red and
    much higher green/blue than the border) disagrees sharply with the
    other two, in a way a pure bg/border edge never can - a redundant
    fill/stroke composite is a THIRD colour mixed in, not noise on a real
    two-colour edge.
    """
    ts = []
    for p, b, o in zip(px_colour, bg, border):
        span = o - b
        ts.append((p - b) / span if span else 0.0)
    return max(ts) - min(ts)


def border_share(px_colour, bg, border, fill):
    """How much `border` a pixel holds when it is read as bg + a*(border-bg) + b*(fill-bg), solved over its three
    channels: a pixel where the water's soft edge meets the empty tank (bg and fill alone) holds none."""
    u = [o - b for o, b in zip(border, bg)]
    v = [f - b for f, b in zip(fill, bg)]
    d = [p - b for p, b in zip(px_colour, bg)]
    uu, vv, uv = sum(x * x for x in u), sum(x * x for x in v), sum(x * y for x, y in zip(u, v))
    du, dv = sum(x * y for x, y in zip(d, u)), sum(x * y for x, y in zip(d, v))
    det = uu * vv - uv * uv
    return (du * vv - dv * uv) / det if det else 0.0


def find_box(rows, colour, x_range, y_range):
    """The tight bounding box of pixels near `colour`, restricted to
    `x_range`/`y_range` - located by colour, not a hardcoded coordinate,
    but bounded to the region searched so a colour reused by an unrelated
    widget elsewhere on the panel (the boiler dial also strokes in the
    same `outline` token) cannot pull the box across the whole screen."""
    xs, ys = [], []
    for y in y_range:
        row = rows[y]
        for x in x_range:
            if dist2(tuple(row[x * 3:x * 3 + 3]), colour) < 100:
                xs.append(x)
                ys.append(y)
    if not xs:
        return None
    return min(xs), min(ys), max(xs), max(ys)


def sample_reference_colours(px, bg):
    """(fill, border): the tank's own two solid, large-area colours, found
    in a window loose enough to survive a layout tweak but tight enough to
    exclude the "Stop" button and the shot trend trace (both a different,
    accent colour, and both large enough to otherwise dominate the count).
    Ordered by area, not a hardcoded hue assumption - a fill is always
    bigger than the thin `border_w` ring drawn around it."""
    hist = Counter(px(x, y) for y in TANK_SEARCH_Y for x in TANK_SEARCH_X
                   if px(x, y) != bg)
    top2 = hist.most_common(2)
    assert len(top2) == 2 and top2[0][1] > 50 and top2[1][1] > 50, \
        f"expected two solid large-area colours (fill, border), got {top2}"
    return top2[0][0], top2[1][0]


def locate_tank_box(rows, w, h, fill, border):
    """The tank's own border box, found via its fill colour first (unique
    to the tank - `border`'s own colour, the theme's `outline` token, is
    shared with the boiler dial's stroke and would as happily pull the box
    across the whole screen), then widened by a margin past the border's
    own width/antialiasing fringe but short of the next widget over (the
    "Tank" caption sits close enough that a looser margin picks up stray
    antialiased text pixels that happen to land near the border colour by
    chance)."""
    fill_box = find_box(rows, fill, TANK_SEARCH_X, TANK_SEARCH_Y)
    assert fill_box, "could not find the tank's own fill by colour"
    fx1, fy1, fx2, fy2 = fill_box
    margin = 6
    bx = range(max(0, fx1 - margin), min(w, fx2 + margin))
    by = range(max(0, fy1 - margin), min(h, fy2 + margin))
    box = find_box(rows, border, bx, by)
    assert box, "could not find the tank's own border box by colour"
    return box


def scan_for_contamination(px, w, box, bg, border, fill):
    """Every pixel on the box's own outer (bg-facing) antialiasing edge
    that is not a clean two-colour bg<->border blend. Skips solid bg/
    border/fill pixels and the border's own INNER edge (a real, expected
    border<->fill blend where the ring meets the water - not what UI-48's
    own defect was, which is fill showing on the OUTER, bg-facing side of
    the border; only a pixel genuinely closer to bg than to fill is on
    that outer edge at all)."""
    box_x1, box_y1, box_x2, box_y2 = box
    checks = 0
    failures = []
    # Every row the box's own left edge could plausibly be rounded on -
    # generous margin past the box's own short-side/2 radius clamp.
    for y in range(box_y1, box_y2 + 1):
        for x in range(box_x1 - 2, box_x2 + 3):
            if not (0 <= x < w):
                continue
            colour = px(x, y)
            if (dist2(colour, bg) < 25 or dist2(colour, border) < 25
                    or dist2(colour, fill) < 400
                    or dist2(colour, bg) >= dist2(colour, fill)):
                continue
            if border_share(colour, bg, border, fill) < BORDER_SHARE_MIN:
                continue   # the water's own soft edge against the empty tank: a clean bg<->fill blend
            checks += 1
            spread = coverage_spread(colour, bg, border)
            if spread > SPREAD_THRESHOLD:
                failures.append((x, y, colour, spread))
    return checks, failures


def report(checks, failures):
    if not failures:
        print(f"espresso corner: {checks} pixel(s) checked, 0 failures")
        return 0
    print(f"FAIL  espresso corner: {len(failures)} pixel(s) are not a clean "
          f"bg<->border antialiasing blend - a third colour (the fill) is mixed in")
    for x, y, colour, spread in failures[:10]:
        print(f"      ({x},{y}) = {colour}  spread={spread:.2f}")
    print(f"espresso corner: {checks} pixel(s) checked, {len(failures)} failure(s)")
    return 1


def main():
    if PNG.read_bytes().startswith(b"version https://git-lfs.github.com/spec/v1"):
        sys.exit(f"{PNG.name} is a Git LFS pointer, not the picture: git lfs pull --include={PNG.relative_to(PNG.parents[3])}")
    w, h, rows = read_png(PNG)

    def px(x, y):
        return tuple(rows[y][x * 3:x * 3 + 3])

    bg = px(0, 0)
    fill, border = sample_reference_colours(px, bg)
    box = locate_tank_box(rows, w, h, fill, border)
    checks, failures = scan_for_contamination(px, w, box, bg, border, fill)
    return report(checks, failures)


if __name__ == "__main__":
    sys.exit(main())
