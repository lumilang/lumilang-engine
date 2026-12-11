#!/usr/bin/env python3
# @req UI-134
"""`fill-glow` is the soft-light kernel, on a node and as a light (a `box` in a `shapes` group, placed by `fill-glow-at`):
its coverage, its mix and its two-ink stipple equal an integer oracle, a run of lights draws as the lights one by one, and
a glow is never its own opaque ground.

    python3 lumilang/test_glow_soft.py [--keep DIR]

COVER: lumilang_paint_math.h's paint_glow_row(), host-compiled and LVGL-free, equals the oracle's soft ellipse on every pixel
of nine boxes at four glows and six focuses, drawn whole and from another column. Tolerance: none.
FRAME: node glows and lights of odd, even, tall and wide boxes, focus 1-99, glow 1-100 and opacity 35-100, rendered on a
plain ground, equal the oracle's dithered mix; on a two-ink panel the ink of a whole flat box on that panel where the
alpha under the opacity passes the 4x4 threshold, with no hairline and no grey. Tolerance: none.
PATCH: on two inks a glow stated in a size class's patch draws as one stated in the class, with no hairline (exact).
RUN: lights in a `repeat` draw the same pixels as the same lights written one by one (exact).
MOVE: a light that moves or resizes, alone or in a run, redrawn band by band ends as a fresh draw of where it went.
PLACE: a focus stated beside the light (its own class in either order, a size class's patch, the node's style) places the
node's glow and the group's light as a focus in the light's own class does.
SHADOW: a light draws no box shadow, with or without a corner stated.
CACHE: a glow that is its own `cache` surface, and a cached group of lights, draw as uncached over a plain ground; over a
ramp the copy is refused and named. Needs `python3 lumilang/render_harness/build.py`.
"""
from pathlib import Path
import argparse
import json
import subprocess
import sys
import tempfile

HERE = Path(__file__).absolute().parent
HARNESS = HERE / "render_harness" / "build" / "render_harness"
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host" / "render"))   # the engine's, also through the link
from render_test_util import png_rgb  # noqa: E402

BAYER = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)
SIZE = (320, 240)
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


# ------------------------------------------------------------ the oracle ---

def oracle_cover(width, height, glow, at, column, row):
    """The soft ellipse, each term divided out: half pixels, the focus `at` percent down (0 the centre), the falloff in 1/2^30
    with each axis's reciprocal truncated, 255 - (255 - soft(4096 - q / 2^18)) * glow / 100."""
    focus = (2 * height * (at or 50) + 50) // 100
    across, down = 2 * column - (width - 1), 2 * row + 1 - focus
    reach = focus if down < 0 else 2 * height - focus
    falloff = down * down * ((1 << 30) // (reach * reach)) + across * across * ((1 << 30) // (width * width))
    soft = min(255, ((4096 - (falloff >> 18)) ** 2 + 32768) >> 16) if falloff < 1 << 30 else 0
    return 255 - (255 - soft) * glow // 100


def mix2(first, second):
    return (first * second) >> 8   # LV_OPA_MIX2


def opacity_of_percent(percent):
    return (percent * 255 + 50) // 100


def oracle_mix(fg, bg, alpha, x, y):
    """rast_mix565 with the ordered threshold of panel pixel (x, y) folded into its rounding."""
    if alpha >= 253 or fg == bg:
        return fg
    m, t = (alpha + 4) >> 3, BAYER[(y & 3) * 4 + (x & 3)] * 2 + 1
    f, b = (fg | fg << 16) & 0x07E0F81F, (bg | bg << 16) & 0x07E0F81F
    res = (((((f - b) * m + t * 0x200801) & 0xFFFFFFFF) >> 5) + b) & 0x07E0F81F
    return ((res >> 16) | res) & 0xFFFF


def oracle_pixel(ink, ground, cover, opacity, two_inks, x, y):
    """A glow pixel as paint_draw() blends it: `opacity` is the draw's, the layer's over the fill's."""
    alpha = mix2(cover, opacity)
    if two_inks:
        return ink if alpha > BAYER[(y & 3) * 4 + (x & 3)] * 16 + 8 else ground
    return oracle_mix(ink, ground, alpha, x, y) if alpha > 2 else ground


# ----------------------------------------------------------------- cover ---

KERNEL_C = r"""
#include <stdio.h>
#include "engine/lumilang_paint_math.h"
static void glow_row(const paint_frame_t *frame, int from, int row, int count, uint8_t *out)   /* what the kernel leaves clear is 0 */
{
    int32_t first, last;
    memset(out, 0, (size_t) count);
    paint_glow_row(frame, from, row, count, out, &first, &last);
}
int main(void)
{
    static const int BOXES[][2] = { { 1, 1 }, { 2, 3 }, { 7, 5 }, { 40, 40 }, { 41, 40 }, { 120, 37 }, { 37, 120 }, { 195, 195 }, { 480, 320 } };
    static const int GLOWS[] = { 1, 60, 99, 100 }, FOCUSES[] = { 0, 1, 12, 50, 88, 99 };
    static uint8_t whole[480], cut[480];
    static uint16_t colour[1];
    for (unsigned b = 0; b < sizeof BOXES / sizeof BOXES[0]; b++)
        for (unsigned g = 0; g < sizeof GLOWS / sizeof GLOWS[0]; g++)
            for (unsigned f = 0; f < sizeof FOCUSES / sizeof FOCUSES[0]; f++) {
                paint_recipe_t recipe = { .stops = 1, .light = { (uint8_t) GLOWS[g], (uint8_t) FOCUSES[f] } };
                const uint16_t stop[3] = { 0, 0, 0 };
                paint_frame_t frame;
                int width = BOXES[b][0], height = BOXES[b][1];
                paint_frame_make(&frame, &recipe, stop, 0, width, height);
                paint_row(&frame, 0, 0, 1, colour);   /* the flat path: the near stop */
                if (colour[0] != stop[0]) return 1;
                for (int row = 0; row < height; row++) {
                    int from = (row * 37 + 11) % width;
                    glow_row(&frame, 0, row, width, whole);
                    glow_row(&frame, from, row, width - from, cut + from);
                    glow_row(&frame, 0, row, from, cut);
                    printf("%d %d %d %d %d", width, height, GLOWS[g], FOCUSES[f], row);
                    for (int column = 0; column < width; column++) printf(" %d %d", whole[column], cut[column]);
                    printf("\n");
                }
            }
    return 0;
}
"""


def cover(scratch):
    source, executable = scratch / "glow_kernel.c", scratch / "glow_kernel"
    source.write_text(KERNEL_C)
    built = subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(HERE), "-I", str(HERE / "engine"), "-I", str(HERE / "include"),
                            str(source), "-o", str(executable)], capture_output=True, text=True)
    if built.returncode:
        return fail(f"the glow kernel does not compile:\n{built.stderr[-600:]}")
    rows = subprocess.run([str(executable)], capture_output=True, text=True, check=True).stdout.splitlines()
    wrong = values = 0
    for line in rows:
        numbers = [int(word) for word in line.split()]
        width, height, glow, at, row = numbers[:5]
        for column in range(width):
            want = oracle_cover(width, height, glow, at, column, row)
            for got in numbers[5 + 2 * column:7 + 2 * column]:
                values += 1
                if got != want:
                    wrong += 1
                    if wrong <= 3:
                        fail(f"cover {width}x{height} glow {glow} at {at} ({column}, {row}): {got}, the oracle {want}")
    if wrong:
        fail(f"cover: {wrong} of {values} values differ from the oracle")
    else:
        print(f"ok    cover: {values} values equal the oracle")


# ---------------------------------------------------------------- render ---

def draw(scratch, doc, name, *extra):
    src, out = scratch / f"{name}.lumi.json", scratch / f"{name}.png"
    src.write_text(json.dumps(doc))
    run = subprocess.run([str(HARNESS), "--doc", str(src), "--size", f"{SIZE[0]}x{SIZE[1]}", "--dpi", "150", "--out", str(out), *extra],
                         capture_output=True, text=True)
    if run.returncode:
        fail(f"{name}: render_harness exit {run.returncode}: {run.stderr[-300:]}")
        return None, run.stderr
    rgb = png_rgb(out, *SIZE)
    return [((rgb[i] >> 3) << 11) | ((rgb[i + 1] >> 2) << 5) | (rgb[i + 2] >> 3) for i in range(0, len(rgb), 3)], run.stderr


def page(kids, ground=None, classes=None, shapes=False, cached=False):
    """`kids` on a plain page, as nodes or as the shapes of one group."""
    cache = {"cache": True} if cached else {}
    children = [{"type": "shapes", "width": "100%", "height": "100%", "children": kids, **cache}] if shapes else [{**child, **cache} for child in kids]
    return {"lumilang": 1, "id": "glow", "classes": {"page": ground or {"background-color": "bg"}, **(classes or {})},
            "root": {"type": "box", "class": "page", "width": "fill", "height": "fill", "padding": 0, "children": children}}


def glow_class(glow, at=None, opacity=None, key="opacity"):
    return {"background-color": "accent", "fill-glow": glow, **({"fill-glow-at": at} if at else {}), **({key: opacity} if opacity else {})}


def differing_pixels(left, right):
    return sum(first != second for first, second in zip(left, right))


def box_of(pixels, ground):
    """The box a flat opaque shape paints over `ground`, and its colour."""
    at = [index for index, pixel in enumerate(pixels) if pixel != ground]
    columns, rows, seen = [index % SIZE[0] for index in at], [index // SIZE[0] for index in at], [pixels[index] for index in at]
    return (min(columns), min(rows), max(columns), max(rows)), max(set(seen), key=seen.count)


# (width, height, at x, at y, glow, fill-glow-at, opacity): odd and even sides, tall and wide, the focus at either end
LIGHTS = [(21, 131, 30, 50, 100, 88, 45), (40, 40, 50, 50, 100, None, None), (37, 120, 70, 45, 100, 12, 60), (151, 97, 45, 55, 60, None, None),
          (9, 3, 20, 20, 100, 99, None), (120, 37, 60, 70, 1, 70, 35), (1, 1, 10, 10, 100, None, None), (230, 180, 50, 50, 100, 30, 100)]
NODES = [(151, 97, 40, 55, 100, None, None), (151, 97, 40, 55, 60, None, None), (60, 140, 45, 50, 100, 80, 50), (140, 140, 50, 50, 100, None, None)]


def draw_opacity_of(opacity, shapes):
    """The opacity paint_draw() draws at: the layer's over the fill's, a light's as shape_draw_box() gives it."""
    fill = opacity_of_percent(opacity or 100)
    if shapes:
        fill = mix2(255, fill) if fill < 253 else 255   # shape_draw_box()'s fill opacity over a stated colour's 255
    return mix2(255, fill)


def oracle_off(got, box, light, ink, ground, two_inks):
    """How many pixels of `got` differ from the oracle's `light` (glow, at, opacity) in `box` over `ground`."""
    x1, y1, x2, y2 = box
    glow, at, opacity = light
    off = 0
    for y in range(SIZE[1]):
        for x in range(SIZE[0]):
            want = ground
            if x1 <= x <= x2 and y1 <= y <= y2:
                want = oracle_pixel(ink, ground, oracle_cover(x2 - x1 + 1, y2 - y1 + 1, glow, at, x - x1, y - y1), opacity, two_inks, x, y)
            off += got[y * SIZE[0] + x] != want
    return off


def frame(scratch, look, extra, shapes):
    """Each case on a plain ground against the oracle: lights by their class `opacity`, node glows by `background-opacity`."""
    two_inks = look == "mono"
    kind = "light" if shapes else "node"
    for index, (width, height, at_x, at_y, glow, at, opacity) in enumerate(LIGHTS if shapes else NODES):
        child = {"type": "box", "class": "glow", "width": width, "height": height, "at": [at_x, at_y]}
        flat, _ = draw(scratch, page([child], classes={"glow": {"background-color": "accent"}}, shapes=shapes), f"flat-{kind}{index}")
        lit = glow_class(glow, at, opacity, "opacity" if shapes else "background-opacity")
        got, _ = draw(scratch, page([child], classes={"glow": lit}, shapes=shapes), f"{kind}{index}-{look}", *extra)
        if flat is None or got is None:
            continue
        ground = flat[0]
        (x1, y1, x2, y2), ink = box_of(flat, ground)
        found_width, found_height = x2 - x1 + 1, y2 - y1 + 1
        if (found_width, found_height) != (width, height):
            fail(f"frame {kind} case {index}: the flat box is {found_width}x{found_height}, not {width}x{height}")
        if two_inks:   # the ink: the colour a whole flat box takes on the two-ink panel; a stipple never mixes it
            whole, _ = draw(scratch, page([child], classes={"glow": {"background-color": "accent"}}, shapes=shapes), f"flat-{kind}{index}-{look}", *extra)
            if whole is None:
                continue
            ground = whole[0]
            _, ink = box_of(whole, ground)
        off = oracle_off(got, (x1, y1, x2, y2), (glow, at, draw_opacity_of(opacity, shapes)), ink, ground, two_inks)
        print(f"{'ok  ' if not off else 'FAIL'}  frame {look} {kind} {width}x{height} glow {glow} at {at or 50} opacity {opacity or 100}: {off} px differ from the oracle")
        if off:
            fail(f"frame {look} {kind} case {index}: {off} px differ from the oracle")


SIZES = ("round", "compact", "regular", "wide", "portrait", "landscape")


def patched(scratch):
    child, mono = {"type": "box", "class": "glow", "width": 151, "height": 97, "at": [40, 55]}, ("--theme-display", "mono")
    whole, _ = draw(scratch, page([child], classes={"glow": glow_class(100)}), "patch-class", *mono)
    when, _ = draw(scratch, page([child], classes={"glow": {"background-color": "accent", "when": {size: {"fill-glow": 100} for size in SIZES}}}), "patch-when", *mono)
    if whole is None or when is None:
        return
    if whole != when:
        fail(f"patch: a glow stated in a size class's patch draws {differing_pixels(whole, when)} px unlike one stated in the class")
    else:
        print("ok    patch: a glow in a size class's patch draws as one in the class")


def run(scratch):
    one = [{"type": "box", "class": "ray", "width": 14, "height": 90, "at": [20 + 15 * ray_index, 45]} for ray_index in range(4)]
    many = [{"type": "repeat", "count": 4, "children": [{"type": "box", "class": "ray", "width": 14, "height": 90, "at": ["{20 + 15 * i}", 45]}]}]
    classes = {"ray": glow_class(100, 88, 60)}
    alone, _ = draw(scratch, page(one, classes=classes, shapes=True), "run-alone")
    looped, _ = draw(scratch, page(many, classes=classes, shapes=True), "run-repeat")
    if alone is None or looped is None:
        return
    if alone != looped:
        fail(f"a run of lights draws {differing_pixels(alone, looped)} px unlike the same lights one by one")
    elif len(set(alone)) < 8:
        fail("the run drew no lights")
    else:
        print("ok    run: a repeat of lights draws the same lights one by one")


def move(scratch):
    steps, final = scratch / "move-steps.json", scratch / "move-final.json"
    steps.write_text(json.dumps([{"pos": 40}, {"pos": 46}]))
    final.write_text(json.dumps({"pos": 46}))
    curtain = {"type": "repeat", "count": 8, "children": [{"type": "box", "class": "glow", "width": 24, "height": 160, "at": ["{10 + i * 10 + pos / 2}", 50]}]}
    for name, child, lit in (("a light that moves", {"type": "box", "class": "glow", "width": 80, "height": 120, "at": ["{pos}", 50]}, glow_class(100)),
                           ("a light that grows", {"type": "box", "class": "glow", "width": "{pos * 2}", "height": 120, "at": [40, 50]}, glow_class(100, 30)),
                           ("a curtain that sways", curtain, glow_class(100, 80, 60))):
        doc = page([child], classes={"glow": lit}, shapes=True)
        stepped, _ = draw(scratch, doc, f"move-{name[2:6]}-steps", "--state", str(steps), "--step-ms", "100", "--partial")
        fresh, _ = draw(scratch, doc, f"move-{name[2:6]}-fresh", "--state", str(final), "--partial")
        if stepped is None or fresh is None:
            continue
        if stepped != fresh:
            fail(f"move: {name}, redrawn band by band, leaves {differing_pixels(stepped, fresh)} px unlike a fresh draw")
        else:
            print(f"ok    move: {name} redraws as a fresh draw")


def place(scratch):
    light, focus = {"background-color": "accent", "fill-glow": 100}, {"fill-glow-at": 20}
    forms = {"in its own class": (["glow", "low"], {}, focus), "in its own class, first": (["low", "glow"], {}, focus),
             "in a size class's patch": (["glow", "low"], {}, {"when": {size: focus for size in SIZES}}), "in the node's style": ("glow", {"style": focus}, None)}
    for shapes in (False, True):
        kind = "light" if shapes else "node glow"
        box = {"type": "box", "width": 80, "height": 180, "at": [50, 50]}
        same, _ = draw(scratch, page([{**box, "class": "glow"}], classes={"glow": {**light, **focus}}, shapes=shapes), f"place-{kind[0]}-same")
        centre, _ = draw(scratch, page([{**box, "class": "glow"}], classes={"glow": light}, shapes=shapes), f"place-{kind[0]}-centre")
        if same is None or centre is None or same == centre:
            fail(f"place: a {kind}'s focus in its own class does not move it")
            continue
        for name, (names, more, low) in forms.items():
            got, _ = draw(scratch, page([{**box, "class": names, **more}], classes={"glow": light, **({"low": low} if low else {})}, shapes=shapes), f"place-{kind[0]}-{name[3:9]}")
            if got is None:
                continue
            if got != same:
                fail(f"place: a {kind}'s focus {name} draws {differing_pixels(got, same)} px unlike the focus in the light's class")
            else:
                print(f"ok    place: a {kind}'s focus {name} places it")


def shadow(scratch):
    child = {"type": "box", "class": "glow", "width": 60, "height": 160, "at": [50, 50]}
    lit, cast = glow_class(100, 80, 70), {"shadow-blur": 12, "shadow-color": "accent", "shadow-opacity": 80}
    plain, _ = draw(scratch, page([child], classes={"glow": lit}, shapes=True), "shadow-none")
    for name, more in (("a shadow", cast), ("a shadow and a corner", {**cast, "border-radius": 30})):
        got, _ = draw(scratch, page([child], classes={"glow": {**lit, **more}}, shapes=True), f"shadow-{len(more)}")
        if plain is None or got is None:
            continue
        if got != plain:
            fail(f"shadow: a light with {name} draws {differing_pixels(got, plain)} px unlike the light alone")
        else:
            print(f"ok    shadow: a light with {name} draws as the light alone")


def cache(scratch):
    ramp = {"background-color": "bg", "gradient-to": "surface-1"}
    for kind, child, lit, shapes in (("glow", {"type": "box", "class": "glow", "width": 151, "height": 97, "at": [40, 55]}, glow_class(100), False),
                                   ("group of lights", {"type": "box", "class": "glow", "width": 60, "height": 160, "at": [40, 50]}, glow_class(100, 80, 70), True)):
        for name, ground in (("plain", None), ("ramp", ramp)):
            direct, _ = draw(scratch, page([child], ground, {"glow": lit}, shapes), f"direct-{kind[0]}-{name}")
            copied, log = draw(scratch, page([child], ground, {"glow": lit}, shapes, cached=True), f"cached-{kind[0]}-{name}")
            if direct is None or copied is None:
                continue
            bad = len(FAILS)
            if direct != copied:
                fail(f"a cached {kind} on a {name} ground draws {differing_pixels(direct, copied)} px unlike itself uncached")
            if name == "ramp" and "neither opaque nor over one plain colour" not in log:
                fail(f"a cached {kind} on a ramp is not named as drawn directly")
            if len(FAILS) == bad:
                print(f"ok    cache: a cached {kind} on a {name} ground draws as uncached")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep", type=Path)
    args = parser.parse_args()
    if not HARNESS.exists():
        sys.exit(f"{HARNESS} is not built: python3 lumilang/render_harness/build.py")
    scratch = args.keep or Path(tempfile.mkdtemp(prefix="glow-"))
    scratch.mkdir(parents=True, exist_ok=True)
    cover(scratch)
    for shapes in (False, True):
        frame(scratch, "colour", [], shapes)
        frame(scratch, "mono", ["--theme-display", "mono"], shapes)
    patched(scratch)
    run(scratch)
    move(scratch)
    place(scratch)
    shadow(scratch)
    cache(scratch)
    if FAILS:
        sys.exit(f"test_glow_soft: {len(FAILS)} failure(s)")
    print("test_glow_soft: ok")


if __name__ == "__main__":
    main()
