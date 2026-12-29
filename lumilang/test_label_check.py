#!/usr/bin/env python3
# @req DES-4
"""The label check names a covered label, two texts on each other, a text a mark runs into and a faint one, and nothing else.

    python3 lumilang/test_label_check.py [--keep DIR]

Each document has a known answer at 480x480 and 320x240: a button, a slab and a veil of 10 to 80 % drawn over a label; labels cut at a parent's edge
and in a scroller; flat, ramped, stippled, dotted, brushed and picture grounds. The WCAG ratio is checked at two known pairs and over a grey ramp, and the
luminance table against its formula. A mutated document loses its finding, and a harness that draws no label lines is an error, not "no findings".
Needs `python3 lumilang/render_harness/build.py --label-check`.
"""
import argparse
import base64
import json
import random
import re
import stat
import struct
import tempfile
from pathlib import Path

import labelcheck

HERE = Path(__file__).absolute().parent
SIZES = ("480x480", "320x240")
INK = {"color": "#f0f0f0", "font": "title"}
SHADES = (0x20, 0x50, 0x80, 0xb0, 0xe0)   # the grey ramp of body text on white
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def document(classes, children, ground="#1e2a3a"):
    return {"lumilang": 1, "id": "label_check", "classes": {"ground": {"background-color": ground}, **classes},
            "root": {"type": "box", "class": "ground", "width": "fill", "height": "fill", "children": children}}


def label(text, at=None, cls="ink"):
    return {"type": "label", "class": cls, "text": text, **({"at": at} if at else {})}


def block(name, cls, width, height, at, kind="box", children=None):
    return {"type": kind, "id": name, **({"class": cls} if cls else {}), "width": width, "height": height, "at": at, **({"children": children} if children else {})}


def cover_document(covered=True):
    classes = {"ink": INK, "slab": {"background-color": "#c04040", "border-radius": "1mm"}, "btn": {"background-color": "#2a7a4a", "border-radius": "1mm"}}
    slabs = [block("the_button", "btn", "32mm", "7mm", [50, 12], "button", [label("OK", [50, 50])]), block("half_slab", "slab", "20mm", "7mm", [75, 32]),
             block("full_slab", "slab", "36mm", "7mm", [50, 52])] if covered else []
    return document(classes, [label("Under a button", [50, 12]), label("Half covered here", [50, 32]), label("Under a slab", [50, 52]), label("Free beside", [50, 72]), *slabs])


def veil_document():
    classes = {"ink": INK, **{f"veil{level}": {"background-color": "#1e2a3a", "background-opacity": level} for level in (10, 20, 50, 65, 80)}}
    children = []
    for row, level in enumerate((10, 20, 50, 65, 80)):
        top = 8 + 16 * row
        children += [label(f"Veil at {level} percent", [50, top]), block(f"veil_{level}", f"veil{level}", "42mm", "5mm", [50, top])]
    return document(classes, children)


def clip_document():
    classes = {"ink": INK, "card": {"background-color": "#3a6ea5", "border-radius": "6mm"}}
    wide = block("card_wide", "card", "30mm", "8mm", [50, 14], children=[{**label("Past the card edge"), "width": "50mm", "text-overflow": "clip"}])
    round_card = block("card_round", "card", "34mm", "14mm", [50, 42], children=[label("Corner", [8, 14])])
    scroller = {**block("scroller", None, "34mm", "10mm", [50, 78], "col", [label("First row"), label("Second row"), label("Third row")]), "scroll": "y"}
    return document(classes, [wide, round_card, scroller])


def ground_document(rows):
    """rows: (text, text colour, the ground's class body); each text sits on a 7 mm band of that ground."""
    classes = {"flat": {"background-color": "#202830"}}
    children = []
    for row, (text, colour, body) in enumerate(rows):
        classes[f"band{row}"], classes[f"ink{row}"] = body, {"color": colour, "font": "title"}
        children.append(block(f"band_{row}", f"band{row}", "fill", "7mm", [50, 12 + 24 * row], children=[label(text, [50, 50], f"ink{row}")]))
    return document(classes, children, "#101418")


FLAT = {"background-color": "#202830"}
RAMP = {"background-color": "#202020", "gradient-to": "#e0e0e0", "gradient-direction": "horizontal"}
FINE_DOTS = {"background-color": "#202830", "fill-pattern": "dither", "fill-color": "#b0b0b0", "fill-level": 50, "fill-pitch": 4}
DOTS = {"background-color": "#202830", "fill-pattern": "dots", "fill-color": "#c0c0c0", "fill-level": 40, "fill-pitch": 6}
STREAKS = {"background-color": "#404850", "fill-pattern": "streaks", "fill-color": "#e0e0e0", "fill-level": 60}


def picture_document():
    noise = random.Random(7)
    width, height = 160, 60
    pixels = b"".join(struct.pack("<H", noise.randrange(65536)) for _ in range(width * height))
    header = struct.pack("<BBHHHHH", 0x19, 0x12, 0, width, height, width * 2, 0)   # LVGL's binary image header, RGB565
    picture = {"type": "image", "id": "photo", "src": {"data": base64.b64encode(header + pixels).decode()}, "alt": "noise", "fit": "fill", "width": "fill", "height": "30mm", "at": [50, 28]}
    classes = {"light": {"color": "#f4f4f4", "font": "title"}, "dark": {"color": "#101010", "font": "title"}, "grey": {"color": "#808080", "font": "title"}}
    return document(classes, [picture, label("White over a picture", [50, 12], "light"), label("Black over a picture", [50, 28], "dark"), label("Grey over a picture", [50, 44], "grey"),
                              label("White on the ground", [50, 80], "light")], "#101418")


def culled_document():
    classes = {"ink": INK, "slab": {"background-color": "#c04040"}}
    return document(classes, [label("Hidden by a wide bar", [50, 20]), block("bar", "slab", "fill", "30mm", [50, 20]), label("Visible below", [50, 80])])


def ratio_document():
    """White on black, #767676 on white, and a grey ramp of body text on white."""
    classes = {"ink": {"color": "#ffffff", "font": "title"}, "mid": {"color": "#767676", "font": "title"}, "black": {"background-color": "#000000"}, "white": {"background-color": "#ffffff"}}
    children = [block("on_black", "black", "fill", "9mm", [0, 2], children=[label("White on black", [50, 50], "ink")]),
                block("on_white", "white", "fill", "9mm", [0, 20], children=[label("Mid on white", [50, 50], "mid")])]
    for row, shade in enumerate(SHADES):
        classes[f"shade{shade}"] = {"color": f"#{shade:02x}{shade:02x}{shade:02x}", "font": "title"}
        children.append(block(f"ramp_{shade}", "white", "fill", "9mm", [0, 38 + 12 * row], children=[label(f"Ramp {shade}", [50, 50], f"shade{shade}")]))
    return document(classes, children)


def near_document(font):
    classes = {"gray": {"color": "#8a8a8a", "font": font}, "white": {"background-color": "#ffffff"}}
    return document(classes, [block("band", "white", "fill", "12mm", [0, 20], children=[label("Near the floor", [50, 50], "gray")])])


def overlap_document():
    """Two labels on each other; two texts of a `shapes` group on each other; a shapes text on a label; engraved twins and apart texts, which are none."""
    def drawn(text, at, colour="#f0f0f0"):
        return {"type": "label", "text": text, "at": at, "color": colour, "font": "title"}
    classes = {"ink": INK, "dim": {"color": "#8090a0", "font": "title"}}
    group = {"type": "shapes", "id": "canvas", "width": "fill", "height": "fill", "at": [50, 50],
             "children": [drawn("Canvas one", [50, 36]), drawn("Canvas two", [56, 37]), drawn("Over a label", [52, 57]), drawn("Canvas free", [50, 72])]}
    return document(classes, [group, label("Widget one", [50, 12]), label("Widget two", [55, 13]), label("Under canvas", [50, 56]),
                              label("Engraved", [50.3, 88.3], "dim"), label("Engraved", [50, 88])])


def marks_document(crossing):
    """White dots over one text and under another on a dark ground: they run through the glyphs, or lie clear of them."""
    def dots(top):
        return [{"type": "box", "at": [33 + 6 * i, top], "width": 5, "height": 5, "style": {"border-radius": 3, "background-color": "#ffffff"}} for i in range(6)]
    words = {"type": "label", "font": "title", "color": "#ffffff"}
    group = {"type": "shapes", "id": "canvas", "width": "fill", "height": "fill", "at": [50, 50],
             "children": [*dots(70 if crossing else 82), {**words, "text": "Dots under these words", "at": [50, 70]},
                          {**words, "text": "Dots over these words", "at": [50, 30]}, *dots(30 if crossing else 42)]}
    return document({}, [group], "#101418")


def run(directory, name, doc, size):
    path = Path(directory, f"{name}.lumi.json")
    path.write_text(json.dumps(doc))
    return labelcheck.measure(path, size)


def kinds(directory, name, doc, size, expect):
    """Compare each text's finding with `expect` {text: kind or None}; None must also be a text the check measured."""
    labels, rows = run(directory, name, doc, size)
    found = {finding["text"]: finding for finding in labelcheck.findings(labels, rows)}
    measured = {label["text"] for label in labels if label["px"]}
    for text, kind in expect.items():
        if text not in measured:
            fail(f"{name} {size}: {text!r} was not measured")
        elif (found[text]["kind"] if text in found else None) != kind:
            fail(f"{name} {size}: {text!r} is {found[text]['kind'] if text in found else None}, expected {kind}")
    return found


def test_cases(directory):
    for size in SIZES:
        found = kinds(directory, "cover", cover_document(), size, {"Under a button": "covered", "OK": None, "Half covered here": "covered", "Under a slab": "covered", "Free beside": None})
        if found.get("Under a button") and not any("the_button" in node for node in found["Under a button"]["by"]):
            fail(f"cover {size}: the button is not named as what covers the label: {found['Under a button']['by']}")
        kinds(directory, "veil", veil_document(), size, {"Veil at 10 percent": None, "Veil at 20 percent": None, "Veil at 50 percent": "covered", "Veil at 65 percent": "covered", "Veil at 80 percent": "covered"})
        kinds(directory, "clip", clip_document(), size, {"Past the card edge": None, "Corner": None, "First row": None, "Second row": None})
        kinds(directory, "ground", ground_document([("Flat ground", "#f4f4f4", FLAT), ("Ramp crosses", "#808080", RAMP), ("Stippled ground", "#f4f4f4", FINE_DOTS), ("Dotted ground", "#f4f4f4", DOTS)]),
              size, {"Flat ground": None, "Ramp crosses": "contrast", "Stippled ground": "contrast", "Dotted ground": "contrast"})
        brushed = {"Brushed ground": "contrast"} if size == SIZES[0] else {}   # its tenth-worst pixel is 2.68:1 at 480x480 and 3.18:1 at 320x240, either side of the floor
        kinds(directory, "ground_more", ground_document([("Brushed ground", "#f4f4f4", STREAKS), ("Dark on stipple", "#101010", FINE_DOTS)]), size, {**brushed, "Dark on stipple": "contrast"})
        kinds(directory, "picture", picture_document(), size, {"White over a picture": "contrast", "Black over a picture": "contrast", "Grey over a picture": "contrast", "White on the ground": None})
        kinds(directory, "culled", culled_document(), size, {"Hidden by a wide bar": "covered", "Visible below": None})
        found = kinds(directory, "overlap", overlap_document(), size, {"Widget one": "overlap", "Widget two": None, "Canvas one": "overlap", "Canvas two": None,
                                                                       "Under canvas": None, "Over a label": "overlap", "Canvas free": None, "Engraved": None})
        for first, second in (("Widget one", "Widget two"), ("Canvas one", "Canvas two"), ("Over a label", "Under canvas")):
            if found.get(first, {}).get("others") != [second]:
                fail(f"overlap {size}: {first!r} should name {second!r}: {found.get(first)}")
        kinds(directory, "crossing", marks_document(True), size, {"Dots under these words": "crossed", "Dots over these words": "crossed"})
        kinds(directory, "clear", marks_document(False), size, {"Dots under these words": None, "Dots over these words": None})
    kinds(directory, "uncovered", cover_document(covered=False), "480x480", {"Under a button": None, "Half covered here": None, "Under a slab": None, "Free beside": None})


def test_ratios(directory):
    labels, _ = run(directory, "ratio", ratio_document(), "480x480")
    lowest = {label["text"]: label["min"] for label in labels}
    for text, expected in (("White on black", 2100), ("Mid on white", 454)):
        if lowest.get(text) != expected:
            fail(f"{text}: WCAG ratio {lowest.get(text)} in hundredths, expected {expected}")
    for shade in SHADES:
        expected = round(100 * 1.05 / (luminance(shade) + 0.05))
        if abs(lowest.get(f"Ramp {shade}", 0) - expected) > 2:
            fail(f"grey {shade}: ratio {lowest.get(f'Ramp {shade}')} in hundredths, float WCAG says {expected}")


def luminance(step):
    unit = step / 255
    return unit / 12.92 if unit <= 0.04045 else ((unit + 0.055) / 1.055) ** 2.4


def test_table():
    source = (HERE / "render_harness" / "label_check.c").read_text()
    table = [int(word) for word in re.search(r"s_linear\[256\] = \{([^}]*)\}", source).group(1).replace("\n", " ").split(",") if word.strip()]
    expected = [round(luminance(step) * 32767) for step in range(256)]
    if table != expected:
        fail(f"the luminance table differs from its formula at step {next(step for step in range(256) if table[step] != expected[step])}")


def test_near(directory):
    for font, expect in (("body", True), ("numeral", False)):
        labels, rows = run(directory, f"near_{font}", near_document(font), "480x480")
        quiet, named = labelcheck.findings(labels, rows), labelcheck.findings(labels, rows, near=True)
        if quiet or bool(named) != expect or (named and named[0]["kind"] != "near"):
            fail(f"{font} text at about 3.4:1: without --near {quiet}, with it {named}; near is expected {expect}")


def test_rules():
    """The rules on made-up label lines: engraving copies merge into the better one, and an icon has no near band."""
    def line(text, glyph_x, tenth_worst):
        return {"text": text, "glyphs": [glyph_x, 10, glyph_x + 30, 30], "box": [glyph_x, 10, glyph_x + 30, 30], "line": 15, "fg": "#ffffff", "worst": "#808080",
                "px": 600, "min": tenth_worst, "p10": tenth_worst, "ink": 100, "covered": 0}
    shadow, highlight = line("Ring", 10, 100), line("Ring", 11, 800)
    if labelcheck.merge_twins([shadow, highlight]) != [highlight]:
        fail("a text drawn twice 1 px apart is not one text with the better contrast")
    if len(labelcheck.merge_twins([shadow, line("Ring", 50, 100)])) != 2:
        fail("two texts 40 px apart were merged")
    rows = [{"name": "glyph", "type": "label", "x": 0, "y": 0, "w": 100, "h": 50, "font": "icon"}]
    faint = line("x", 10, 400)
    if labelcheck.findings([faint], rows, near=True):
        fail("an icon at 4.0:1 is reported near the floor")
    rows[0]["font"] = "body"
    if [finding["kind"] for finding in labelcheck.findings([faint], rows, near=True)] != ["near"]:
        fail("body text at 4.0:1 is not near the floor")


def test_floor(directory):
    """Body text at about 3.4:1 passes the default 3.0:1 floor and fails a 4.5:1 floor, in both lumen themes."""
    for theme in labelcheck.THEMES:
        path = Path(directory, "floor.lumi.json")
        path.write_text(json.dumps(near_document("body")))
        labels, rows = labelcheck.measure(path, "480x480", theme=theme)
        if labelcheck.findings(labels, rows) or [finding["kind"] for finding in labelcheck.findings(labels, rows, floor=450)] != ["contrast"]:
            fail(f"{theme}: body text at about 3.4:1 against the floors 3.0 and 4.5: {labelcheck.findings(labels, rows)}, {labelcheck.findings(labels, rows, floor=450)}")


def test_variants(directory):
    """Every renders.conf size once, drawn or `# size`, and every state file but the German ones; 480x480 and the own state without either."""
    example = Path(directory, "variants")
    example.mkdir(exist_ok=True)
    doc = example / "variants.lumi.json"
    doc.write_text(json.dumps(near_document("body")))
    if labelcheck.variants(doc) != [("480x480", None)]:
        fail(f"an example with no renders.conf and no state: {labelcheck.variants(doc)}")
    (example / "renders.conf").write_text("# size 800x480\n800x480 colour 3000\n320x240 colour 3000 -night night\n")
    for name in ("variants.state.json", "variants-night.state.json", "variants-de.state.json", "variants-de-night.state.json"):
        (example / name).write_text("{}")
    sizes = sorted({size for size, _ in labelcheck.variants(doc)})
    states = sorted({state.name for _, state in labelcheck.variants(doc)})
    if sizes != ["320x240", "800x480"] or states != ["variants-night.state.json", "variants.state.json"]:
        fail(f"variants drew sizes {sizes} and states {states}")


def test_covers(directory):
    """A `# covers` line silences what its node hides inside itself, or what its layer hides, and nothing beside it; a line without a reason, or naming no node, raises."""
    example = Path(directory, "covers")
    example.mkdir(exist_ok=True)
    doc, conf = example / "covers.lumi.json", example / "renders.conf"
    classes = {"ink": INK, "slab": {"background-color": "#c04040"}, "faint": {"color": "#26323f", "font": "title"}}
    tape = block("tape", None, "44mm", "30mm", [40, 30], children=[label("Mark", [50, 30]), label("Pale", [50, 90], "faint"), block("reading", "slab", "20mm", "6mm", [50, 30])])
    page = document(classes, [tape, label("Beside", [90, 90]), block("stray", "slab", "20mm", "4mm", [90, 93])])
    sheet = {**document(classes, [label("Under it", [50, 80])]), "layers": [{"id": "sheet", "anchor": "fill", "root": {"type": "box", "class": "slab", "width": "fill", "height": "fill"}}]}

    def kinds_with(body, line):
        doc.write_text(json.dumps(body))
        conf.write_text(line)
        return {finding["text"]: finding["kind"] for finding in labelcheck.check(doc, "480x480")}
    for line, expect in (("", {"Mark": "covered", "Pale": "contrast", "Beside": "covered"}), ("# covers tape: a window\n", {"Pale": "contrast", "Beside": "covered"}),
                         ("# covers reading: a window\n", {"Mark": "covered", "Pale": "contrast", "Beside": "covered"}),
                         ("# covers stray: a window\n", {"Mark": "covered", "Pale": "contrast", "Beside": "covered"})):
        if kinds_with(page, line) != expect:
            fail(f"covers with {line!r}: {kinds_with(page, line)}, expected {expect}")
    if kinds_with(sheet, "") != {"Under it": "covered"} or kinds_with(sheet, "# covers sheet: an open sheet\n"):
        fail(f"a label under a layer: {kinds_with(sheet, '')} without a line, {kinds_with(sheet, '# covers sheet: an open sheet')} with it")
    for line in ("# covers tape\n", "# covers nobody: a window\n"):
        try:
            kinds_with(page, line)
            fail(f"{line!r} was accepted")
        except SystemExit:
            pass


def test_no_check(directory):
    """A harness that accepts the flag and draws no label lines must raise, so a harness built without the check cannot pass as clean."""
    stub = Path(directory, "stub_harness")
    stub.write_text("#!/bin/sh\nexit 0\n")
    stub.chmod(stub.stat().st_mode | stat.S_IXUSR)
    Path(directory, "plain.lumi.json").write_text(json.dumps(cover_document()))
    try:
        labelcheck.check(Path(directory, "plain.lumi.json"), "480x480", stub)
    except RuntimeError:
        return
    fail("a harness that drew no label lines was read as no findings")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep", help="write the documents into DIR and leave them")
    options = parser.parse_args()
    if not labelcheck.HARNESS.is_file():
        raise SystemExit(f"{labelcheck.HARNESS} is missing: python3 lumilang/render_harness/build.py --label-check")
    with tempfile.TemporaryDirectory() as scratch:
        directory = options.keep or scratch
        Path(directory).mkdir(parents=True, exist_ok=True)
        for test in (test_cases, test_ratios, test_near, test_floor, test_variants, test_covers, test_no_check):
            test(directory)
        test_rules()
        test_table()
    print(f"{'FAILED' if FAILS else 'ok'}: {len(FAILS)} failures")
    return 1 if FAILS else 0


if __name__ == "__main__":
    raise SystemExit(main())
