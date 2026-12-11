#!/usr/bin/env python3
# @req MEA-14
"""lumilang/fixtures/cover/: one LumiLang document per costly background and overlay, for testing that a fill skips the pixels later opaque content hides.

    python3 lumilang/fixtures/cover/generate.py          write the documents, their state files and README.md
    python3 lumilang/fixtures/cover/generate.py --check  exit 1 unless the committed files are what this writes

Each document is a full-panel background box drawn by one fill kind, then one kind of overlay. Sizes are percentages, so one
document is the same picture at every board size; colours are theme tokens. The first key of a document's state file is the
one lvbase's patch phase moves: `tone` swaps the background's stops (its fill repainted under the overlay), `px` moves the
moving overlay, `veil` shows the hidden one. The count is a multiple of six, so lvbase's every-sixth band keeps its documents.
"""
import importlib.util
import json
from pathlib import Path

HERE = Path(__file__).absolute().parent
_specification = importlib.util.spec_from_file_location("kernels_generate", HERE.parent / "kernels" / "generate.py")
KERNELS = importlib.util.module_from_spec(_specification)   # its written() and sync() write and check this directory too
_specification.loader.exec_module(KERNELS)

RAMP = {"background-color": "surface-2", "gradient-to": "accent"}
WARM = {"background-color": "accent-container", "gradient-to": "cool"}
DITHER = {"fill-dither": True}
# name -> (what it is, its class, what `tone` 1 changes in it)
BACKGROUNDS = {
    "plain": ("one flat colour, no fill key (control: LVGL's own fill)", {"background-color": "surface-2"}, {"background-color": "surface-3"}),
    "linear": ("linear ramp down, a middle stop, dithered",
               {**RAMP, **DITHER, "gradient-direction": "to-bottom", "gradient-via": "cool", "gradient-via-at": 40}, WARM),
    "radial": ("radial ramp, dithered", {**RAMP, **DITHER, "gradient-shape": "radial"}, WARM),
    "conic": ("conic ramp, dithered", {**RAMP, **DITHER, "gradient-shape": "conic"}, WARM),
    "grain": ("flat colour with 12 % grain", {"background-color": "surface-3", "fill-grain": 12, "fill-seed": 5}, {"background-color": "outline"}),
    "halftone": ("`dither` pattern (halftone) over a flat colour",
                 {"background-color": "surface-2", "fill-pattern": "dither", "fill-color": "muted", "fill-level": 35}, {"background-color": "surface-3"}),
    "lines": ("45 degree `lines` pattern over a linear ramp",
              {**RAMP, **DITHER, "gradient-direction": "to-bottom", "fill-pattern": "lines", "fill-color": "fg", "fill-pitch": 8, "fill-level": 25,
               "fill-angle": 45}, WARM),
    "rings": ("`rings` pattern with `fill-blur` over a radial ramp",
              {**RAMP, **DITHER, "gradient-shape": "radial", "fill-pattern": "rings", "fill-color": "fg", "fill-pitch": 12, "fill-level": 25,
               "fill-blur": 50}, WARM),
    "glow": ("`fill-glow` 100 over a radial ramp (a glow never covers itself)", {**RAMP, **DITHER, "gradient-shape": "radial", "fill-glow": 100}, WARM),
}
OVERLAY_CLASSES = {
    "slab": {"background-color": "surface-1"},
    "ink": {"background-color": "fg"},
    "card": {"background-color": "surface-1", "border-radius": "6mm"},
    "key": {"background-color": "surface-1", "border-radius": "3mm"},
    "stone": {"background-color": "outline"},
    "pill": {"background-color": "outline", "border-radius": "50mm"},
    "veil": {"background-color": "fg", "background-opacity": 50},
    "shape": {"fill-color": "water"},
    "wall": {"fill-color": "surface-3"}, "wall0": {"fill-color": "surface-1"}, "wall1": {"fill-color": "outline"}, "wall2": {"fill-color": "muted"},
    "roof": {"fill-color": "danger"},
}


def box(width, height, at, look, **properties):
    return {"type": "box", "width": f"{width}%", "height": f"{height}%", "at": at, **({"class": look} if look else {}), **properties}


def rects():
    return [box(56, 28, [50, 22], "slab"), box(28, 36, [20, 72], "ink"), box(30, 40, [72, 70], "slab")]


def rounded():
    return [box(60, 40, [40, 34], "card"), box(70, 16, [55, 80], "pill")]


def buttons():
    """The theme's own button as the device draws it, and one whose class gives it an opaque rounded body."""
    return [{"type": "button", "id": "play", "text": "Play", "width": "44%", "height": "22%", "at": [30, 30]},
            {"type": "button", "id": "stop", "class": "key", "text": "Stop", "width": "60%", "height": "26%", "at": [60, 72]}]


def polygons():
    hexagon = [{"radius": 50, "angle": angle} for angle in range(0, 360, 60)]
    return [{"type": "polygon", "class": "shape", "width": "50%", "height": "50%", "at": [30, 32], "points": [[50, 0], [100, 100], [0, 100]]},
            {"type": "polygon", "class": "shape", "width": "44%", "height": "48%", "at": [70, 68], "points": hexagon, "rotate": 15}]


def scene():
    camera = {"angle": 30, "pitch": 30, "scale": [5, 7], "at": [50, 70], "light": [-0.3, 0.55, 0.78], "levels": [0.3, 0.6], "shadow": 0.5}
    return [{"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "camera": camera, "children": [
        {"type": "cuboid", "class": "wall", "position": [0, 0, 0], "size": [8, 6, 4]},
        {"type": "prism", "class": "roof", "position": [0, 0, 4], "size": [8, 6, 4, 6, 0.5]}]}]


def translucent():
    return [box(56, 40, [36, 34], "veil"), box(50, 36, [64, 70], "veil")]


def faded():
    """Opaque boxes inside a parent at half opacity: the parent's opacity fades them, so they hide nothing."""
    inside = [box(80, 40, [50, 30], "slab"), box(50, 36, [40, 76], "ink")]
    return [box(80, 80, [50, 50], [], style={"opacity": 50}, padding=0, children=inside)]


def offscreen():
    """Each box's centre on an edge or corner of the panel: about half of each lies past it."""
    return [box(50, 40, [0, 0], "slab"), box(40, 50, [100, 50], "ink"), box(36, 30, [50, 100], "card")]


def many():
    """24 small opaque boxes, more than the four rectangles a fill keeps: the cut list overflows."""
    return [box(12, 16, [round((column + 0.5) * 100 / 6, 2), (row + 0.5) * 100 / 4], "slab" if (row + column) % 2 else "ink")
            for row in range(4) for column in range(6)]


def nested():
    """An opaque box centred on its fill-less parent's corner, so three quarters lie outside it and are clipped; and a card in a card."""
    clipped = box(100, 100, [100, 100], "ink")
    inner = box(60, 50, [50, 50], "card", padding=0, children=[box(50, 50, [50, 50], "stone")])
    return [box(40, 40, [26, 30], [], padding=0, children=[clipped]), box(50, 50, [70, 70], "ink", padding=0, children=[inner])]


def hidden():
    """An opaque box hidden while `veil` is 1, the state the document starts in."""
    return [box(60, 50, [50, 50], "slab", id="gate", hidden="{veil == 1}")]


def moving():
    """An opaque box and a rounded one placed by `px`, eased, so a patch moves them over several frames."""
    ease = {"duration": 300}
    return [box(30, 30, {"x": {"$": "px", "ease": ease}, "y": 30}, "slab", id="mover"),
            box(34, 26, {"x": {"$": "px", "ease": ease}, "y": 72}, "card", id="rounded_mover")]


# name -> (the overlay, what a correct cull must skip, what it must not skip, the first state key, its start value)
OVERLAYS = {
    "rect": (rects, "three opaque square boxes", "the background under each box",
             "anything outside the boxes", "tone", 0),
    "rounded": (rounded, "a rounded card (6 mm) and a pill", "the middle of each, inside its corner rounding",
                "the corners outside the radius, where the background shows through", "tone", 0),
    "button": (buttons, "the theme's button, and one with an opaque rounded body (3 mm)", "at most the inner part of a body the theme paints opaque",
               "the rounded corners, the text, a border, a shadow, or a body the theme paints translucent", "tone", 0),
    "polygon": (polygons, "an opaque triangle and a turned hexagon", "nothing required: a polygon is not a box cover",
                "its soft edges and anything outside its outline", "tone", 0),
    "scene3d": (scene, "a 3D house (cuboid and prism) in a camera group", "nothing required: faces are not box covers",
                "face edges, the cast shadow, and the group's empty box", "tone", 0),
    "translucent": (translucent, "two boxes at 50 % background-opacity", "nothing",
                    "anything: the background shows through both", "tone", 0),
    "faded": (faded, "opaque boxes inside a parent at opacity 50", "nothing",
              "anything: the parent's opacity makes its children translucent", "tone", 0),
    "offscreen": (offscreen, "three boxes centred on panel edges, half past them", "the on-screen part of each opaque box",
                  "anything beside them; nothing is read or written past the panel", "tone", 0),
    "many": (many, "24 small opaque boxes in a 6 x 4 grid", "may skip none (the list of four rectangles overflows and the fill draws whole)",
             "the gaps between the boxes", "tone", 0),
    "nested": (nested, "an opaque box clipped by a smaller fill-less parent; a card in a card",
               "only the part of the clipped box inside its parent; the outer card's inner rectangle",
               "the clipped box's area outside its parent (not drawn: the background shows)", "tone", 0),
    "hidden": (hidden, "an opaque box hidden while `veil` is 1 (the start)", "nothing while hidden; after the patch (`veil` 0) the box's area",
               "anything while it is hidden", "veil", 1),
    "moving": (moving, "an opaque and a rounded box eased along x by `px`", "the area under each box where it is in each frame",
               "its old place once it moved: the patch and its ease frames repaint what it uncovers", "px", 30),
}


def document_of(background, overlay):
    name = f"cover_{background}_{overlay}"
    _, look, warm = BACKGROUNDS[background]
    make, _, _, _, key, start = OVERLAYS[overlay]
    # one class or the other, not one added over the other: an added class does not move a fill's stops
    ground = box(100, 100, [50, 50], "{tone == 1 ? 'ground_warm' : 'ground'}", padding=0)
    root = {"type": "box", "width": "fill", "height": "fill", "padding": 0, "style": {"background-color": "bg"}, "children": [ground, *make()]}
    classes = {"ground": look, "ground_warm": {**look, **warm}, **OVERLAY_CLASSES}
    used = json.dumps(root)
    classes = {key_name: value for key_name, value in classes.items() if key_name.startswith("ground") or f'"{key_name.rstrip("0123456789")}"' in used}
    state = {key: start, **({"tone": 0} if key != "tone" else {})}
    return name, {"lumilang": 1, "id": name, "classes": classes, "root": root}, state


def summary_table(pairs):
    rows = ["# Cover suite", "",
            "One document per costly background and overlay (written by `generate.py`): what a fill that skips pixels hidden by later",
            "opaque content must and must not skip. Every document's picture must equal the uncut fill's in every frame of every phase.",
            "", "| document | background | overlay | must skip | must not skip |", "|---|---|---|---|---|"]
    for background, overlay in pairs:
        _, said, skip, keep, _, _ = OVERLAYS[overlay]
        rows.append(f"| `cover_{background}_{overlay}` | {BACKGROUNDS[background][0]} | {said} | {skip} | {keep} |")
    return "\n".join(rows) + "\n"


def all_documents():
    pairs = [(background, overlay) for background in BACKGROUNDS for overlay in OVERLAYS]
    assert len(pairs) % 6 == 0, f"{len(pairs)} documents: a count that is not a multiple of six moves lvbase's band"
    return {name: (document, state) for name, document, state in (document_of(*pair) for pair in pairs)}, summary_table(pairs)


def main():
    documents, table = all_documents()
    KERNELS.sync(HERE, documents, {"README.md": table})


if __name__ == "__main__":
    main()
