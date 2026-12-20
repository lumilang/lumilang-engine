#!/usr/bin/env python3
# @req UI-60
# @req UI-63
# @req UI-174
# @req UI-168
"""An `image` node draws built-in and inline pictures, and a placeholder for the rest.

    python3 lumilang/test_image.py [--keep DIR]

SAME: render_harness and the host renderer (host_render.c, the docs' wasm
renderer's source) draw each format to one frame. PIXELS: each format's two
halves are the colours its bytes say, against boxes filled with those colours;
an A8 mask takes `tint` in two themes. MDI: an `mdi:` built-in draws its
generated mask's opaque pixels in its tint. PLACEHOLDER: an absent, pending or
refused picture draws the frame of a placeholder of its declared size, a
valid one does not, and a bound picture arriving moves no sibling. FIT: a
chart, a picture in thirds with a colour of its own in each corner and in the
centre, shows each of those cells where its `fit` puts it and at the scale it
gives, in a box of fixed size, one filled, one in percent, one that states
`hug` and one that states no size. RADIUS: a one-colour picture at its own size is cut as a box of that
`border-radius` is. FETCHED: a link's picture put through an image slot (PLG-95) draws as the same picture inline does. Needs `python3 lumilang/render_harness/build.py`; builds the
host renderer itself.
"""
import argparse
import base64
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host" / "render"))   # the engine's, also through the link
from render_test_util import differing_pixels, png_rgb as png_rgb_of, render_binary  # noqa: E402
sys.path[:0] = [str(ROOT / "plugin" / "host"), str(ROOT / "panel" / "main" / "images")]
import harness  # noqa: E402
import mdigen  # noqa: E402

HARNESS = HERE / "render_harness" / "build" / "render_harness"
W, H = 320, 240
CX, CY = W // 2, H // 2
LEFT, RIGHT = (CX - 4, CY), (CX + 4, CY)   # the halves of a 16 x 16 picture centred on the panel
CF = {"RGB565": 0x12, "RGB565A8": 0x14, "A8": 0x0E, "I1": 0x07, "I2": 0x08, "I4": 0x09}
RED, BLUE = (0xFF, 0x00, 0x00), (0x00, 0x00, 0xFF)
GREEN, YELLOW, WHITE, MAGENTA = (0x00, 0xFF, 0x00), (0xFF, 0xFF, 0x00), (0xFF, 0xFF, 0xFF), (0xFF, 0x00, 0xFF)
CHART = {"top left": (RED, 0, 0), "top right": (GREEN, 2, 0), "bottom left": (BLUE, 0, 2),
         "bottom right": (YELLOW, 2, 2), "centre": (WHITE, 1, 1)}
FITS = (None, "contain", "cover", "fill", "none", "stretch")   # `stretch` is LVGL's word and no fit: contained
BOX = (60, 40)
SMALL, LARGE, TALL = (12, 12), (96, 48), (30, 60)
WIDE, HIGH = (264, 24), (24, 264)   # past 256 px one step of scale moves an edge
# The columns and rows a scaled chart's cells show in, as render_harness draws them: scaled up, a cell ends short.
HELD = {
    ("contain", SMALL): (((10, 20), (24, 33), (37, 46)), ((0, 10), (14, 23), (27, 36))),
    ("contain", LARGE): (((0, 19), (20, 39), (40, 59)), ((5, 14), (15, 24), (25, 34))),
    ("contain", TALL): (((20, 26), (27, 32), (34, 39)), ((0, 12), (14, 25), (27, 39))),
    ("contain", WIDE): (((0, 43), (44, 87), (88, 131)), ((14, 17), (18, 21), (22, 25))),
    ("contain", HIGH): (((14, 17), (18, 21), (22, 25)), ((0, 43), (44, 87), (88, 131))),
    ("cover", SMALL): (((0, 15), (20, 35), (40, 55)), ((0, 5), (10, 25), (30, 39))),
    ("cover", LARGE): (((0, 16), (18, 43), (45, 59)), ((0, 12), (14, 25), (27, 39))),
    ("cover", TALL): ((None, (20, 38), None), (None, (0, 38), None)),
    ("fill", SMALL): (((0, 15), (20, 35), (40, 55)), ((0, 10), (14, 23), (27, 36))),
    ("fill", LARGE): (((0, 19), (20, 39), (40, 59)), ((0, 12), (14, 25), (27, 39))),
    ("fill", TALL): (((0, 18), (20, 38), (40, 58)), ((0, 12), (14, 25), (27, 39))),
}
VECTOR_ICONS = {   # `lumilang-icons shape <name>` (lumilang-tools packages/lumilang-icons, 7.4.47+1), each also a built-in `mdi:` bitmap
    "home": (
        "M10 20L10 14 14 14 14 20 19 20 19 12 22 12 12 3 2 12 5 12 5 20 10 20Z"),
    "cog": (
        "M12 15.5C10.067 15.5 8.5 13.933 8.5 12 8.5 10.067 10.067 8.5 12 8.5 13.933 8.5 15.5 10.067 15.5 12 15.5 13.933 "
        "13.933 15.5 12 15.5M19.43 12.97C19.47 12.65 19.5 12.33 19.5 12 19.5 11.67 19.47 11.34 19.43 11L21.54 "
        "9.37C21.73 9.22 21.78 8.95 21.66 8.73L19.66 5.27C19.54 5.05 19.27 4.96 19.05 5.05L16.56 6.05C16.04 5.66 15.5 "
        "5.32 14.87 5.07L14.5 2.42C14.46 2.18 14.25 2 14 2L10 2C9.75 2 9.54 2.18 9.5 2.42L9.13 5.07C8.5 5.32 7.96 5.66 "
        "7.44 6.05L4.95 5.05C4.73 4.96 4.46 5.05 4.34 5.27L2.34 8.73C2.21 8.95 2.27 9.22 2.46 9.37L4.57 11C4.53 11.34 "
        "4.5 11.67 4.5 12 4.5 12.33 4.53 12.65 4.57 12.97L2.46 14.63C2.27 14.78 2.21 15.05 2.34 15.27L4.34 18.73C4.46 "
        "18.95 4.73 19.03 4.95 18.95L7.44 17.94C7.96 18.34 8.5 18.68 9.13 18.93L9.5 21.58C9.54 21.82 9.75 22 10 22L14 "
        "22C14.25 22 14.46 21.82 14.5 21.58L14.87 18.93C15.5 18.67 16.04 18.34 16.56 17.94L19.05 18.95C19.27 19.03 "
        "19.54 18.95 19.66 18.73L21.66 15.27C21.78 15.05 21.73 14.78 21.54 14.63L19.43 12.97Z"),
    "fan": (
        "M12 11C11.448 11 11 11.448 11 12 11 12.552 11.448 13 12 13 12.552 13 13 12.552 13 12 13 11.448 12.552 11 12 "
        "11M12.5 2C17 2 17.11 5.57 14.75 6.75 13.76 7.24 13.32 8.29 13.13 9.22 13.61 9.42 14.03 9.73 14.35 10.13 18.05 "
        "8.13 22.03 8.92 22.03 12.5 22.03 17 18.46 17.1 17.28 14.73 16.78 13.74 15.72 13.3 14.79 13.11 14.59 13.59 "
        "14.28 14 13.88 14.34 15.87 18.03 15.08 22 11.5 22 7 22 6.91 18.42 9.27 17.24 10.25 16.75 10.69 15.71 10.89 "
        "14.79 10.4 14.59 9.97 14.27 9.65 13.87 5.96 15.85 2 15.07 2 11.5 2 7 5.56 6.89 6.74 9.26 7.24 10.25 8.29 10.68 "
        "9.22 10.87 9.41 10.39 9.73 9.97 10.14 9.65 8.15 5.96 8.94 2 12.5 2Z"),
    "thermometer": (
        "M15 13L15 5C15 3.343 13.657 2 12 2 10.343 2 9 3.343 9 5L9 13C7.278 14.291 6.576 16.539 7.257 18.581 7.937 "
        "20.623 9.848 22 12 22 14.152 22 16.063 20.623 16.743 18.581 17.424 16.539 16.722 14.291 15 13M12 4C12.552 4 13 "
        "4.448 13 5L13 8 11 8 11 5C11 4.448 11.448 4 12 4Z"),
}
VECTOR_WORST, VECTOR_MEAN = 128, 4   # of 255: any one pixel, and the mean over the 24 x 24
FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def lvimg(cf, w, h, stride, body, flags=0):
    """LVGL's binary image: the 12-byte header, then `body`, as base64."""
    head = struct.pack("<BBHHHHH", 0x19, CF.get(cf, cf) if isinstance(cf, str) else cf, flags, w, h, stride, 0)
    return base64.b64encode(head + body).decode()


def rgb565(c):
    r, g, b = c
    return struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)


def argb(c):
    return bytes((c[2], c[1], c[0], 0xFF))


def halves(cf):
    """A 16 x 16 picture whose left half is RED, or clear for a mask, and right half BLUE."""
    if cf in ("RGB565", "RGB565A8"):
        px = b"".join((rgb565(RED) * 8 + rgb565(BLUE) * 8) for _ in range(16))
        alpha = bytes([0] * 8 + [255] * 8) * 16 if cf == "RGB565A8" else b""
        return lvimg(cf, 16, 16, 32, px + alpha)
    if cf == "A8":
        return lvimg(cf, 16, 16, 16, bytes([0] * 8 + [255] * 8) * 16)
    bpp = {"I1": 1, "I2": 2, "I4": 4}[cf]
    palette = argb(RED) + argb(BLUE) + b"\0\0\0\0" * ((1 << bpp) - 2)
    per = 8 // bpp
    rows = []
    for _ in range(16):
        idx = [0] * 8 + [1] * 8
        rows.append(bytes(sum(v << (8 - bpp * (k + 1)) for k, v in enumerate(idx[i:i + per]))
                          for i in range(0, 16, per)))
    return lvimg(cf, 16, 16, 16 * bpp // 8, palette + b"".join(rows))


def centred(node):
    return {"lumilang": 1, "id": "image",
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [dict(node, at=[50, 50])]}}


def image(node):
    return dict({"type": "image", "alt": "Art"}, **node)


def doc(node):
    return centred(image(node))


def box(colour, width=16, height=16, radius=None):
    style = dict({"background-color": colour}, **({"border-radius": radius} if radius else {}))
    return centred({"type": "box", "style": style, "width": width, "height": height})


def chart(width, height):
    """A picture in thirds each way, coloured as CHART says in its corners and its centre, MAGENTA between."""
    cells = {(column, row): colour for colour, column, row in CHART.values()}
    bands = [b"".join(rgb565(cells.get((column, row), MAGENTA)) * (width // 3) for column in range(3))
             for row in range(3)]
    return {"data": lvimg("RGB565", width, height, 2 * width, b"".join(band * (height // 3) for band in bands))}


def boxed(kind, node, size):
    """The image `node` in a box of `size`: fixed, a holder filled, a share of a holder, `hug` stated, or no size."""
    width, height = size
    holder = {"type": "box", "width": width, "height": height}
    if kind == "fixed":
        return centred(dict(node, width=width, height=height))
    if kind == "filled":
        return centred(dict(holder, children=[dict(node, width="fill", height="fill")]))
    if kind == "percent":
        return centred(dict(holder, width=2 * width, height=5 * height // 4,
                            children=[dict(node, width="50%", height="80%", at=[50, 50])]))
    return centred(dict(node, width="hug", height="hug") if kind == "hug" else node)


class Renderers:
    def __init__(self, tmp):
        self.tmp, self.n, self.host = Path(tmp), 0, render_binary(ROOT, "clock-faces", f"{W}x{H}")

    def _doc(self, d):
        self.n += 1
        p = self.tmp / f"doc{self.n}.json"
        p.write_text(json.dumps(d))
        return p

    def harness(self, d, *argv):
        p, out = self._doc(d), self.tmp / f"h{self.n}.png"
        r = subprocess.run([str(HARNESS), "--doc", str(p), "--size", f"{W}x{H}", "--out", str(out), *argv],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit(f"render_harness: {r.returncode}\n{r.stderr}")
        return png_rgb_of(out, W, H)

    def hosted(self, d, *args, theme=None):
        """The host renderer's frame and its @@ lines by tag, the last of each."""
        p, prefix = self._doc(d), self.tmp / f"r{self.n}"
        env = dict(os.environ, **({"LUMILANG_THEME": theme} if theme else {}))
        r = subprocess.run([str(self.host), "--size", f"{W}x{H}", "--doc", str(p), "--raw", str(prefix), *args],
                           capture_output=True, text=True, env=env)
        if r.returncode:
            sys.exit(f"render: {r.returncode}\n{r.stdout}\n{r.stderr}")
        tags = {}
        for line in r.stdout.splitlines():
            if line.startswith("@@") and " {" in line:
                tag, body = line[2:].split(" ", 1)
                tags.setdefault(tag, []).append(json.loads(body))
        return Path(f"{prefix}-{W}x{H}.rgb").read_bytes(), tags


def px(frame, at):
    o = (at[1] * W + at[0]) * 3
    return tuple(frame[o:o + 3])


def extent(frame, colour, window):
    """The box (x0, y0, x1, y1), all inclusive, of `colour`'s pixels inside `window`; None where it has none."""
    left, top, right, bottom = window
    ink, columns, rows = bytes(colour), [], []
    for y in range(top, bottom + 1):
        row, at = frame[(y * W + left) * 3:(y * W + right + 1) * 3], -1
        while (at := row.find(ink, at + 1)) >= 0:
            if at % 3 == 0:   # on a pixel, not across two
                columns.append(at // 3)
                rows.append(y)
    return (left + min(columns), rows[0], left + max(columns), rows[-1]) if rows else None


def thirds(length, room):
    """The spans a chart's three cells show in along one side, at its own size, centred in `room` and cut at its ends."""
    start = room // 2 - length // 2
    shown = [(max(start + third * length // 3, 0), min(start + (third + 1) * length // 3, room) - 1)
             for third in range(3)]
    return tuple(span if span[0] <= span[1] else None for span in shown)


def landing(fit, picture, size):
    """Each CHART cell's box from the corner of a box of `size`, None for one cut away: computed at the picture's
    own size, HELD at a scale; no fit stated and a word that is no fit are contained."""
    if fit == "none" or picture == size:
        columns, rows = thirds(picture[0], size[0]), thirds(picture[1], size[1])
    else:
        columns, rows = HELD[fit if fit in ("cover", "fill") else "contain", picture]
    return {place: columns[column] and rows[row] and (columns[column][0], rows[row][0], columns[column][1], rows[row][1])
            for place, (_, column, row) in CHART.items()}


def same_frame(r, d, what):
    """The host renderer's frame of a picture that is there, and render_harness's the same."""
    frame, tags = r.hosted(d, "--no-tree")
    if frame != r.harness(d):
        fail(f"{what}: render_harness and the host renderer draw different frames")
    if tags["LUMILANG"][-1].get("image_placeholders") != 0:
        fail(f"{what}: reported as a placeholder: {tags['LUMILANG'][-1]}")
    return frame


def check_formats(r):
    taken = re.findall(r"\{ LV_COLOR_FORMAT_(\w+), \d+ \}", (HERE / "engine" / "lumilang_image_bin.inc").read_text())
    if not taken or sorted(taken) != sorted(CF):   # each format the engine takes is drawn here, under the host's LVGL guard trap
        fail(f"lumilang_image_bin.inc's IMAGE_CF takes {taken}, CF draws {sorted(CF)}")
    bg = px(r.harness(box("bg")), (5, 5))
    red, blue = px(r.harness(box("#ff0000")), (CX, CY)), px(r.harness(box("#0000ff")), (CX, CY))
    for cf in CF:
        node = {"src": {"data": halves(cf)}}
        if cf == "A8":
            node["tint"] = "accent"
        frame = same_frame(r, doc(node), cf)
        want = (bg, px(r.harness(box("accent")), (CX, CY))) if cf == "A8" else \
               (bg if cf == "RGB565A8" else red, blue)
        got = (px(frame, LEFT), px(frame, RIGHT))
        if got != want:
            fail(f"{cf}: halves are {got}, want {want}")
    frame = same_frame(r, doc({"src": "play", "tint": "ok"}), "built-in play")
    if px(frame, (CX, CY)) != px(r.harness(box("ok")), (CX, CY)):
        fail("built-in play: its middle is not the `ok` tint")


def check_mdi(r, name="robot-vacuum"):
    """Every opaque pixel of the generated mask lands in the tint, where the picture sits."""
    mask = mdigen.read_icons((harness.mdi_dir() / mdigen.OUT).read_text())[1][name]
    frame = same_frame(r, doc({"src": f"mdi:{name}", "tint": "ok"}), f"mdi:{name}")
    ok, n, x0 = px(r.harness(box("ok")), (CX, CY)), mdigen.PX, CX - mdigen.PX // 2
    solid = [(x0 + i % n, CY - n // 2 + i // n) for i, a in enumerate(mask) if a == 255]
    wrong = [at for at in solid if px(frame, at) != ok]
    if not solid or wrong:
        fail(f"mdi:{name}: {len(wrong)} of {len(solid)} opaque pixels are not the `ok` tint")


def vector_gaps(r, d, mask):
    """(largest, mean) of |coverage of `d` drawn as a 24 px path - `mask`|, 0..255 a pixel, the path in the `ok` tint over `bg`."""
    node = {"type": "shapes", "width": 24, "height": 24, "children": [
        {"type": "path", "class": "ink", "width": 24, "height": 24, "at": [50, 50], "view": [0, 0, 24, 24], "d": d}]}
    document = dict(centred(node), classes={"ink": {"fill-color": "ok"}})
    frame = r.harness(document)
    bg, ok = px(r.harness(box("bg")), (5, 5)), px(r.harness(box("ok")), (CX, CY))
    channel = max(range(3), key=lambda c: abs(ok[c] - bg[c]))
    x0, y0 = CX - mdigen.PX // 2, CY - mdigen.PX // 2
    gaps = [abs(min(255, max(0, 255 * (px(frame, (x0 + i % mdigen.PX, y0 + i // mdigen.PX))[channel] - bg[channel]) // (ok[channel] - bg[channel]))) - a)
            for i, a in enumerate(mask)]
    return max(gaps), sum(gaps) / len(gaps)


def check_vector_icons(r):
    """@req UI-168: an icon a document ships as a path draws as the built-in bitmap of the same outline does, within VECTOR_WORST of
    255 in any pixel and VECTOR_MEAN on average; a different icon's path is told apart."""
    masks = mdigen.read_icons((harness.mdi_dir() / mdigen.OUT).read_text())[1]
    for name, d in VECTOR_ICONS.items():
        worst, mean = vector_gaps(r, d, masks[name])
        if worst > VECTOR_WORST or mean > VECTOR_MEAN:
            fail(f"path {name}: {worst} of 255 in one pixel and {mean:.2f} on average against the bitmap, over {VECTOR_WORST} and {VECTOR_MEAN}")
    worst, mean = vector_gaps(r, VECTOR_ICONS["cog"], masks["home"])
    if worst <= VECTOR_WORST and mean <= VECTOR_MEAN:
        fail("the check passes a cog's path against the home bitmap")


def check_icons_pooled(_):
    """Both MDI headers give back every icon, byte for byte, from a pool smaller than the icons (UI-177)."""
    with tempfile.TemporaryDirectory() as work:
        try:
            mdigen.check(harness.LVGL_DEP.require() / "src" / "libs" / "tiny_ttf", work)
        except mdigen.fetchdep.FetchError as error:
            fail(str(error))


def check_tint_follows_theme(r):
    d, seen = doc({"src": {"data": halves("A8")}, "tint": "accent"}), set()
    for theme in ("hearth-dark", "hearth-light"):
        frame, _ = r.hosted(d, "--no-tree", theme=theme)
        want = px(r.hosted(box("accent"), "--no-tree", theme=theme)[0], (CX, CY))
        if px(frame, RIGHT) != want:
            fail(f"{theme}: the A8 mask is {px(frame, RIGHT)}, the theme's accent {want}")
        seen.add(px(frame, RIGHT))
    if len(seen) != 2:
        fail("the tint drew one colour in two themes")


def refusals():
    """Inline data the panel refuses, each 40 x 30 as the placeholder is."""
    ok = halves("RGB565")
    wide = lvimg("RGB565", 2 * W + 1, 1, 2 * (2 * W + 1), b"\0\0" * (2 * W + 1))
    return {
        "short": ok[:-4],
        "stray character": "!" + ok[1:],
        "wider than twice the panel": wide,
        "a format the manifest lacks (ARGB8888)": lvimg(0x10, 16, 16, 64, b"\0" * 1024),
        "compressed": lvimg("RGB565", 16, 16, 32, b"\0" * 512, flags=0x08),
        "stride short of its width": lvimg("RGB565", 16, 16, 30, b"\0" * 480),
    }


def check_placeholders(r):
    size = {"width": 40, "height": 30}
    pending = doc(dict(size, src="sha256:" + "0" * 64))
    held, tags = r.hosted(pending, "--no-tree")
    if tags["LUMILANG"][-1].get("image_placeholders") != 1:
        fail(f"pending: the report does not list it: {tags['LUMILANG'][-1]}")
    surface = px(r.harness(box("surface-2", 40, 30)), (CX, CY))
    if px(held, (CX - 18, CY - 13)) != surface or px(held, (CX - 22, CY)) != px(held, (5, 5)):
        fail("pending: the placeholder is not a surface-2 box of its declared 40 x 30")
    for why, data in dict(refusals(), **{"not built in": None, "an mdi: name not carried": None}).items():
        node = dict(size, src={"data": data} if data else "rain" if why == "not built in" else "mdi:rain")
        if r.hosted(doc(node), "--no-tree")[0] != held:
            fail(f"{why}: not drawn as the placeholder")
    if r.hosted(doc(dict(size, src={"data": halves("RGB565")})), "--no-tree")[0] == held:
        fail("control: a valid picture draws the placeholder too, so the check above proves nothing")


def check_arrival(r):
    label = {"type": "label", "id": "after", "text": "after"}
    d = {"lumilang": 1, "id": "arrival", "root": {"type": "row", "children": [
        {"type": "image", "id": "art", "alt": "Art", "src": {"$": "art"}}, label]}}
    art = json.dumps({"art": {"data": halves("RGB565")}})
    _, before = r.hosted(d, "--state", "{}")
    _, after = r.hosted(d, "--state", "{}", "--again", "--again-state", art)
    if after["AGAIN"][-1].get("rebuilt") is not False:
        fail(f"arrival rebuilt the screen: {after['AGAIN'][-1]}")
    where = [[(w["name"], w["x"], w["y"], w["w"], w["h"]) for w in t["W"] if w.get("name") in ("art", "after")]
             for t in (before, after)]
    if len(where[0]) != 2 or where[0] != where[1]:
        fail(f"arrival moved a box: {where[0]} then {where[1]}")
    if [w["text"] for w in after["W"] if w.get("name") == "art"] != [""]:
        fail("the picture did not arrive: the placeholder still names `alt`")


def spans(found):
    return "x {}..{} y {}..{}".format(found[0], found[2], found[1], found[3]) if found else "nowhere"


def check_fit(renderers):
    """Every fit lands the chart as landing() says in every kind of box; what `cover` draws past its box is not read."""
    shapes = ((SMALL, "fixed", BOX), (LARGE, "fixed", BOX), (TALL, "fixed", BOX), (TALL, "filled", BOX),
              (TALL, "percent", BOX), (TALL, "hug", TALL), (TALL, "sizeless", TALL))
    cases = [(fit, *shape) for fit in FITS for shape in shapes]
    cases += [("contain", WIDE, "fixed", (132, 40)), ("contain", HIGH, "fixed", (40, 132))]
    for fit, picture, kind, size in cases:
        width, height = size
        node = image({"src": chart(*picture), **({"fit": fit} if fit else {})})
        frame = renderers.harness(boxed(kind, node, size))
        left, top = CX - width // 2, CY - height // 2
        window = (left, top, left + width - 1, top + height - 1) if fit == "cover" else (0, 0, W - 1, H - 1)
        wrong = []
        for place, want in landing(fit, picture, size).items():
            got = extent(frame, CHART[place][0], window)
            got = got and (got[0] - left, got[1] - top, got[2] - left, got[3] - top)
            if got != want:
                wrong.append(f"{place} at {spans(got)}, want {spans(want)}")
        if wrong:
            fail(f"fit {fit or 'not stated'}, a {picture[0]} x {picture[1]} picture in a {kind} box of "
                 f"{width} x {height}: its cells show {'; '.join(wrong)}")


def check_fit_patched(r):
    """A `cover` picture a patch moves or shrinks repaints what it drew past its box, in the board's bands, as a fresh build draws it."""
    picture = {"data": lvimg("RGB565", 64, 8, 128, rgb565(RED) * 512)}
    node = image({"src": picture, "fit": "cover", "width": "{side}", "height": "{side}", "at": {"x": "{px}", "y": 50}})
    d = {"lumilang": 1, "id": "image", "root": {"type": "box", "width": "fill", "height": "fill", "children": [node]}}
    for what, steps in (("moved", [{"px": 30, "side": 24}, {"px": 70, "side": 24}]),
                        ("shrunk", [{"px": 50, "side": 48}, {"px": 50, "side": 24}])):
        patched = r.harness(d, "--partial", "--step-ms", "100", "--state", str(r._doc(steps)))
        if patched != r.harness(d, "--partial", "--state", str(r._doc(steps[-1]))):
            fail(f"fit: a cover picture {what} by a patch leaves pixels a fresh build does not draw")


def check_fetched(renderers):
    """A picture fetched into an image slot (PLG-95; render_harness --assets puts the file through it) draws the pixels the same picture inline does, in each format; with no file it draws a placeholder."""
    assets = renderers.tmp / "assets"
    assets.mkdir(exist_ok=True)
    size = {"width": 16, "height": 16}   # a link of no stated size is laid out before its frame arrives
    for name in CF:
        data = halves(name)
        (assets / f"{name}.bin").write_bytes(base64.b64decode(data))
        link = doc({"src": f"https://example.invalid/art/{name}.bin", **size})
        inline = renderers.harness(doc({"src": {"data": data}, **size}))
        if renderers.harness(link, "--assets", str(assets)) != inline:
            fail(f"fetched {name}: the picture a slot received is not the one the same data draws inline")
        if renderers.harness(link) == inline:
            fail(f"control: a link with no file draws {name}'s picture")


def check_radius(renderers):
    """A radius of none, 0, 1, a mid value and one past half the side each cut the picture as a box's is cut."""
    side, frames = 16, set()
    plain = {"data": lvimg("RGB565", side, side, 2 * side, rgb565(RED) * side * side)}
    # No scaled picture here: on the host a radius cuts no corner of one (issue 4091).
    for radius in (None, 0, 1, 5, 40):
        picture = renderers.harness(doc({"src": plain, **({} if radius is None else {"radius": radius})}))
        rounded = renderers.harness(box("#ff0000", radius=radius))
        apart = sorted(differing_pixels(picture, rounded, W, H)) if picture != rounded else []
        if apart:
            fail(f"radius {radius}: {len(apart)} pixels are not those of a box rounded by {radius or 0}, the first "
                 f"at {apart[0]}: the picture's {px(picture, apart[0])}, the box's {px(rounded, apart[0])}")
        frames.add(picture)
    if len(frames) != 4:
        fail(f"control: radii 0, 1, 5 and 40 cut {len(frames)} different frames, want 4")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--keep", metavar="DIR", help="write the documents and frames here and keep them")
    a = ap.parse_args()
    if not HARNESS.exists():
        sys.exit(f"{HARNESS} is missing: python3 lumilang/render_harness/build.py")
    with tempfile.TemporaryDirectory() as tmp:
        if a.keep:
            Path(a.keep).mkdir(parents=True, exist_ok=True)
        r = Renderers(a.keep or tmp)
        for check in (check_formats, check_mdi, check_vector_icons, check_icons_pooled, check_tint_follows_theme, check_placeholders, check_arrival,
                      check_fit, check_fit_patched, check_radius, check_fetched):
            check(r)
    print(f"{'FAILED' if FAILS else 'all passed'} ({r.n} renders)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
