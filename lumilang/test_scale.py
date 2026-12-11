#!/usr/bin/env python3
# @req UI-31
"""A scale is one object LumiLang draws itself, and how LVGL slices its draw changes no pixel.

    python3 lumilang/test_scale.py [--keep DIR]

BANDS: six scales, one per `scale-mode`, with numbers, odd and even widths, numbers past the box and an opacity, render to the
same PNG whole and in draw buffers of 1, 7 and 40 lines: each band places and draws only what falls in it.
MODES: each of the six scale-mode words draws pixels no other does, and a min or max written with an exponent draws as the
number written out. ONE: the tree dump holds the same three objects (the dial's box, its group and its ring) for a 6-tick and for a 121-tick
scale: a tick costs no widget. Every document is lowered to the std library's components first, as lumilanglib does
for the panel (lumilang/libdoc.py). PAINT: a class's
`scale-color` moves pixels (the draw reads its paint), and `scale-labels: false` draws fewer. REFUSE: lumilangcheck
accepts every document drawn here. ALIGN: on round 480, 466 and 240 boards and a 480x320 rectangle, each tick of a
41-tick dial and of a 121-tick knurl, measured from its antialiased pixels against the ring its scale draws, is
centred on the ring within 0.7 px (0.1 for an odd stroke width), and on its angle, its length and the ring within 1.2 px (a stroke's ends are whole
pixels: 0.5 for an odd width): no background between them, nothing past the ring's outer edge. `--harness` judges another build (`--align-only`: main's lv_scale, say). Needs
`python3 lumilang/render_harness/build.py`.
"""
from pathlib import Path
import argparse
import json
import math
import subprocess
import sys
import tempfile

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent / "plugin" / "host" / "render"))
from render_test_util import png_rgb  # noqa: E402
sys.path.insert(0, str(HERE))
import libdoc  # noqa: E402

HARNESS = HERE / "render_harness" / "build" / "render_harness"
LUMILANGCHECK = HERE.parent / "node_modules" / ".bin" / "lumilangcheck"
MANIFEST = HERE / "manifest.example.json"
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


CLASSES = {
    "dial": {"scale-width": 4, "scale-tick-length": 24},
    "thin": {"scale-width": 1, "scale-tick-length": 9, "scale-color": "#d0c8b0"},
    "bar": {"scale-width": 3, "scale-tick-length": 10},
    "faint": {"scale-width": 2, "scale-tick-length": 7, "opacity": 55},
    "red": {"scale-color": "#e04040"},
}


def scale(cls, mode, width, height, ticks=41, every=5, labels=True, **more):
    node = {"type": "scale", "class": cls, "scale-mode": mode, "width": width, "height": height,
            "scale-ticks": ticks, "scale-major-every": every, "scale-labels": labels, "min": 0, "max": 80}
    node.update(more)
    return node


def six(cls_extra=None, labels=True):
    def cls(name):
        return [name, cls_extra] if cls_extra else name
    top = [scale(cls("dial"), "round-inner", 110, 110, labels=labels, **{"from": 135, "to": 45}),
           scale(cls("thin"), "round-outer", 70, 70, ticks=121, every=10, labels=labels),
           scale(cls("faint"), "vertical-left", 40, 110, ticks=11, labels=labels)]
    bottom = [scale(cls("bar"), "horizontal-bottom", 120, 40, ticks=21, labels=labels),
              scale(cls("bar"), "horizontal-top", 120, 40, ticks=21, labels=labels),
              scale(cls("thin"), "vertical-right", 40, 100, ticks=6, every=1, labels=labels)]
    rows = [{"type": "row", "width": "fill", "height": 120, "gap": 6, "children": top},
            {"type": "row", "width": "fill", "height": 110, "gap": 6, "children": bottom}]
    return {"lumilang": 1, "id": "scales", "classes": CLASSES,
            "root": {"type": "col", "width": "fill", "height": "fill", "children": rows}}


def lowered(path):
    """`path`'s document as the panel receives it: its scales lowered to std instances and resolved (lumilanglib)."""
    out = path.with_name(path.stem + ".resolved.json")
    out.write_text(libdoc.resolved_text(path))
    return out


def draw(scratch, doc, name, *extra):
    """The PNG render_harness draws of `doc` at 320x240, or b"" after a failure named."""
    (scratch / f"{name}.lumi.json").write_text(doc if isinstance(doc, str) else json.dumps(doc))
    out = scratch / f"{name}.png"
    command = [str(HARNESS), "--doc", str(lowered(scratch / f"{name}.lumi.json")), "--size", "320x240", "--dpi", "150"]
    run = subprocess.run(command + ["--out", str(out), *extra], capture_output=True, text=True)
    if run.returncode == 0:
        return out.read_bytes()
    fail(f"{name}: render_harness exit {run.returncode}: {run.stderr[-300:]}")
    return b""


def bands(scratch):
    doc = six()
    whole = draw(scratch, doc, "whole")
    if not whole:
        return
    for lines in (1, 7, 40):
        if draw(scratch, doc, f"band{lines}", "--band", str(lines)) != whole:
            fail(f"six scales in a draw buffer of {lines} lines differ from the whole draw")
    print(f"bands: six scales whole and in 1, 7 and 40 line bands, {len(whole)} B PNG")


def one_object(scratch):
    counts = {}
    for ticks in (6, 121):
        doc = {"lumilang": 1, "id": "one", "classes": CLASSES,
               "root": {"type": "col", "width": "fill", "height": "fill",
                        "children": [scale("dial", "round-inner", 160, 160, ticks=ticks, id="s")]}}
        src = scratch / f"one{ticks}.lumi.json"
        src.write_text(json.dumps(doc))
        dump = scratch / f"one{ticks}.json"
        run = subprocess.run([str(HARNESS), "--doc", str(lowered(src)), "--size", "320x240", "--out", str(scratch / f"one{ticks}.png"),
                              "--dump", str(dump)], capture_output=True, text=True)
        if run.returncode:
            fail(f"one{ticks}: render_harness exit {run.returncode}: {run.stderr[-300:]}")
            continue
        tree = json.loads(dump.read_text())
        nodes = tree["nodes"]
        mine = [index for index, node in enumerate(nodes) if node.get("name") == "s"]
        under = [node for node in nodes if mine and node.get("parent") == mine[0]]
        counts[ticks] = len(nodes)
        if len(mine) != 1 or len(under) != 2:
            fail(f"a {ticks}-tick scale is {len(mine)} objects with {len(under)} under it, not a box with its group and its ring")
    if len(counts) == 2 and counts[6] != counts[121]:
        fail(f"a 121-tick scale is {counts[121]} objects and a 6-tick one {counts[6]}: a tick costs a widget")
    print("one: a 6-tick and a 121-tick scale are the same three objects: a box, its group and its ring")


def paint(scratch):
    plain = draw(scratch, six(), "plain")
    if plain and draw(scratch, six("red"), "red") == plain:
        fail("a class's scale-color moved no pixel")
    if plain and draw(scratch, six(labels=False), "bare") == plain:
        fail("scale-labels: false drew the same pixels as true")
    print("paint: scale-color and scale-labels reach the pixels")


def modes(scratch):
    """Each scale-mode draws pixels no other does, and a bound written with an exponent draws as the number written out."""
    seen = {}
    for mode in ("round-inner", "round-outer", "horizontal-top", "horizontal-bottom", "vertical-left", "vertical-right"):
        doc = {"lumilang": 1, "id": "mode", "classes": CLASSES,
               "root": {"type": "col", "width": "fill", "height": "fill", "children": [scale("thin", mode, 100, 100, ticks=11, every=5)]}}
        png = draw(scratch, doc, f"mode-{mode}")
        twin = next((other for other, drawn in seen.items() if drawn == png), None)
        if png and twin:
            fail(f"scale-mode {mode} draws the pixels of {twin}")
        seen[mode] = png
    doc = {"lumilang": 1, "id": "bounds", "classes": CLASSES,
           "root": {"type": "col", "width": "fill", "height": "fill",
                    "children": [scale("thin", "round-inner", 120, 120, ticks=11, every=5, **{"min": -10, "max": 250})]}}
    written = json.dumps(doc)
    plain = draw(scratch, written, "bounds-plain")
    for low, high in (("-1E1", "2.5E2"), ("-1e+1", "2.5e2"), ("-100e-1", "250e0")):
        text = written.replace('"min": -10', f'"min": {low}').replace('"max": 250', f'"max": {high}')
        if text == written or draw(scratch, text, "bounds-exponent") != plain:
            fail(f"a scale bound written {low} .. {high} does not draw as -10 .. 250")
    print(f"modes: six scale-mode words draw {len(set(seen.values()))} different pictures; exponent bounds draw as written out")


def sendable(scratch):
    for name, doc in (("six", six()), ("red", six("red")), ("bare", six(labels=False))):
        src = scratch / f"check-{name}.lumi.json"
        src.write_text(json.dumps(doc))
        run = subprocess.run([str(LUMILANGCHECK), str(src), "--manifest", str(MANIFEST)], capture_output=True, text=True)
        if run.returncode:
            fail(f"lumilangcheck refused {name}, a document the renderer draws:\n{run.stdout[-600:]}")


# ALIGN: name, screen, shape, dpi, dial, tick width, major tick length (benchmarks/arc-scale's sc41 dial on each board)
ALIGN_BOARDS = (("round 480", 480, 480, "round", 150, 400, 4, 24), ("round 466", 466, 466, "round", 150, 386, 4, 23),
                ("round 240", 240, 240, "round", 190, 200, 2, 12), ("rect 480x320", 480, 320, "rect", 165, 300, 3, 18))
ALIGN_LIMIT = 0.7    # px: the most the ticks may be off their ring's centre: a 1 or 3 px stroke is within 0.1 px, a 2 or 4 px
                     # one up to 0.66 px (its ends are whole pixels; the C filled its ticks at 1/256 px)
STROKE_LIMIT = 1.25  # px: one tick off its angle, its length, the ring or past it: a stroke's ends are whole pixels (the
                     # C filled its ticks at 1/256 px; a 1 or 3 px tick measures within 0.5 px, a 2 or 4 px one within
                     # 1.20: 1.17 when the ring was LVGL's arc, whose edges read 0.04 px inside its stroke, 1.20 now the ring is
                     # LumiLang's own and sits on its radius, the tick unmoved), and a 1 px tick's end reads +-0.35 px through row sampling
STEP = 0.25          # px between samples along a profile


class Coverage:
    """A render as white's share of each pixel over the background at the dial's centre, read bilinearly between
    pixel centres: pixel (x, y) covers [x, x + 1) x [y, y + 1), so a ring drawn round a pixel corner is centred on it."""

    def __init__(self, png, width, height):
        rgb = png_rgb(png, width, height)
        middle = ((height // 2) * width + width // 2) * 3
        background = rgb[middle:middle + 3]
        spans = [max(1, 255 - channel) for channel in background]
        self.width, self.height = width, height
        self.share = [min(1.0, max(0.0, sum((rgb[pixel + channel] - background[channel]) / spans[channel]
                                            for channel in range(3)) / 3)) for pixel in range(0, len(rgb), 3)]

    def at(self, x, y):
        left, top = math.floor(x - 0.5), math.floor(y - 0.5)
        across, down = x - 0.5 - left, y - 0.5 - top

        def pixel(column, row):
            inside = 0 <= column < self.width and 0 <= row < self.height
            return self.share[row * self.width + column] if inside else 0.0
        return ((1 - across) * (1 - down) * pixel(left, top) + across * (1 - down) * pixel(left + 1, top)
                + (1 - across) * down * pixel(left, top + 1) + across * down * pixel(left + 1, top + 1))


def circle_fit(points):
    """Kasa's least-squares circle through `points`: its centre and radius."""
    mean_x, mean_y = sum(x for x, _ in points) / len(points), sum(y for _, y in points) / len(points)
    sums = dict.fromkeys(("uu", "vv", "uv", "uuu", "vvv", "uvv", "vuu"), 0.0)
    for x, y in points:
        across, down = x - mean_x, y - mean_y
        for name, value in (("uu", across * across), ("vv", down * down), ("uv", across * down), ("uuu", across ** 3),
                            ("vvv", down ** 3), ("uvv", across * down * down), ("vuu", down * across * across)):
            sums[name] += value
    right_across, right_down = (sums["uuu"] + sums["uvv"]) / 2, (sums["vvv"] + sums["vuu"]) / 2
    denominator = sums["uu"] * sums["vv"] - sums["uv"] ** 2
    centre_across = (right_across * sums["vv"] - right_down * sums["uv"]) / denominator
    centre_down = (right_down * sums["uu"] - right_across * sums["uv"]) / denominator
    radius = math.sqrt(centre_across ** 2 + centre_down ** 2 + (sums["uu"] + sums["vv"]) / len(points))
    return (mean_x + centre_across, mean_y + centre_down), radius


def offset_fit(rows):
    """Least squares of offset = turn + dx * across_x + dy * across_y over rows (across_x, across_y, offset)."""
    matrix = [[0.0] * 4 for _ in range(3)]
    for across_x, across_y, offset in rows:
        vector = (1.0, across_x, across_y)
        for row in range(3):
            for column in range(3):
                matrix[row][column] += vector[row] * vector[column]
            matrix[row][3] += vector[row] * offset
    for pivot in range(3):
        for row in range(3):
            if row != pivot:
                factor = matrix[row][pivot] / matrix[pivot][pivot]
                matrix[row] = [value - factor * base for value, base in zip(matrix[row], matrix[pivot])]
    return [matrix[row][3] / matrix[row][row] for row in range(3)]


def cap_reach(width):
    """How far a round cap's polygon, as rast_stroke() steps it, reaches past its centre on average across the
    stroke: its area over its width, so a tick's measured end can be held to where its tip is meant to be."""
    steps = 1 if width < 2 else 2 if width < 4 else 3 if width < 8 else 5 if width < 16 else 7
    return (steps + 1) / 2 * (width / 2) ** 2 * math.sin(math.pi / (steps + 1)) / width


def band(near, far):
    """Radii or offsets from `near` to `far`, STEP apart."""
    return [near + count * STEP for count in range(int((far - near) / STEP) + 1)]


def integral(values):
    """The trapezoid rule over samples STEP apart."""
    return (sum(values) - (values[0] + values[-1]) / 2) * STEP


class Dial:
    """A rendered dial measured against its own ring: `ring()` fits the ring, `tick()` measures one tick."""

    def __init__(self, coverage, centre, dial, width, ticks, start, sweep):
        self.coverage, self.centre, self.width, self.start, self.sweep = coverage, centre, width, start, sweep
        self.spacing = sweep / (ticks - 1)
        self.angles = [start + index * self.spacing for index in range(ticks)]
        self.middle = dial / 2 - width / 2

    def ray(self, radius, angle, across=0.0):
        cosine, sine = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        return self.coverage.at(self.centre[0] + radius * cosine - across * sine,
                                self.centre[1] + radius * sine + across * cosine)

    def ring(self):
        """The ring's middle on a ray half way between each pair of ticks, a circle through them, three times over."""
        for _ in range(3):
            points, widths = [], []
            for angle in self.angles[:-1]:
                angle += self.spacing / 2
                radii = band(self.middle - 3 * self.width - 2, self.middle + 3 * self.width + 2)
                shares = [self.ray(radius, angle) for radius in radii]
                total = integral(shares)
                mean = integral([radius * share for radius, share in zip(radii, shares)]) / total
                widths.append(total)
                points.append((self.centre[0] + mean * math.cos(math.radians(angle)),
                               self.centre[1] + mean * math.sin(math.radians(angle))))
            self.centre, self.middle = circle_fit(points)
        self.ring_width = sum(widths) / len(widths)
        self.inner, self.outer = self.middle - self.ring_width / 2, self.middle + self.ring_width / 2

    def axis(self, radius, angle, shift):
        """White's share of a cut across a tick at `radius`, its own width wide, `shift` px off the ray."""
        cut = band(-self.width / 2, self.width / 2)
        return sum(self.ray(radius, angle, shift + across) for across in cut) / len(cut)

    def beyond(self, angle, shift):
        """How far white reaches past the ring's middle along a ray."""
        return integral([self.axis(radius, angle, shift) for radius in band(self.middle, self.middle + 3 * self.width)])

    def tick(self, index, length):
        """Tick `index`'s offset across its axis, the background between it and the ring, how far its free end lies
        from where its tip is meant to be, and how far it reaches past the ring's outer edge."""
        angle, inner, width = self.angles[index], self.inner, self.width
        window = min(self.spacing * math.pi / 180 * (inner - length) / 2, 2.5 * width)
        offsets = []
        for radius in band(inner - length + width, inner - width):
            shares = [(across, self.ray(radius, angle, across)) for across in band(-window, window)]
            offsets.append(sum(across * share for across, share in shares) / sum(share for _, share in shares))
        offset = sum(offsets) / len(offsets)
        near, far = inner - length + width, inner - width
        body = sum(self.axis(near + part * (far - near) / 8, angle, offset) for part in range(9)) / 9
        reach = band(inner - length - 3 * width, (near + far) / 2)
        free = reach[-1] - integral([min(1.0, self.axis(radius, angle, offset) / body) for radius in reach])
        gap = integral([1.0 - min(1.0, self.axis(radius, angle, offset) / body) for radius in band(reach[-1], self.middle)])
        beside = [side for side in (angle - self.spacing / 2, angle + self.spacing / 2)
                  if self.sweep >= 360 or self.start < side < self.start + self.sweep]
        past = self.beyond(angle, offset) - sum(self.beyond(side, 0.0) for side in beside) / len(beside)
        end_tick = self.sweep < 360 and index in (0, len(self.angles) - 1)   # half of it lies past the ring's end
        return {"index": index, "angle": angle, "offset": offset, "gap": None if end_tick else gap,
                "end": free - (inner - length + width / 2 - cap_reach(width)), "past": None if end_tick else past}


def align_render(scratch, harness, name, board, ticks, every, tick_width, tick_length, start, sweep):
    """`board`'s dial of `ticks` ticks in white on its own screen, as coverage; None after a failure named."""
    _, screen_width, screen_height, shape, dpi, dial, _, _ = board
    cls = {"scale-width": tick_width, "scale-tick-length": tick_length, "scale-color": "#ffffff"}
    node = scale("align", "round-inner", dial, dial, ticks=ticks, every=every, labels=False, at=[50, 50],
                 **{"min": 0, "max": ticks - 1, "from": start, "to": (start + sweep) % 360})
    doc = {"lumilang": 1, "id": "align", "classes": {"align": cls},
           "root": {"type": "box", "width": "fill", "height": "fill", "children": [node]}}
    (scratch / f"{name}.lumi.json").write_text(json.dumps(doc))
    run = subprocess.run([str(harness), "--doc", str(lowered(scratch / f"{name}.lumi.json")), "--size", f"{screen_width}x{screen_height}",
                          "--shape", shape, "--dpi", str(dpi), "--out", str(scratch / f"{name}.png")],
                         capture_output=True, text=True)
    if run.returncode:
        fail(f"{name}: render_harness exit {run.returncode}: {run.stderr[-300:]}")
        return None
    return Coverage(scratch / f"{name}.png", screen_width, screen_height)


def align_judge(label, measure, measured):
    """Print a dial's worst figures and fail each past its limit."""
    rows = [(-math.sin(math.radians(tick["angle"])), math.cos(math.radians(tick["angle"])), tick["offset"])
            for tick in measured]
    _, shift_x, shift_y = offset_fit(rows)
    figures = {"centre": (math.hypot(shift_x, shift_y), None)}
    for key in ("offset", "gap", "end", "past"):
        figures[key] = max((tick[key] if key == "past" else abs(tick[key]), tick["index"])
                           for tick in measured if tick[key] is not None)
    print(f"align: {label}: ring at ({measure.centre[0]:.2f}, {measure.centre[1]:.2f}), {measure.inner:.2f}.."
          f"{measure.outer:.2f} px; ticks' centre off it by {figures['centre'][0]:.2f} px ({shift_x:+.2f}, {shift_y:+.2f}); "
          f"worst tick: across its angle {figures['offset'][0]:.2f} px (#{figures['offset'][1]}), gap to the ring "
          f"{figures['gap'][0]:.2f} px (#{figures['gap'][1]}), free end off {figures['end'][0]:.2f} px (#{figures['end'][1]}), "
          f"past the ring {figures['past'][0]:+.2f} px (#{figures['past'][1]})")
    if figures["centre"][0] > ALIGN_LIMIT:
        fail(f"{label}: its ticks are centred {figures['centre'][0]:.2f} px off its ring's centre")
    for key, what in (("offset", "off its angle by"), ("gap", "short of the ring by"), ("end", "off its length by"),
                      ("past", "past the ring's outer edge by")):
        if figures[key][0] > STROKE_LIMIT:
            fail(f"{label}: tick {figures[key][1]} is {what} {figures[key][0]:.2f} px")


def align(scratch, harness):
    """Each tick of a 41-tick dial and a 121-tick knurl against the ring its own scale draws, on four boards."""
    for board in ALIGN_BOARDS:
        name, screen_width, screen_height, _, _, dial, width, length = board
        knurl = max(4, round(dial * 0.02))
        for kind, tick_width, tick_length, ticks, every, start, sweep in (("dial", width, length, 41, 5, 135, 270),
                                                                         ("knurl", 1, knurl, 121, 1, 270, 360)):
            coverage = align_render(scratch, harness, f"align-{name.replace(' ', '')}-{kind}", board, ticks, every,
                                    tick_width, tick_length, start, sweep)
            if not coverage:
                continue
            measure = Dial(coverage, (screen_width / 2, screen_height / 2), dial, tick_width, ticks, start, sweep)
            measure.ring()
            measured = [measure.tick(index, tick_length if index % every == 0 else tick_length * 3 // 5)
                        for index in range(ticks)]
            align_judge(f"{name} {kind} ({ticks} ticks, {tick_width} px wide)", measure, measured)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep", help="write the renders here instead of a temporary directory")
    parser.add_argument("--harness", default=str(HARNESS), help="another render_harness build to judge (ALIGN only)")
    parser.add_argument("--align-only", action="store_true", help="run ALIGN alone, e.g. against main's build")
    arguments = parser.parse_args()
    harness = Path(arguments.harness)
    if not harness.exists():
        print(f"{harness} is not built: python3 lumilang/render_harness/build.py")
        return 2
    with tempfile.TemporaryDirectory() as temporary:
        scratch = Path(arguments.keep) if arguments.keep else Path(temporary)
        scratch.mkdir(parents=True, exist_ok=True)
        if not arguments.align_only:
            bands(scratch)
            one_object(scratch)
            paint(scratch)
            modes(scratch)
            sendable(scratch)
        align(scratch, harness)
    print(f"{len(FAILS)} failures" if FAILS else "test_scale: ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
