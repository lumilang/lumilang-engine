#!/usr/bin/env python3
# @req MEA-14
"""lumilang/fixtures/kernels/: LumiLang documents that each isolate one paint kernel, one gradient, or one way a fill is hidden or mixed.

    python3 lumilang/fixtures/kernels/generate.py          write the documents and their state files
    python3 lumilang/fixtures/kernels/generate.py --check  exit 1 unless the committed files are what this writes

A kernel's gain drowns in the corpus's documents that never draw it; here the kernel fills the panel and nothing else
of note is there. Sizes are percentages, so one document is the same picture at every board size. The first key of a
document's state file is the one lvbase's patch phase moves. The number of documents is a multiple of six: lvbase's band
takes every sixth document by position, and a block of another size would change which old documents it takes.
"""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
FORMAT = HERE.parents[2] / "node_modules" / ".bin" / "lumilang-format"

GROUND = "#101820"
COOL, WARM, HOT, INK = "#1b2a6b", "#f5b942", "#d0384a", "#d8d8e2"
# Each recipe is (the stops of tone 0 and tone 1, the keys both share); each key is one way paint_row makes a pixel.
TWO = ({"background-color": COOL, "gradient-to": WARM}, {"background-color": WARM, "gradient-to": COOL})
THREE = ({"background-color": COOL, "gradient-via": HOT, "gradient-via-at": 40, "gradient-to": WARM},
         {"background-color": WARM, "gradient-via": HOT, "gradient-via-at": 40, "gradient-to": COOL})
FLAT = ({"background-color": "#5a6a88"}, {"background-color": "#a8805a"})
DARK = ({"background-color": "#282c3c"}, {"background-color": "#3c2c28"})
ACROSS, DOWN = {"gradient-direction": "to-right", "fill-dither": True}, {"gradient-direction": "to-bottom", "fill-dither": True}
RADIAL, CONIC = {"gradient-shape": "radial", "fill-dither": True}, {"gradient-shape": "conic", "fill-dither": True}
GRAIN = {"fill-grain": 8, "fill-seed": 3}


def lines(angle, pitch=8, level=30):
    return {"fill-pattern": "lines", "fill-color": INK, "fill-pitch": pitch, "fill-level": level, "fill-angle": angle}


def streaks(angle):
    return {"fill-pattern": "streaks", "fill-color": "#ffffff", "fill-pitch": 2, "fill-level": 60, "fill-angle": angle}


RINGS = {"fill-pattern": "rings", "fill-color": INK, "fill-pitch": 12, "fill-level": 25}
KERNELS = {
    "linear_x": (TWO, ACROSS),
    "linear_x_banded": (TWO, {"gradient-direction": "to-right", "fill-dither": False}),
    "linear_y": (TWO, DOWN),
    "linear_x_via": (THREE, ACROSS),
    "linear_y_via": (THREE, DOWN),
    "radial": (TWO, RADIAL),
    "radial_via": (THREE, RADIAL),
    "conic": (TWO, CONIC),
    "conic_via": (THREE, CONIC),
    "grain_flat": (FLAT, {"fill-grain": 12, "fill-seed": 5}),
    "grain_linear": (TWO, {**DOWN, **GRAIN}),
    "grain_radial": (TWO, {**RADIAL, **GRAIN}),
    "grain_conic": (THREE, {**CONIC, **GRAIN}),
    "lines_0": (DARK, lines(0)),
    "lines_45": (DARK, lines(45)),
    "lines_90": (DARK, lines(90)),
    "lines_135": (DARK, lines(135)),
    "grid": (DARK, {"fill-pattern": "grid", "fill-color": INK, "fill-pitch": 12, "fill-level": 15}),
    "streaks_x": (TWO, {**ACROSS, **streaks(0)}),
    "streaks_y": (TWO, {**DOWN, **streaks(90)}),
    "rings": (TWO, {**RADIAL, **RINGS, "fill-alpha": 70}),
    "spokes": (DARK, {"fill-pattern": "spokes", "fill-color": WARM, "fill-count": 24, "fill-level": 30}),
    "dots": (DARK, {"fill-pattern": "dots", "fill-color": INK, "fill-pitch": 10, "fill-level": 40}),
    "halftone": (DARK, {"fill-pattern": "dither", "fill-color": INK, "fill-level": 35}),
    "lines_over_ramp": (TWO, {**DOWN, **lines(45, level=25)}),
    "blur_lines": (DARK, {**lines(45, 12), "fill-blur": 80}),
    "blur_rings": (TWO, {**RADIAL, **RINGS, "fill-blur": 50}),
    "glow_flat": (FLAT, {"fill-glow": 60}),
    "glow_radial": (TWO, {**RADIAL, "fill-glow": 100}),
    "radial_banded": (TWO, {"gradient-shape": "radial", "fill-dither": False}),
    "rounded_radial": (TWO, {**RADIAL, "border-radius": "30mm"}),
    "rounded_ramp": (TWO, {**DOWN, "border-radius": "30mm"}),
    "cached_radial": (TWO, RADIAL),
}
# The kernels the covered and translucent families repeat: one of each way a row is made.
FAMILY = ("linear_x", "linear_y", "radial", "conic", "grain_flat", "lines_45", "rings", "glow_radial", "rounded_ramp")
# Two or three kernels drawn one over another, each above the first half opaque.
STACKS = (("linear_x", "radial"), ("linear_y", "lines_45"), ("conic", "radial", "rings"))
GRID_KERNELS = ("linear_x", "linear_y", "linear_x_via", "linear_y_via", "radial", "radial_via", "conic", "conic_via", "rounded_ramp", "rounded_radial")


def classes_of(kernel_names, opacity=100):
    """A class per kernel with its keys and cool stops, and a warm one that only moves the stops: the state key `tone` adds it."""
    classes = {}
    for name in kernel_names:
        classes[name] = {**KERNELS[name][1], **KERNELS[name][0][0], **({"background-opacity": opacity} if opacity < 100 else {})}
        classes[name + "_warm"] = KERNELS[name][0][1]
    return classes


def tone_of(name):
    return [name, "{tone == 1 ? '%s_warm' : ''}" % name]


def kernel_box(name, **properties):
    """A box painted by the kernel `name`, as large as its parent unless `properties` say otherwise."""
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "class": tone_of(name), **properties}


def marker():
    """A small opaque box over the kernel, placed by the state key `px`: a patch uncovers the kernel's dirty area."""
    return {"type": "box", "id": "marker", "width": "14%", "height": "14%", "at": {"x": "{px}", "y": 80}, "style": {"background-color": "#f2f2f2"}}


def document_of(name, classes, children, state):
    root = {"type": "box", "width": "fill", "height": "fill", "padding": 0, "style": {"background-color": GROUND}, "children": children}
    return {"lumilang": 1, "id": name, "classes": classes, "root": root}, state


def kernel_document(name):
    box = kernel_box(name, **({"cache": True} if name == "cached_radial" else {}))
    return document_of(f"kernel_{name}", classes_of([name]), [box, marker()], {"tone": 0, "px": 30})


def light_document():
    """A light: a `shapes` child whose class states fill-glow, drawn by the fill's own kernel."""
    classes = {"glow": {"fill-glow": 100, "background-color": WARM}, "glow_warm": {"background-color": "#7fd0ff"}}
    light = {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "class": tone_of("glow")}
    shapes = {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": [light]}
    return document_of("kernel_glow_light", classes, [shapes, marker()], {"tone": 0, "px": 30})


def value_widget(kind):
    """A `bar` or `slider` whose value fill is a ramp from the device accent to `gradient-to`: paint_ramp_strips cuts it at the value."""
    return {"type": kind, "width": "fill", "height": "fill", "class": tone_of("bar"), "value": {"$": "level", "min": 0, "max": 100}}


def value_stack(kind, count):
    """`count` such widgets one under another, so the ramp's strips fill most of the panel."""
    return {"type": "col", "width": "fill", "height": "fill", "gap": "1mm", "padding": 0, "children": [value_widget(kind) for _ in range(count)]}


BAR_CLASSES = {"bar": {"gradient-direction": "to-right", "gradient-to": COOL, "border-radius": "2mm"}, "bar_warm": {"gradient-to": HOT}}


def region(name):
    """A kernel box that takes its share of a row."""
    box = kernel_box(name, width="fill", height="fill")
    del box["at"]
    return box


def grid_of(cells, columns):
    rows = [{"type": "row", "width": "fill", "height": "fill", "gap": "1mm", "padding": 0, "children": cells[start:start + columns]}
            for start in range(0, len(cells), columns)]
    return {"type": "col", "width": "fill", "height": "fill", "gap": "1mm", "padding": 0, "children": rows}


def bar_document(kind):
    return document_of(f"kernel_{kind}_ramp", BAR_CLASSES, [value_stack(kind, 4)], {"level": 62, "tone": 0})


def gradients_document():
    """Every gradient a document can write, one region each: two axes, a middle stop, radial and conic, a round box, the bar's and slider's."""
    cells = [region(name) for name in GRID_KERNELS] + [value_stack(kind, 3) for kind in ("bar", "slider")]
    return document_of("gradients", {**classes_of(GRID_KERNELS), **BAR_CLASSES}, [grid_of(cells, 4)], {"tone": 0, "level": 62})


def cover(name, width, height, at, colour):
    return {"type": "box", "id": name, "width": f"{width}%", "height": f"{height}%", "at": at, "style": {"background-color": colour}}


def covers():
    """Three opaque boxes over the kernel, one placed by `px`: about a third of the panel is hidden."""
    return [cover("cover_top", 56, 28, [50, 24], "#0b0f1a"), cover("cover_left", 28, 36, [20, 74], "#f1efe6"),
            cover("cover_moving", 26, 24, {"x": "{px}", "y": 74}, "#2b2f3a")]


def covered_document(name):
    return document_of(f"covered_{name}", classes_of([name]), [kernel_box(name), *covers()], {"px": 70, "tone": 0})


def covered_gradients_document():
    """The ten ramps of the gradients document, each partly covered by one opaque box whose place is `px`."""
    cells = []
    for name in GRID_KERNELS:
        cells.append(region(name))
        cells[-1]["children"] = [{"type": "box", "width": "50%", "height": "50%", "at": {"x": "{px}", "y": 50}, "style": {"background-color": "#0b0f1a"}}]
    return document_of("covered_gradients", classes_of(GRID_KERNELS), [grid_of(cells, 5)], {"px": 30, "tone": 0})


def stripes():
    """Two flat bands under a translucent fill, so the mix is of two colours and not one."""
    return [{"type": "box", "width": "100%", "height": "30%", "at": [50, 20], "style": {"background-color": "#e0e0e8"}},
            {"type": "box", "width": "100%", "height": "30%", "at": [50, 80], "style": {"background-color": "#c03050"}}]


def translucent_document(name):
    return document_of(f"translucent_{name}", classes_of([name], 55), [*stripes(), kernel_box(name)], {"tone": 0})


def translucent_gradients_document():
    """The ten ramps of the gradients document at partial opacity over the stripes."""
    cells = [region(name) for name in GRID_KERNELS]
    return document_of("translucent_gradients", classes_of(GRID_KERNELS, 55), [*stripes(), grid_of(cells, 5)], {"tone": 0})


def stacked_document(names):
    """Kernels drawn one over another: the first opaque, each after it half opaque."""
    classes = {**classes_of(names[:1]), **classes_of(names[1:], 50)}
    return document_of("stacked_" + "_".join(names), classes, [kernel_box(name) for name in names], {"tone": 0})


def all_documents():
    """document name -> (document, state)."""
    built = [kernel_document(name) for name in KERNELS] + [light_document(), bar_document("bar"), bar_document("slider"), gradients_document()]
    built += [covered_document(name) for name in FAMILY] + [covered_gradients_document()]
    built += [translucent_document(name) for name in FAMILY] + [translucent_gradients_document()]
    built += [stacked_document(names) for names in STACKS]
    assert len(built) % 6 == 0, f"{len(built)} documents: a count that is not a multiple of six moves lvbase's band"
    return {document["id"]: (document, state) for document, state in built}


def written(documents, directory):
    """Each document and state written into `directory` and formatted as every tracked document is; the paths."""
    paths = []
    for name, (document, state) in documents.items():
        for suffix, value in ((".lumi.json", document), (".state.json", state)):
            paths.append(directory / (name + suffix))
            paths[-1].write_text(json.dumps(value))
    subprocess.run([str(FORMAT), "--write", *map(str, paths)], check=True, capture_output=True)
    return paths


def sync(directory, documents, extra=None):
    """Write `documents` (name -> (document, state)) and `extra` (file name -> text) into `directory`, or with --check write nothing
    and exit 1 unless its files are what this writes. lumilang/fixtures/cover/ uses it too."""
    parser = argparse.ArgumentParser(description=f"Write {directory.name}/'s documents and state files, or check them.")
    parser.add_argument("--check", action="store_true", help="write nothing; exit 1 unless the committed files are what this writes")
    arguments = parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        paths = written(documents, Path(scratch))
        for name, text in (extra or {}).items():
            paths.append(Path(scratch) / name)
            paths[-1].write_text(text)
        known = {path.name for path in paths}
        if arguments.check:
            stale = [path.name for path in paths if not (directory / path.name).is_file() or (directory / path.name).read_text() != path.read_text()]
            stale += [path.name for path in directory.glob("*.json") if path.name not in known]
            if stale:
                sys.exit(f"stale or unknown: {sorted(stale)}")
            return
        for old in directory.glob("*.json"):
            old.unlink()
        for path in paths:
            (directory / path.name).write_text(path.read_text())
    print(f"{len(documents)} documents in {directory}")


def main():
    sync(HERE, all_documents())


if __name__ == "__main__":
    main()
