# @req UI-137
"""Overlapping shadows: scenes of shadowed nodes whose shadows fall on each other and on each other's bodies, the cases drawn from them, and the reference picture
each is judged against, composited in Python from the kernel's alpha planes (kernel_planes.c) and the draw order, never from the renderer."""
import copy
import math
import subprocess
import threading
from pathlib import Path

from generate import BANDS, BOARDS, CARD, INK, LIT, PAGE, Case, page
from runner import node_box
import sys
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
sys.path.insert(0, str(ROOT / "tools"))
from lumilangvalues import Val, calc, pick, read  # noqa: E402

HERE = Path(__file__).absolute().parent
LUMILANG = HERE.parent
PLANES = HERE / "kernel_planes.c"
BOARD = "rect320"
BODY_TWO, BODY_THREE, BODY_FOUR = "#7b8ca8", "#e8c4a0", "#a8d0b4"
SHADOW = {"blur": 14, "y": 6, "opacity": 60, "color": INK}   # the keys of a card's shadow, without the `shadow_` prefix
_build_lock = threading.Lock()


def node(x, y, size=64, height=None, radius=14, body=CARD, opacity=None, shadow=SHADOW, **more):
    """One node of a scene: its place and size, its body (colour, `opacity` percent or None for opaque) and its shadow keys (None for none)."""
    return {"x": x, "y": y, "w": size, "h": height or size, "radius": radius, "body": body, "opacity": opacity, "shadow": shadow, **more}


def place(left, top, width, height, parent=(320, 240)):
    """`at` for a node whose top left is to sit `left`, `top` px in a parent of `parent` size: `at` is the share of the parent its centre sits at."""
    return [share(left, width, parent[0]), share(top, height, parent[1])]


def share(pixels, size, whole):
    """A node's edge at `pixels` (a number, or an expression of state in px) as the share of `whole` its centre is at."""
    if isinstance(pixels, Val):
        return calc(f"(({pixels.expr}) + {size / 2}) * 100 / {whole}")
    return round((pixels + size / 2) * 100 / whole, 2)


def scene_document(nodes, parent=(320, 240)):
    """The page and the scene it draws: `nodes` in draw order, each a box `n0`, `n1`... of its own class; (document, the scene the reference reads)."""
    kids, scene, styles = [], [], {}
    for index, member in enumerate(nodes):
        name = f"n{index}"
        body = {"background-color": member["body"], "border-radius": member["radius"]}
        if member["opacity"] is not None:
            body["background-opacity"] = member["opacity"]
        body.update({f"shadow-{key}": value for key, value in (member["shadow"] or {}).items()})
        styles[name] = body
        at = place(member["x"], member["y"], member["w"], member["h"], parent)
        kids.append({"type": "box", "id": name, "class": name, "width": member["w"], "height": member["h"], "at": at})
        scene.append({"id": name, **{key: member[key] for key in ("radius", "body", "opacity", "shadow")}, "clip": None})
    return page(kids, styles), scene


def inside_of(value, origin):
    """An edge `origin` px from the page's, as an edge from a surface's (a number, or an expression of state)."""
    return calc(f"({value.expr}) - {origin}") if isinstance(value, Val) else value - origin


def relocated(child, member, around):
    """`child` as a child of the surface at `around` (left, top, width, height): its `at` a share of the surface's room."""
    return {**child, "at": place(inside_of(member["x"], around[0]), inside_of(member["y"], around[1]), member["w"], member["h"], (around[2], around[3]))}


def cached_document(nodes, inside, around):
    """`nodes` in draw order beside a `cache` surface `q` at `around` that holds the nodes at the indexes `inside`: the surface is drawn where its first node stood."""
    doc, scene = scene_document(nodes)
    kids = doc["root"]["children"]
    held = sorted(inside)
    surface = {"type": "box", "id": "q", "cache": True, "width": around[2], "height": around[3], "at": place(*around), "style": {"background-color": "#aab0bc"},
               "children": [relocated(kids[index], nodes[index], around) for index in held]}
    before = [index for index in range(held[0]) if index not in inside]
    after = [index for index in range(held[0] + 1, len(nodes)) if index not in inside]
    doc["root"]["children"] = [kids[index] for index in before] + [surface] + [kids[index] for index in after]
    entry = {"id": "q", "radius": 0, "body": "#aab0bc", "opacity": None, "shadow": None, "clip": None}
    return doc, [scene[index] for index in before] + [entry] + [{**scene[index], "clip": "q"} for index in held] + [scene[index] for index in after]


# ------------------------------------------------------------------- reference --

def planes_binary(scratch):
    """kernel_planes.c built once per run."""
    binary = Path(scratch) / "kernel_planes"
    newest = max(path.stat().st_mtime for path in (PLANES, LUMILANG / "engine" / "lumilang_shadow_math.h"))
    with _build_lock:
        if not binary.exists() or binary.stat().st_mtime < newest:
            built = subprocess.run(["cc", "-O1", "-Wno-unused-function", "-I", str(LUMILANG), "-I", str(LUMILANG / "include"), str(PLANES), "-o", str(binary)], capture_output=True, text=True)
            if built.returncode:
                raise RuntimeError(f"kernel_planes.c does not build: {built.stderr[-400:]}")
    return binary


def to565(colour):
    """A #rrggbb colour as RGB565."""
    red, green, blue = (int(colour[at:at + 2], 16) for at in (1, 3, 5))
    return (red >> 3) << 11 | (green >> 2) << 5 | blue >> 3


def mix565(front, back, level):
    """`front` over `back` at `level` 0..255 as LVGL's RGB565 blend does it (the engine's rast_mix565, written out from its stated formula)."""
    if front == back:
        return front
    step = (level + 4) >> 3
    packed_back = (back | back << 16) & 0x7E0F81F
    packed_front = (front | front << 16) & 0x7E0F81F
    result = ((((packed_front - packed_back) * step) >> 5) + packed_back) & 0x7E0F81F
    return ((result >> 16) | result) & 0xFFFF


def to888(value):
    """RGB565 widened by replicating its high bits, as a panel does."""
    red, green, blue = value >> 11, (value >> 5) & 63, value & 31
    return (red << 3 | red >> 2, green << 2 | green >> 4, blue << 3 | blue >> 2)


def percent(value):
    """A key's percent as an opacity 0..255 (the engine's: (percent x 255 + 50) / 100); a shadow's is then mixed with the layer's 255 as `255 x opacity >> 8`, which LVGL's own mix rounds down."""
    return (value * 255 + 50) // 100


def knocked(box, radius):
    """The columns of each row of a box the shadow is not drawn under: the box less a pixel all round, its rounded corners as far in as they curve (a pixel's centre taken in eighths, the root rounded down: the engine's stated rule)."""
    left, top, right, bottom = box
    radius = min(radius, (right - left + 1) // 2, (bottom - top + 1) // 2)   # held to half the shorter side, as the engine holds it
    out = {}
    for row in range(top + 1, bottom):
        edge = min(row - top, bottom - row)
        inset = 0
        if edge < radius:
            units, up = radius * 8, radius * 8 - (edge * 8 + 4)
            inset = (units - math.isqrt(units * units - up * up) + 7) // 8
        if left + inset + 1 <= right - inset - 1:
            out[row] = (left + inset + 1, right - inset - 1)
    return out


def boxes_of(scene, dump):
    """{id: (left, top, right, bottom)} for every node of the scene and every clip it names, read from the render's own tree; a shape of a group (`within`) from its group's box, its `at` a share of it."""
    boxes = {}
    for entry in scene:
        if "within" in entry:
            parent, share_x, share_y, width, height = entry["within"]
            found = node_box(dump, parent)
            if found:
                left = found[0] + round(share_x * (found[2] - found[0] + 1) / 100 - width / 2)
                top = found[1] + round(share_y * (found[3] - found[1] + 1) / 100 - height / 2)
                boxes[entry["id"]] = (left, top, left + width - 1, top + height - 1)
        else:
            found = node_box(dump, entry["id"])
            if found:
                boxes[entry["id"]] = found[:4]
        if entry["clip"] and entry["clip"] not in boxes:
            clip = node_box(dump, entry["clip"])
            if clip:
                boxes[entry["clip"]] = clip[:4]
    return boxes


def composite(scene, boxes, width, height, scratch):
    """(rgb bytes, the set of pixels the reference is unsure of): every node in draw order, its shadow's alpha blended and then its body, the shadow never under its own node."""
    asks = []
    for entry in scene:
        left, top, right, bottom = boxes[entry["id"]][:4]
        shadow = entry["shadow"]
        if shadow and shadow.get("opacity", 40):
            asks.append(f"{left} {top} {right - left + 1} {bottom - top + 1} {entry['radius']} {shadow.get('blur', 0)} {shadow.get('spread', 0)} {255 * percent(shadow.get('opacity', 40)) >> 8} "
                        f"{shadow.get('x', 0)} {shadow.get('y', 0)}")
    done = subprocess.run([str(planes_binary(scratch))], input=f"{width} {height} {len(asks)}\n{chr(10).join(asks)}\n".encode(), capture_output=True, timeout=120)
    planes = done.stdout
    if done.returncode or len(planes) != width * height * len(asks):
        raise RuntimeError(f"kernel_planes failed ({done.returncode}): {done.stderr[-300:].decode(errors='replace')}")
    canvas, unsure, used = [to565(PAGE)] * (width * height), set(), 0
    for entry in scene:
        box = tuple(boxes[entry["id"]][:4])
        clip = boxes[entry["clip"]][:4] if entry["clip"] else (0, 0, width - 1, height - 1)
        shadow = entry["shadow"]
        if shadow and shadow.get("opacity", 40):
            plane = planes[used * width * height:(used + 1) * width * height]
            used += 1
            paint_shadow(canvas, plane, shadow, entry, box, clip, width, height)
        paint_body(canvas, entry, box, clip, width, unsure)
    widened = {value: bytes(to888(value)) for value in set(canvas)}
    return b"".join(widened[value] for value in canvas), unsure


def paint_shadow(canvas, plane, shadow, entry, box, clip, width, height):
    """One shadow's plane over the canvas, inside `clip`, not where its node's own box is."""
    if not str(shadow.get("color", "#000000")).startswith("#"):
        raise ValueError(f"the reference takes #rrggbb shadow colours, not {shadow.get('color')!r}")
    colour = to565(shadow.get("color", "#000000"))
    hidden = knocked(box, entry["radius"])
    for row in range(max(clip[1], 0), min(clip[3], height - 1) + 1):
        base = row * width
        span = hidden.get(row)
        first, last = max(clip[0], 0), min(clip[2], width - 1)
        if not any(plane[base + first:base + last + 1]):
            continue
        for column in range(first, last + 1):
            level = plane[base + column]
            if not level or (span and span[0] <= column <= span[1]):
                continue
            canvas[base + column] = colour if level >= 253 else mix565(colour, canvas[base + column], level)


def paint_body(canvas, entry, box, clip, width, unsure):
    """A node's own pixels: its colour at its opacity over what is there. A rounded body's edge is anti-aliased: the pixels within a pixel and a half of its outline are set aside as unsure."""
    colour = to565(entry["body"])
    level = 255 if entry["opacity"] is None else percent(entry["opacity"])
    left, top, right, bottom = box
    radius = min(entry["radius"], (right - left + 1) // 2, (bottom - top + 1) // 2)
    centre_x, centre_y = (left + right + 1) / 2, (top + bottom + 1) / 2
    straight_x, straight_y = (right - left + 1) / 2 - radius, (bottom - top + 1) / 2 - radius
    margin = 2 if radius else 0
    for row in range(max(top - margin, clip[1]), min(bottom + margin, clip[3]) + 1):
        for column in range(max(left - margin, clip[0]), min(right + margin, clip[2]) + 1):
            if radius:
                across, down = abs(column + 0.5 - centre_x) - straight_x, abs(row + 0.5 - centre_y) - straight_y
                distance = math.hypot(max(across, 0), max(down, 0)) + min(max(across, down), 0) - radius
                if abs(distance) <= 1.5:
                    unsure.add(row * width + column)
                    continue
                if distance > 0:
                    continue
            elif not (left <= column <= right and top <= row <= bottom):
                continue
            at = row * width + column
            canvas[at] = colour if level >= 255 else mix565(colour, canvas[at], level)


def compare(rendered, reference, unsure, width, height):
    """(the largest channel difference, pixels that differ, pixels compared) between the picture and the reference, the unsure pixels left out."""
    largest = differing = compared = 0
    if rendered == reference:
        return 0, 0, width * height - len(unsure)
    for at in range(width * height):
        if at in unsure:
            continue
        compared += 1
        delta = max(abs(rendered[at * 3 + channel] - reference[at * 3 + channel]) for channel in range(3))
        if delta:
            differing += 1
            largest = max(largest, delta)
    return largest, differing, compared


# ----------------------------------------------------------------------- cases --

def board_size(board):
    return tuple(int(value) for value in BOARDS[board][0].split("x"))


def pair(gap, order):
    """Two cards `gap` px apart (negative: overlapping), the second at the right; `order` rev draws the right one first."""
    nodes = [node(40, 80), node(40 + 64 + gap, 90, body=BODY_TWO)]
    return nodes if order == "fwd" else nodes[::-1]


def pile(count, order, step=11):
    """`count` cards, each a step down and right of the last, every one overlapping every other where the steps are small."""
    nodes = [node(30 + step * index, 24 + step * index, 56, body=(CARD, BODY_TWO, BODY_THREE, BODY_FOUR)[index % 4], shadow={**SHADOW, "blur": 10, "y": 5}) for index in range(count)]
    return nodes if order == "fwd" else nodes[::-1]


def lamps(count):
    """`count` round lamps 40 px apart, each a glow of the same warm colour: glow over glow."""
    glow = {"blur": 24, "spread": 6, "opacity": 80, "color": LIT, "y": 0}
    return [node(60 + 40 * index, 90, 40, radius=20, body="#fff0c8", shadow=glow) for index in range(count)]


def make(name, nodes, doc_and_scene=None, tolerance=0, full=False, bands=(7, 51), note="", board=BOARD, sensitive=False, reference=True, **more):
    doc, scene = doc_and_scene or scene_document(nodes, parent=board_size(board))
    case = Case(name, "overlap", doc, board=board, full=full, bands=bands, reach=False, note=note, **more)
    case.scene, case.blend_tolerance, case.order_matters = (scene if reference else None), tolerance, sensitive
    return case


def overlaps(full):
    """The first-class axis: shadow over shadow, over a body, piles of 2 to 20, stacks, glow, translucent bodies, groups, a mover, a cache surface, removals."""
    out = []
    for order in ("fwd", "rev"):
        for name, gap in (("shadows_only", 6), ("shadow_on_body", -4), ("bodies", -30)):
            out.append(make(f"ov_pair_{name}_{order}", pair(gap, order), full=order == "rev" and name == "bodies", note="a shadow falls on its sibling's shadow and on its body, over the earlier one, under the later"))
    for count in (2, 3, 5, 10, 20):
        for order in ("fwd", "rev"):
            ci = count in (2, 5) and order == "fwd"
            out.append(make(f"ov_pile_{count}_{order}", pile(count, order, 11 if count <= 10 else 6), full=not ci, bands=(7, 51) if ci else BANDS, sensitive=count == 5))
    out.append(make("ov_stack_3_fwd", [node(60, 60, 120, 100), node(78, 78, 100, 80, body=BODY_TWO), node(96, 96, 80, 60, body=BODY_THREE)], full=False, sensitive=True))
    out.append(make("ov_stack_3_rev", [node(96, 96, 80, 60, body=BODY_THREE), node(78, 78, 100, 80, body=BODY_TWO), node(60, 60, 120, 100)], full=True))
    for count in (2, 3):
        out.append(make(f"ov_glow_{count}", lamps(count), full=count == 3, note="two glows are composed over each other, not added"))
    faint = {**SHADOW, "opacity": 2}
    solid = {**SHADOW, "opacity": 100, "blur": 20}
    out.append(make("ov_translucent_pair", [node(50, 80, 70, radius=0, opacity=50), node(90, 100, 70, radius=0, body=BODY_TWO, opacity=50)],
                    note="a translucent body shows the page and the earlier shadow, not its own shadow"))
    out.append(make("ov_translucent_pair_rounded", [node(50, 80, 70, opacity=40), node(90, 100, 70, body=BODY_TWO, opacity=40)], full=True))
    out.append(make("ov_opacity_100", [node(50, 60, 70, shadow=solid), node(100, 80, 70, body=BODY_TWO, shadow=solid)]))
    out.append(make("ov_opacity_faint", [node(50, 60, 70, shadow=faint), node(100, 80, 70, body=BODY_TWO, shadow=faint)], full=True))
    out.append(make("ov_opacity_zero_between", [node(50, 60, 70), node(80, 70, 70, body=BODY_TWO, shadow={**SHADOW, "opacity": 0}), node(110, 80, 70, body=BODY_THREE)], full=True))
    out.extend(group_overlaps())
    out.extend(moving_overlaps())
    out.extend(surface_overlaps())
    out.extend(removal_overlaps())
    out.extend(layered_overlaps())
    out.append(make("ov_pile_5_mono", pile(5, "fwd"), mono=True, bands=(), board="mono", note="two inks", reference=False))
    out.append(make("ov_pile_5_round240", pile(5, "fwd"), full=True, board="round240"))
    return out


def random_scene(generator):
    """Two to eight nodes of random size, radius, colour, translucency and shadow (blur to 64, spread, offset, opacity), placed over a 320 x 240 board with their centres on it, so some lie partly past its edge."""
    nodes = []
    for _ in range(generator.randint(2, 8)):
        width, height = generator.randint(8, 140), generator.randint(8, 120)
        shadow = {"blur": generator.choice((0, 1, 3, 8, 14, 24, 40, 64, generator.randint(0, 64))), "spread": generator.choice((0, 0, -6, 4, 12, 32, generator.randint(-20, 32))),
                  "x": generator.randint(-40, 40) if generator.random() < 0.6 else 0, "y": generator.randint(-40, 40) if generator.random() < 0.6 else 0,
                  "opacity": generator.choice((100, 100, 60, 40, 15, generator.randint(1, 100))), "color": "#{:06x}".format(generator.randrange(1 << 24))}
        solid = generator.random() < 0.7
        nodes.append(node(generator.randint(2, 318) - width // 2, generator.randint(2, 238) - height // 2, width, height, radius=generator.choice((0, 0, 4, 14, 30, 200)), body="#{:06x}".format(generator.randrange(1 << 24)),
                          opacity=None if solid else generator.randint(30, 90), shadow=shadow if generator.random() < 0.9 else None))
    return nodes


def randoms(count, seed=3693):
    """`count` seeded random scenes, each judged against the reference: the engine's blend over the parameters' whole range, not only the ones the other cases chose."""
    import random
    generator = random.Random(seed)
    return [make(f"ov_random_{seed}_{index}", random_scene(generator), bands=(7, 51) if index % 4 == 0 else (7,)) for index in range(count)]


def group_scene(count, lift_at=None, before=False):
    """The page of a shapes group `g` of eight overlapping shapes (`count` different shadows among them) and, if `lift_at`, a card over or under it; (children, classes, scene)."""
    keys = {"background-color": CARD, "border-radius": 6}
    classes = {f"g{index}": {**keys, "background-color": (CARD, BODY_TWO, BODY_THREE)[index % 3], "shadow-blur": 4 + index, "shadow-y": 2 + index, "shadow-opacity": 40 + 5 * index, "shadow-color": INK} for index in range(8)}
    classes["lift"] = {"background-color": BODY_FOUR, "border-radius": 14, "shadow-blur": 18, "shadow-y": 8, "shadow-opacity": 60, "shadow-color": INK}
    kids, scene = [], []
    for index in range(8):
        slot = index % count
        spot = (4 + 11 * index, 22 + 20 * (index % 2))
        kids.append({"type": "box", "class": f"g{slot}", "at": list(spot), "width": 36, "height": 36})
        dropped = slot == 6   # a group draws six different shadows: the seventh is dropped, with a log
        scene.append({"id": f"g_{index}", "within": ("g", spot[0], spot[1], 36, 36), "radius": 6, "opacity": None, "clip": "g", "body": classes[f"g{slot}"]["background-color"],
                      "shadow": None if dropped else {"blur": 4 + slot, "y": 2 + slot, "opacity": 40 + 5 * slot, "color": INK}})
    group = {"type": "shapes", "id": "g", "width": 220, "height": 110, "at": place(30, 70, 220, 110), "children": kids}
    out = [group]
    if lift_at:
        lift = {"type": "box", "id": "lift", "class": "lift", "width": 90, "height": 50, "at": place(90, 120, 90, 50)}
        card = {"id": "lift", "radius": 14, "body": BODY_FOUR, "opacity": None, "clip": None, "shadow": {"blur": 18, "y": 8, "opacity": 60, "color": INK}}
        out, scene = ([lift, group], [card] + scene) if before else ([group, lift], scene + [card])
    return out, classes, scene


def group_overlaps():
    """A card's shadow over a shapes group's shadows and under them, and a group of eight overlapping shapes with seven different shadows: the reference draws the six and drops the seventh."""
    out = []
    for name, before in (("under", False), ("over", True)):
        kids, classes, scene = group_scene(6, lift_at=True, before=before)
        case = make(f"ov_group_{name}_card", [], doc_and_scene=(page(kids, classes), scene), full=name == "over", bands=(7, 51),
                    note="a card's shadow falls over a shapes group's shadows when it comes after it, under them when before")
        out.append(case)
    kids, classes, scene = group_scene(7)
    out.append(make("ov_group_7th_slot", [], doc_and_scene=(page(kids, classes), scene), bands=(7,), note="the seventh different shadow of overlapping shapes is dropped: the others stay"))
    kids, classes, scene = group_scene(6)
    out.append(make("ov_group_6_slots", [], doc_and_scene=(page(kids, classes), scene), bands=(7,), full=True))
    return out


def moving_overlaps():
    """One node moved across two static shadowed nodes, and one resized over them; each step equals the frame built fresh and the last one the reference."""
    still = [node(70, 70, 64, body=BODY_TWO), node(110, 96, 64, body=BODY_THREE)]
    mover = node(calc("10 + x"), calc("70 + x * 0.3"), 56, body=CARD)
    out = []
    steps = [{"x": 0}, {"x": 30}, {"x": 60}, {"x": 90}, {"x": 140}, {"x": 20}]
    out.append(make("ov_move_across", still + [mover], states=steps, steps_each=True, note="a moved node's shadow crosses static shadowed nodes and leaves no residue"))
    out.append(make("ov_move_under", [mover] + still, states=steps, steps_each=True, full=True))
    grower = node(70, 80, 40)
    doc, scene = scene_document(still + [grower])
    doc["root"]["children"][-1]["width"] = calc("40 + x")
    out.append(make("ov_resize_across", still + [grower], doc_and_scene=(doc, scene), states=[{"x": 0}, {"x": 40}, {"x": 90}, {"x": 10}], steps_each=True, full=True))
    out.append(make("ov_move_banded", still + [mover], states=steps[:4], harness=("--band", "7"), full=True))
    out.append(make("ov_move_there_and_back", still + [mover], states=[{"x": 0}, {"x": 70}, {"x": 0}], steps_each=True, note="a node moved over shadows and back leaves the picture it began with"))
    return out


def surface_overlaps():
    """A shadowed node in a cache surface overlapped by shadows outside it, drawn after the surface and before it; a mover outside and inside the surface."""
    inside = node(100, 100, 60, body=BODY_TWO)
    outside = node(150, 120, 60, body=BODY_THREE)
    around = (70, 70, 140, 120)
    out = []
    for name, order in (("after", [inside, outside]), ("before", [outside, inside])):
        nodes = order
        index = nodes.index(inside)
        doc, scene = cached_document(nodes, [index], around)
        out.append(make(f"ov_surface_{name}", nodes, doc_and_scene=(doc, scene), full=name == "before", note="a cache surface is drawn where it stands in the order"))
    mover = node(calc("100 + x"), calc("90 + x * 0.3"), 56, body=CARD)
    steps = [{"x": 0}, {"x": 30}, {"x": 70}, {"x": 10}]
    for name, held in (("outside", [0]), ("inside", [0, 2])):
        nodes = [node(100, 100, 60, body=BODY_TWO), node(150, 120, 60, body=BODY_THREE), mover]
        doc, scene = cached_document(nodes, held, around)
        out.append(make(f"ov_move_{name}_surface", nodes, doc_and_scene=(doc, scene), states=steps, steps_each=True, full=name == "inside",
                        note="a node moving across a cache surface's shadowed node, from outside it and from inside it"))
    return out


def layered_overlaps():
    """Overlapping cards in a parent that is itself translucent, and a hidden middle node: invariants only for the first, the reference for the second."""
    cards = [node(50, 50, 60), node(80, 70, 60, body=BODY_TWO)]
    doc, _ = scene_document(cards, parent=(160, 140))
    layer = {"type": "box", "id": "q", "width": 160, "height": 140, "at": place(60, 50, 160, 140), "style": {"opacity": 60, "background-color": "#aab0bc"}, "children": doc["root"]["children"]}
    doc["root"]["children"] = [layer]
    out = [Case("ov_parent_translucent", "overlap", doc, board=BOARD, bands=(7, 51), reach=False, note="overlapping shadows inside a translucent parent")]
    nodes = [node(60, 70, 64), node(90, 90, 64, body=BODY_TWO), node(120, 110, 64, body=BODY_THREE)]
    doc, scene = scene_document(nodes)
    doc["root"]["children"][1]["hidden"] = read("h")
    out.append(make("ov_hidden_middle", nodes, doc_and_scene=(doc, scene), states=[{"h": 0}, {"h": 1}, {"h": 0}], steps_each=True, note="a node hidden and shown among overlapping ones"))
    out.append(make("ov_hidden_middle_last", nodes, doc_and_scene=(doc, [scene[0], scene[2]]), states=[{"h": 0}, {"h": 1}], steps_each=True, full=True))
    return out


def removal_overlaps():
    """The middle of three overlapping nodes loses and regains its shadow by a state-picked class; the last step equals the frame built fresh."""
    nodes = [node(60, 70, 64), node(90, 90, 64, body=BODY_TWO), node(120, 110, 64, body=BODY_THREE)]
    doc, scene = scene_document(nodes)
    doc["root"]["children"][1]["class"] = pick(read("mode", eq=1), "n1", "bare")
    doc["classes"]["bare"] = {"background-color": BODY_TWO, "border-radius": 14}
    modes = [{"mode": 1}, {"mode": 0}, {"mode": 1}]
    out = [make("ov_remove_middle", nodes, doc_and_scene=(doc, scene), states=modes, steps_each=True, note="no residue of a removed shadow among overlapping ones")]
    gone = copy.deepcopy(scene)
    gone[1]["shadow"] = None   # the last state of this one has the middle node bare
    out.append(make("ov_remove_middle_last", nodes, doc_and_scene=(doc, gone), states=[{"mode": 1}, {"mode": 0}], steps_each=True, full=True))
    return out
