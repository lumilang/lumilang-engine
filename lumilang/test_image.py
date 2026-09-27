#!/usr/bin/env python3
# @req UI-60
# @req UI-63
"""An `image` node draws built-in and inline pictures, and a placeholder for the rest.

    python3 lumilang/test_image.py [--keep DIR]

SAME: render_harness and the host renderer (host_render.c, the docs' wasm
renderer's source) draw each format to one frame. PIXELS: each format's two
halves are the colours its bytes say, against boxes filled with those colours;
an A8 mask takes `tint` in two themes. MDI: an `mdi:` built-in draws its
generated mask's opaque pixels in its tint. PLACEHOLDER: an absent, pending or
refused picture draws the frame of a placeholder of its declared size, a
valid one does not, and a bound picture arriving moves no sibling. Needs
`python3 lumilang/render_harness/build.py`; builds the host renderer itself.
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
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT / "plugin" / "host" / "render"))
from render_test_util import render_binary  # noqa: E402
sys.path[:0] = [str(ROOT / "plugin" / "host"), str(ROOT / "panel" / "main" / "images")]
import harness  # noqa: E402
import mdigen  # noqa: E402

HARNESS = HERE / "render_harness" / "build" / "render_harness"
W, H = 320, 240
CX, CY = W // 2, H // 2
LEFT, RIGHT = (CX - 4, CY), (CX + 4, CY)   # the halves of a 16 x 16 picture centred on the panel
CF = {"RGB565": 0x12, "RGB565A8": 0x14, "A8": 0x0E, "I1": 0x07, "I2": 0x08, "I4": 0x09}
RED, BLUE = (0xFF, 0x00, 0x00), (0x00, 0x00, 0xFF)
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
    rows = []
    if cf in ("RGB565", "RGB565A8"):
        px = b"".join((rgb565(RED) * 8 + rgb565(BLUE) * 8) for _ in range(16))
        alpha = bytes([0] * 8 + [255] * 8) * 16 if cf == "RGB565A8" else b""
        return lvimg(cf, 16, 16, 32, px + alpha)
    if cf == "A8":
        return lvimg(cf, 16, 16, 16, bytes([0] * 8 + [255] * 8) * 16)
    bpp = {"I1": 1, "I2": 2, "I4": 4}[cf]
    palette = argb(RED) + argb(BLUE) + b"\0\0\0\0" * ((1 << bpp) - 2)
    per = 8 // bpp
    for _ in range(16):
        idx = [0] * 8 + [1] * 8
        rows.append(bytes(sum(v << (8 - bpp * (k + 1)) for k, v in enumerate(idx[i:i + per]))
                          for i in range(0, 16, per)))
    return lvimg(cf, 16, 16, 16 * bpp // 8, palette + b"".join(rows))


def centred(node):
    return {"lumilang": 1, "id": "image",
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [dict(node, at=[50, 50])]}}


def doc(node):
    return centred(dict({"type": "image", "alt": "Art"}, **node))


def box(colour, w=16, h=16):
    return centred({"type": "box", "style": {"background_color": colour}, "width": w, "height": h})


def png_rgb(path):
    """The RGB888 rows of png_write.c's own PNG: 8-bit RGB, filter 0 on every row."""
    data, idat, pos = path.read_bytes(), b"", 8
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        if kind == b"IDAT":
            idat += data[pos + 8:pos + 8 + n]
        pos += 12 + n
    raw, row = zlib.decompress(idat), W * 3 + 1
    assert all(raw[y * row] == 0 for y in range(H)), "png_write.c changed its filter"
    return b"".join(raw[y * row + 1:(y + 1) * row] for y in range(H))


class Renderers:
    def __init__(self, tmp):
        self.tmp, self.n, self.host = Path(tmp), 0, render_binary(ROOT, "clock-faces", f"{W}x{H}")

    def _doc(self, d):
        self.n += 1
        p = self.tmp / f"doc{self.n}.json"
        p.write_text(json.dumps(d))
        return p

    def harness(self, d):
        p, out = self._doc(d), self.tmp / f"h{self.n}.png"
        r = subprocess.run([str(HARNESS), "--doc", str(p), "--size", f"{W}x{H}", "--out", str(out)],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit(f"render_harness: {r.returncode}\n{r.stderr}")
        return png_rgb(out)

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


def same_frame(r, d, what):
    """The host renderer's frame of a picture that is there, and render_harness's the same."""
    frame, tags = r.hosted(d, "--no-tree")
    if frame != r.harness(d):
        fail(f"{what}: render_harness and the host renderer draw different frames")
    if tags["LUMILANG"][-1].get("image_placeholders") != 0:
        fail(f"{what}: reported as a placeholder: {tags['LUMILANG'][-1]}")
    return frame


def check_formats(r):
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
    head = (harness.mdi_dir() / mdigen.OUT).read_text()
    body = re.search(r"\{ /\* %s \*/\n(.*?)\n\};" % re.escape(name), head, re.S)[1]
    mask = bytes(int(b, 16) for b in re.findall(r"0x([0-9a-f]{2})", body))
    frame = same_frame(r, doc({"src": f"mdi:{name}", "tint": "ok"}), f"mdi:{name}")
    ok, n, x0 = px(r.harness(box("ok")), (CX, CY)), mdigen.PX, CX - mdigen.PX // 2
    solid = [(x0 + i % n, CY - n // 2 + i // n) for i, a in enumerate(mask) if a == 255]
    wrong = [at for at in solid if px(frame, at) != ok]
    if not solid or wrong:
        fail(f"mdi:{name}: {len(wrong)} of {len(solid)} opaque pixels are not the `ok` tint")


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
    surface = px(r.harness(box("surface_2", 40, 30)), (CX, CY))
    if px(held, (CX - 18, CY - 13)) != surface or px(held, (CX - 22, CY)) != px(held, (5, 5)):
        fail("pending: the placeholder is not a surface_2 box of its declared 40 x 30")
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
        for check in (check_formats, check_mdi, check_tint_follows_theme, check_placeholders, check_arrival):
            check(r)
    print(f"{'FAILED' if FAILS else 'all passed'} ({r.n} renders)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
