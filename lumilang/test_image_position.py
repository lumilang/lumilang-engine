#!/usr/bin/env python3
# @req UI-60
"""An image's `object-position` keeps the part of the picture it names, and a value or a drag moves it under its box.

    python3 lumilang/test_image_position.py [--keep DIR]

CROP: a picture larger than its box, at its own size, draws the pixels of the piece of it the position names, and none
outside the box. DEFAULT: no key, `50% 50%`, `center` and a text that is no position draw one frame, under every fit.
COVER and CONTAIN: the ends land on the box's edges. BOUND: a value string draws what the literal does, and a patch
moves it to what a fresh build draws. DRAG: a drag over the picture pans it to what the literal draws.
Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import base64
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402
sys.path.insert(0, str(HERE.parent / "tools"))
from lumilangvalues import read  # noqa: E402

BIN = HERE / "render_harness" / "build" / "render_harness"
W, H = 320, 240
RUNS = [0]
FAILS = []


def check(ok, msg):
    if not ok:
        FAILS.append(msg)
        print(f"FAIL  {msg}")


def pixel(x, y):
    """A colour of its own for every 4 x 4 cell, never black."""
    return (x // 4 * 8 + 8, y // 4 * 8 + 8, 200)


def picture(width, height, left=0, top=0):
    body = b"".join(struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)
                    for y in range(top, top + height) for r, g, b in (pixel(x, y) for x in range(left, left + width)))
    head = struct.pack("<BBHHHHH", 0x19, 0x12, 0, width, height, 2 * width, 0)
    return {"data": base64.b64encode(head + body).decode()}


def image(src, width, height, fit="none", position=None, **more):
    node = {"type": "image", "id": "p", "alt": "p", "src": src, "width": width, "height": height, "fit": fit, **more}
    if position is not None:
        node.update({"object-position": position})
    return node


def centred(node):
    return {"lumilang": 1, "id": "position",
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [dict(node, at=[50, 50])]}}


def render(tmp, node, *argv, state=None):
    RUNS[0] += 1
    doc, out = tmp / f"d{RUNS[0]}.json", tmp / f"f{RUNS[0]}.png"
    doc.write_text(json.dumps(centred(node)))
    if state is not None:
        (tmp / f"s{RUNS[0]}.json").write_text(json.dumps(state))
        argv = (*argv, "--state", str(tmp / f"s{RUNS[0]}.json"))
    r = subprocess.run([str(BIN), "--doc", str(doc), "--size", f"{W}x{H}", "--out", str(out), *argv],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"render_harness: {r.returncode}\n{r.stderr}")
    return read_png(out)


def at(frame, x, y):
    return frame[2][y][3 * x:3 * x + 3]


def columns(frame, width, height):
    """The columns of the box's middle row that are not the screen's ground, from the box's left."""
    left = (W - width) // 2
    return [x - left for x in range(W) if at(frame, x, H // 2) != at(frame, 0, 0)]


def crop(tmp):
    box, size = (48, 24), (96, 48)
    cases = {"left top": (0, 0), "right bottom": (48, 24), "50% 50%": (24, 12), "center": (24, 12), "25% 75%": (12, 18),
             "top right": (48, 0), "bottom": (24, 24), "right": (48, 12), "0% 100%": (0, 24)}
    for position, (left, top) in cases.items():
        got = render(tmp, image(picture(*size), *box, position=position))
        want = render(tmp, image(picture(*box, left, top), *box))
        check(got == want, f"crop: {position!r} does not draw the piece at {left},{top}")


def odd(tmp):
    # a box and a picture of odd difference: `fit: none` centres by halves of each, the ends stay on the box's edges
    for box, size in (((47, 25), (96, 48)), ((47, 25), (95, 47)), ((48, 24), (95, 47))):
        for position, left, top in (("left top", 0, 0), ("right bottom", size[0] - box[0], size[1] - box[1])):
            got = render(tmp, image(picture(*size), *box, position=position))
            want = render(tmp, image(picture(*box, left, top), *box))
            check(got == want, f"odd: {box} of {size}, {position!r} does not draw the piece at {left},{top}")


def defaults(tmp):
    for fit in ("contain", "cover", "fill", "none"):
        plain = render(tmp, image(picture(96, 48), 60, 40, fit))
        for position in ("50% 50%", "center", "50%", "nonsense", "1 2"):
            check(render(tmp, image(picture(96, 48), 60, 40, fit, position)) == plain,
                  f"default: fit {fit}, {position!r} moves the picture")
    check(render(tmp, image(picture(96, 48), 60, 40, "fill", "left top")) == render(tmp, image(picture(96, 48), 60, 40, "fill")),
          "fill: a position moves a stretched picture")
    looked = [render(tmp, image(picture(95, 47), 47, 25, "fill", position, **{"while": [{"state": read("on"), "rotate": 30}]}),
                     state={"on": 1}) for position in (None, "right bottom")]
    check(looked[0] == looked[1], "fill: a position moves a stretched picture a look turns")


def ends(tmp):
    # cover, twice the size: 192 x 96 in 96 x 96, so 96 px overhang; each end draws one half of the source
    for position, left in (("left", 0), ("right", 48), ("25%", 12)):
        got = render(tmp, image(picture(96, 48), 96, 96, "cover", position))
        drawn = columns(got, 96, 96)   # a scaled-up picture may end one column short, as at its centre
        check(drawn[:1] == [0] and drawn[-1] in (94, 95) and len(drawn) == drawn[-1] + 1,
              f"cover: {position!r} draws columns {drawn[:1]}..{drawn[-1:]}")
        near = render(tmp, image(picture(48, 48, left, 0), 96, 96, "cover"))
        check(at(got, W // 2 - 47, H // 2) == at(near, W // 2 - 47, H // 2), f"cover: {position!r} is not at source column {left}")
    centre = columns(render(tmp, image(picture(16, 16), 60, 40, "contain")), 60, 40)
    for position, move in (("left", -10), ("right", 10), ("25% 0%", -5)):
        got = columns(render(tmp, image(picture(16, 16), 60, 40, "contain", position)), 60, 40)
        check(got == [x + move for x in centre], f"contain: {position!r} shows columns {got[:1]}..{got[-1:]}")


def bound(tmp):
    def node(position):
        return image(picture(96, 48), 48, 24, position=position)
    literal = render(tmp, node("25% 100%"))
    for position, state in (("{x}% 100%", {"x": 25}), ("{where}", {"where": "25% 100%"})):
        check(render(tmp, node(position), state=state) == literal, f"bound: {position} with {state} is not the literal's frame")
    patched = render(tmp, node("{x}% 100%"), "--partial", "--step-ms", "100", state=[{"x": 90}, {"x": 25}])
    check(patched == render(tmp, node("25% 100%"), "--partial"), "bound: a patched position is not a fresh build's frame")


def drag(tmp):
    def holder(position):
        return {"type": "box", "id": "hold", "width": 48, "height": 24,
                "drag": {"x": {"set": "x", "min": 0, "max": 100, "direction": "to-left", "travel": 48},
                         "mode": "relative", "slop": 0},
                "children": [image(picture(96, 48), "fill", "fill", position=position)]}
    y = H // 2
    for move, x in ((12, 25), (-12, 75), (100, 0)):
        got = render(tmp, holder("{x}% 50%"), "--down", f"160:{y}@100", "--move", f"{160 + move}:{y}@200",
                     "--up", f"{160 + move}:{y}@300", "--tick", "1000", state={"x": 50})
        near = [render(tmp, holder(f"{v}% 50%")) for v in range(max(x - 2, 0), x + 3)]   # the travel's last px is the drag's own
        check(got in near, f"drag: {move} px does not pan to {x}%")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--keep")
    keep = ap.parse_args().keep
    with tempfile.TemporaryDirectory() as scratch:
        tmp = Path(keep or scratch)
        tmp.mkdir(parents=True, exist_ok=True)
        for part in (crop, odd, defaults, ends, bound, drag):
            part(tmp)
    print(f"test_image_position: {RUNS[0]} frames, {len(FAILS)} failed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
