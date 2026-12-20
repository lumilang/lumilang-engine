#!/usr/bin/env python3
# @req UI-27
"""Engine paths no example, corpus document or other engine test reaches: refusals, unused options, whole functions,
and what a server or the firmware feeds the engine over the network (an update's held glass, the network picker, a
linked image), from recorded inputs.

    python3 lumilang/test_unrun_paths.py [NAME...]   the cases (all, or those named)
    python3 lumilang/test_unrun_paths.py mutants     each case against its planted mutant: the case must fail

Each case is a small document rendered by render_harness, and what the engine says or draws is held: a refusal's log
line, a node in the dump, an event, or pixels against a second picture. A case names the mutant it kills: a change to
the engine source that removes what the case covers. `mutants` plants each in turn, builds render_harness-mutant and
runs its case, which must fail; the source is restored after each. Needs `python3 lumilang/render_harness/build.py`;
LUMILANG_RENDER_HARNESS names another binary.
"""
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ENGINE = HERE / "engine"
BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
PICKER = HERE / "fixtures" / "network_picker.lumi.json"   # the firmware's network picker, as it ships
sys.path.insert(0, str(HERE))
import pngread  # noqa: E402


def screen(*children, **document):
    """A document whose root column holds `children`; `document`'s keys beside root."""
    return {"lumilang": 1, "id": "unrun", **document,
            "root": {"type": "col", "width": "fill", "height": "fill", "children": list(children)}}


def label(text="x", **props):
    return {"type": "label", "text": text, **props}


# (name, document, extra harness arguments, the log line it must print, the mutant (engine file, text, replacement))
REFUSALS = [
    ("transition not a transition",
     screen(label(**{"transition-property": "width", "transition-duration": 200})),
     [], "transition-property 'width' / transition-duration: not a transition here",
     ("lumilang_build.inc", 'LUMILOG(W, 20, "transition-property', 'if (0) LUMILOG(W, 20, "transition-property')),
    ("trend count outside its range",
     screen({"type": "line", "width": 100, "height": 40, "poc-trend": {"value": {"$": "v"}, "count": 1}}),
     [], "line: 'poc-trend.count' 1 is outside 2..",
     ("lumilang_build.inc", "if (count < 2 || count > ld->n_alloc) {", "if (0) {")),
    ("route without its ends",
     screen({"type": "line", "width": 100, "height": 40, "route": {"from": "a"}}),
     [], "line: 'route' needs 'from' and 'to' ids; not drawn",
     ("lumilang_build.inc", 'LUMILOG(W, 29, "line:', 'if (0) LUMILOG(W, 29, "line:')),
    ("rotate on a line without points",
     screen({"type": "line", "width": 100, "height": 40, "rotate": 30, "route": {"from": "a", "to": "b"}},
            label(id="a"), label(id="b")),
     [], "line: 'rotate' turns 'points' only; not read here",
     ("lumilang_build.inc", "if (lumiv_ok(P(c, node, LUMIK_ROTATE))) {", "if (0) {")),
    ("columns past the bound",
     screen({"type": "row", "columns": 99, "children": [label(), label()]}),
     [], "columns 99 is outside 1..",
     ("lumilang_build.inc", "if (n < 1 || n > LUMILANG_GRID_MAX_COLS) {", "if (0) {")),
    ("wrap beside columns",
     screen({"type": "row", "columns": 2, "wrap": True, "children": [label(), label()]}),
     [], "wrap beside columns: the column count is the wrap point",
     ("lumilang_build.inc", 'LUMILOG(W, 39, "wrap', 'if (0) LUMILOG(W, 39, "wrap')),
    ("space-between on a grid",
     screen({"type": "row", "columns": 2, "justify": "space-between", "children": [label(), label()]}),
     [], "'space-between' on a grid: its columns are already even",
     ("lumilang_layout.inc", 'LUMILOG(W, 46, "\'space-between\'', 'if (0) LUMILOG(W, 46, "\'space-between\'')),
    ("a length that is a word",
     screen(label(padding="wide")),
     [], "is a length - device pixels or \"Nmm\" - and 'wide' is neither",
     ("lumilang_layout.inc", 'LUMILOG(W, 44, "', 'if (0) LUMILOG(W, 44, "')),
    ("a length that is a flag",
     screen(label(padding=True)),
     [], "is not a length; 0 used instead",
     ("lumilang_layout.inc", 'LUMILOG(W, 45, "', 'if (0) LUMILOG(W, 45, "')),
    ("a when inside a when",
     screen(label(**{"class": "c"}), classes={"c": {"when": [{"min-width": "1mm", "when": [{"min-width": "1mm"}]}]}}),
     [], "a `when` inside a `when` is not read here",
     ("lumilang_style.inc", "if (in_when) {\n                c->rep->ignored_props++;", "if (0) {\n                c->rep->ignored_props++;")),
    ("a while inside a when",
     screen(label(**{"class": "c"}), classes={"c": {"when": [{"min-width": "1mm", "while": []}]}}),
     [], "`while` inside a `when` is not read",
     ("lumilang_style.inc", "if (key == LUMIK_WHILE && in_when) {", "if (0) {")),
    ("a while entry with no state",
     screen({"type": "button", "text": "b", "style": {"while": [{"state": "asleep", "background-color": "accent"}]}}),
     [], "a while entry's state is not one of pressed",
     ("lumilang_look.inc", 'LUMILOG(W, 61, "', 'if (0) LUMILOG(W, 61, "')),
    ("a repeat that is no count",
     screen(label(style={"while": [{"state": "{v > 1}", "opacity": 0.5, "duration": 100, "repeat": 0.5}]})),
     [], "repeat: an integer 1-100",
     ("lumilang_look.inc", 'LUMILOG(W, 98, "', 'if (0) LUMILOG(W, 98, "')),
    ("a shapes group's foreign child",
     screen({"type": "shapes", "width": 100, "height": 100, "children": [{"type": "button", "text": "b"}]}),
     [], "a shapes group draws box, polygon, path, line, label and repeat; a child is not drawn",
     ("lumilang_shapes.inc", 'LUMILOG(W, 90, "', 'if (0) LUMILOG(W, 90, "')),
    ("a choice field of one option",
     screen({"type": "input", "kind": "select", "options": ["one"], "width": "fill", "height": "10mm"}),
     [], "input: a choice field has fewer than two options; it types text",
     ("lumilang_input.inc", 'if (choices) LUMILOG(W, 161', 'if (0) LUMILOG(W, 161')),
    ("a choice field past its options",
     screen({"type": "input", "kind": "select", "options": [f"o{index}" for index in range(14)],
             "width": "fill", "height": "10mm"}),
     [], "input: a choice field keeps its first 12 options",
     ("lumilang_input.inc", "if (choices->count == LUMILANG_CHOICES_MAX) {", "if (0) {")),
    ("a number field whose range holds nothing",
     screen({"type": "input", "kind": "number", "min": 5, "max": 5, "width": "fill", "height": "10mm"}),
     [], "input: a number field's min is not below its max; it takes 0 to 100",
     ("lumilang_input.inc", "if (number_below(field->min, field->max)) return;", "return;")),
    ("a look's duration that is no number",
     screen(label(style={"while": [{"state": "{v > 1}", "opacity": 0.5, "duration": "slow"}]})),
     [], "a look's duration is not a whole number of ms",
     ("lumilang_look.inc", 'LUMILOG(W, 173, "', '(void) 0; if (0) LUMILOG(W, 173, "')),
    ("a look's duration past its cap",
     screen(label(style={"while": [{"state": "{v > 1}", "opacity": 0.5, "duration": 999999}]})),
     [], "a look's duration of 999999 ms is outside 0..",
     ("lumilang_look.inc", 'LUMILOG(W, 174, "', '(void) 0; if (0) LUMILOG(W, 174, "')),
    ("a shadow's blur past its range",
     screen({"type": "box", "width": 40, "height": 40, "class": "c"}, classes={"c": {"shadow-blur": 5000}}),
     [], "shadow: 'shadow-blur' is held to",
     ("lumilang_shadow.inc", 'LUMILOG(W, 180, "', 'if (0) LUMILOG(W, 180, "')),
    ("a layer without a root",
     screen(label(), layers=[{"id": "sheet"}]),
     [], "a layer needs an id and a root",
     ("lumilang_tree_document.inc", 'else LUMILOG(W, 222, "', 'else if (0) LUMILOG(W, 222, "')),
    ("a layer dismissed by a tap that does nothing",
     screen(label(), layers=[{"id": "sheet", "dismiss": "tap-outside", "root": {"type": "col", "children": [label()]}}]),
     [], "layer 'sheet': dismiss tap-outside with no on.dismiss action",
     ("lumilang_tree_document.inc", 'LUMILOG(W, 224, "', 'if (0) LUMILOG(W, 224, "')),
    ("a document of another version",
     {"lumilang": 2, "id": "unrun", "root": {"type": "col", "children": [label()]}},
     [], "unsupported document version",
     ("lumilang.c", 'LUMILOG(E, 2, "', 'if (0) LUMILOG(E, 2, "')),
    ("a binding outside an each",
     screen({"type": "arc", "width": 60, "height": 60, "value": {"$": ".name", "min": 0, "max": 10}}),
     [], "binding '.name' outside an each: nothing to read",
     ("lumilang_scope.inc", 'LUMILOG(W, 51, "', 'if (0) LUMILOG(W, 51, "')),
]


def harness(folder, *arguments):
    """render_harness's stderr, the arguments given as they are, `--size 320x240` unless one is given."""
    size = [] if "--size" in arguments else ["--size", "320x240"]
    return subprocess.run([str(BIN), *size, *map(str, arguments)], capture_output=True, text=True, timeout=120, cwd=folder).stderr


def render(folder, name, document, *arguments, state=None):
    """`document` (a dict, or a path) rendered to NAME.png with its dump in NAME.json: (stderr, the picture, the dump)."""
    folder = Path(folder)
    path = document if isinstance(document, Path) else folder / f"{name}.lumi.json"
    if not isinstance(document, Path):
        path.write_text(json.dumps(document))
    extra = []
    if state is not None:
        (folder / f"{name}.state.json").write_text(json.dumps(state))
        extra = ["--state", folder / f"{name}.state.json"]
    said = harness(folder, "--doc", path, "--out", folder / f"{name}.png", "--dump", folder / f"{name}.json", *extra, *arguments)
    picture = pngread.decode_png((folder / f"{name}.png").read_bytes()) if (folder / f"{name}.png").exists() else (0, 0, [])
    dump = json.loads((folder / f"{name}.json").read_text()) if (folder / f"{name}.json").exists() else {"nodes": []}
    return said, picture, dump


def pixels(picture):
    """Every pixel of a decoded picture, row by row, as (r, g, b)."""
    width, _height, rows = picture
    return [tuple(row[3 * x:3 * x + 3]) for row in rows for x in range(width)]


def differing(first, second):
    """How many pixels two pictures of one size differ in."""
    return sum(one != other for one, other in zip(pixels(first), pixels(second)))


def node(dump, name):
    return next((found for found in dump["nodes"] if found.get("name") == name), None)


def says(document, arguments, said):
    """A case: the document makes the engine log `said`."""
    def check(folder):
        stderr, _picture, _dump = render(folder, "doc", document, *arguments)
        return [] if said in stderr else [f"the engine did not say \"{said}\"; it said: {stderr[-300:]!r}"]
    return check


CASES = [(name, says(document, arguments, said), mutant) for name, document, arguments, said, mutant in REFUSALS]


def retheme_in_place(folder):
    """A theme arriving while no document is up recolours the host layer's groups, arcs and lines where they are, as a
    fresh build in that theme draws them (the records keep their own paint: lumilang_retheme())."""
    document = screen({"type": "row", "gap": "2mm", "children": [
        {"type": "shapes", "width": "30mm", "height": "30mm", "children": [
            {"type": "box", "x": 5, "y": 5, "width": 40, "height": 40, "class": "lit"},
            {"type": "polygon", "points": [[60, 10], [95, 10], [80, 45]], "class": "lit", "rotate": "{v}"},
            {"type": "line", "points": [[5, 60], [95, 95]], "class": "warm"},
            {"type": "label", "x": 50, "y": 60, "text": "Aa", "class": "ink"},
            {"type": "repeat", "count": 6, "children": [{"type": "polygon", "points": [[0, 0], [10, 0], [10, 10], [0, 10]],
                                                         "x": "{i * 15}", "y": 85, "class": ["shade", "{i * 2 > v ? 'dim' : 'lit'}"]}]},
            {"type": "repeat", "count": 4, "as": "k", "children": [{"type": "repeat", "count": 13, "children": [
                {"type": "polygon", "points": [[49.4, 7.6], [50.2, 7.6], [50.9, 12.6], [50.1, 12.6]],
                 "class": ["lit", "{(k * 13 + i) * 2 > v ? 'dim' : ''}"], "rotate": "{225 + (k * 13 + i) * 5.4}"}]}]}]},
        {"type": "arc", "width": "25mm", "height": "25mm", "value": {"$": "v", "min": 0, "max": 100}},
        {"type": "line", "width": 60, "height": 60, "points": [[0, 0], [60, 60]], "class": "stroke"}]},
        {"type": "label", "text": "Theme", "class": "ink"},
        classes={"lit": {"fill-color": "accent"}, "dim": {"fill-color": "surface-3"}, "ink": {"color": "accent"},
                 "shade": {"shadow-color": "fg", "shadow-blur": 4, "shadow-y": 3}, "stroke": {"stroke-color": "accent", "stroke-width": 4},
                 "warm": {"stroke-color": "warn", "stroke-width": 3}})
    document["root"]["class"] = "panel"
    document["classes"]["panel"] = {"background-color": "surface-2"}
    state = {"v": 5}
    _, dark, _ = render(folder, "dark", document, "--layer", state=state)
    _, moved, _ = render(folder, "moved", document, "--layer", "--theme-at", "lumen-light@100", state=state)
    _, fresh, _ = render(folder, "fresh", document, "--layer", "--theme", "lumen-light", state=state)
    changed = [(now, built) for now, was, built in zip(pixels(moved), pixels(dark), pixels(fresh)) if now != was]
    as_fresh = sum(now == built for now, built in changed)
    if len(changed) < 3000 or as_fresh * 3 < len(changed) * 2:
        return [f"the theme moved {len(changed)} pixels, {as_fresh} of them as a fresh build draws them; "
                "at least 3,000, two thirds of them as built, are the layer's groups, arc and line recoloured"]
    return []


def text_size(folder):
    """The person's text size moves each role up or down the type ladder (scaled_role_v()), clamped at its ends."""
    roles = ("caption", "label", "body", "title", "display")
    document = screen(*[label(role, id=role, **{"class": role}) for role in roles], classes={role: {"font": role} for role in roles})
    heights = {}
    for scale in ("0.5", "1", "1.6"):
        said, _, dump = render(folder, f"scale{scale}", document, "--scale", scale)
        if "not read here" in said:
            return [f"the document is not read as written: {said[-200:]!r}"]
        heights[scale] = [node(dump, role)["h"] if node(dump, role) else 0 for role in roles]
    small, plain, large = heights["0.5"], heights["1"], heights["1.6"]
    clamped = small[0] == plain[0] and large[-1] == plain[-1]   # the ladder's ends: caption and display
    if not all(below <= at <= above for below, at, above in zip(small, plain, large)) or small == plain or large == plain or not clamped:
        return [f"text heights at 0.5, 1 and 1.6: {small}, {plain}, {large}; each role steps down and up the ladder"]
    return []


def group_eases(folder):
    """A group that draws every frame eases its named values itself, each on its curve (shapes_eased()): halfway through
    the ease the needle stands between where it was and where it goes."""
    def document(duration):
        ease = lambda curve: {"$": "v", "ease": {"duration": duration, "timing-function": curve}}   # noqa: E731
        return screen({"type": "shapes", "width": 200, "height": 200,
                       "binding": {"a": ease("ease-in"), "b": ease("ease-out"), "c": ease("ease-in-out"), "d": ease("step-end"),
                                   "e": {"$": "v", "ease": "follow", "cyclic": 360}},
                       "children": [{"type": "line", "points": [[50, 8], [50, 50]], "rotate": "{(a + b + c + d) / 4 + e / 1000 + g.uptime % 1}",
                                     "style": {"stroke-color": "accent", "stroke-width": 6}}]})
    steps = [{"v": 0}, {"v": 90}]
    _, halfway, _ = render(folder, "halfway", document(600), "--step-ms", "100", "--tick", "400", state=steps)
    _, snapped, _ = render(folder, "snapped", document(0), "--step-ms", "100", "--tick", "400", state=steps)
    _, landed, _ = render(folder, "landed", document(600), "--step-ms", "100", "--tick", "1500", state=steps)
    if not differing(halfway, snapped) or differing(landed, snapped):
        return ["an eased needle halfway draws as the snapped one, or one that landed does not: the group did not ease"]
    return []


def hidden_texts(folder):
    """A run of labels with hidden instances draws each shown label with its own text (run_kept_rank()), as the same
    labels written one by one."""
    run = screen({"type": "shapes", "width": 300, "height": 200, "children": [{"type": "repeat", "count": 40, "children": [
        {"type": "label", "text": "n{i}", "at": {"x": "{i % 8 * 12 + 2}", "y": "{floor(i / 8) * 18 + 5}"}, "hidden": "{i % 3 == 1}"}]}]})
    one_by_one = screen({"type": "shapes", "width": 300, "height": 200, "children": [
        {"type": "label", "text": f"n{index}", "at": {"x": index % 8 * 12 + 2, "y": index // 8 * 18 + 5}}
        for index in range(40) if index % 3 != 1]})
    _, drawn, _ = render(folder, "run", run)
    _, written, _ = render(folder, "written", one_by_one)
    return [f"the run draws {differing(drawn, written)} pixels other than its labels written one by one"] if differing(drawn, written) else []


def long_edge(folder):
    """An edge longer than 2048 px is stepped in 32 bits by edge_scaled_floor(), exactly as the divides step its two
    halves: a triangle with such an edge draws as the same triangle with that edge split at its middle."""
    def document(points):
        return {"lumilang": 1, "id": "edge", "root": {"type": "shapes", "width": "fill", "height": "fill", "children": [
            {"type": "polygon", "points": points, "class": "red"}]}, "classes": {"red": {"fill-color": "#ff0000"}}}
    failures = []
    for whole, split in (([[100, 10], [0, 30], [60, 95]], [[100, 10], [50, 20], [0, 30], [60, 95]]),
                         ([[100, 0], [0, 100], [100, 100]], [[100, 0], [50, 50], [0, 100], [100, 100]])):
        _, long, _ = render(folder, "long", document(whole), "--size", "2600x120")
        _, halves, _ = render(folder, "halves", document(split), "--size", "2600x120")
        drawn = sum(1 for level, green, _blue in pixels(long) if level > 200 and green < 60)
        if not drawn or differing(long, halves):
            failures.append(f"the triangle {whole} draws {drawn} red pixels and differs from its split twin in "
                            f"{differing(long, halves)}")
    return failures


def shape_turns(folder):
    """A look that turns a drawn polygon (look_turn_shape()), on a state it holds and as a one-shot on a change of the
    value it watches (look_play()), moves it while it plays."""
    def document(rotate):
        needle = {"type": "polygon", "width": 80, "height": 80, "points": [[40, 0], [50, 40], [30, 40]], "class": "needle"}
        return screen({**needle, "on": {"change": {"$": "v", "rotate": rotate, "duration": 300}}},
                      {**needle, "style": {"while": [{"state": "{v > 1}", "rotate": rotate, "duration": 200}]}},
                      classes={"needle": {"fill-color": "accent"}})
    steps = [{"v": 1}, {"v": 2}, {"v": 3}]
    _, turning, _ = render(folder, "turning", document(90), "--step-ms", "100", "--tick", "350", state=steps)
    _, still, _ = render(folder, "still", document(0), "--step-ms", "100", "--tick", "350", state=steps)
    return [] if differing(turning, still) else ["the needles turned by a look draw as needles no look turns"]


def lvgl_image(width, height, colour, pixels_kept=None):
    """An LVGL binary image, RGB565, one colour; `pixels_kept` cuts its data short of what its header says."""
    stride = width * 2
    data = struct.pack("<H", colour) * (width * height)
    header = struct.pack("<BBHHHHH", 0x19, 0x12, 0, width, height, stride, 0)
    return header + (data if pixels_kept is None else data[:pixels_kept * 2])


def linked_images(folder):
    """A server's image for a linked `image` node is put through its slot and drawn (lumilang_image_put()); one whose
    data does not match its header is refused by name."""
    assets = Path(folder) / "assets"
    assets.mkdir()
    (assets / "good.bin").write_bytes(lvgl_image(40, 40, 0xF800))
    (assets / "short.bin").write_bytes(lvgl_image(40, 40, 0x07E0, pixels_kept=10))
    document = screen({"type": "image", "id": "good", "src": "http://images.invalid/good.bin", "width": 40, "height": 40},
                      {"type": "image", "id": "short", "src": "http://images.invalid/short.bin", "width": 40, "height": 40})
    said, picture, dump = render(folder, "images", document, "--assets", assets)
    width, _, rows = picture
    good = node(dump, "good") or {"x": 0, "y": 0}
    centre = rows[good["y"] + 20][3 * (good["x"] + 20):3 * (good["x"] + 20) + 3] if rows else b""
    failures = []
    if not centre or centre[0] < 200 or centre[1] > 60:
        failures.append(f"the good image is not drawn: its centre is {tuple(centre)}")
    if "refused: its header disagrees" not in said:
        failures.append(f"the short image is not refused by name: {said[-300:]!r}")
    return failures


def script(folder, steps, *arguments):
    path = Path(folder) / "steps.txt"
    path.write_text("\n".join(steps) + "\n")
    return harness(folder, "--cycle", 1, "--script", path, *arguments)


def shots_taken(folder, *names):
    """The script's `shot NAME.png` pictures that exist, decoded, by name."""
    paths = {name: Path(folder) / f"{name}.png" for name in names}
    return {name: pngread.decode_png(path.read_bytes()) for name, path in paths.items() if path.exists()}


def update_held(folder):
    """An update holds the glass: the document goes, its progress is said on the ground and redrawn as it moves, a
    failure is said, and the document comes back after (ota_screen.c's calls, recorded)."""
    document = Path(folder) / "doc.lumi.json"
    document.write_text(json.dumps(screen(label("Kitchen", **{"class": "big"}), {"type": "button", "text": "Lights"}, classes={"big": {"font": "title"}})))
    said = script(folder, [f"load {document}", "shot before.png", "held Updating firmware\\n10 %", "shot ten.png",
                           "held Updating firmware\\n50 %", "shot fifty.png", "held Updating firmware\\n50 %",
                           "held Update failed\\nthe sender went away", "shot failed.png", "resume", f"load {document}",
                           "shot after.png"])
    shots = shots_taken(folder, "before", "ten", "fifty", "failed", "after")
    if len(shots) < 5:
        return [f"the script did not run through: {said[-300:]!r}"]
    failures = []
    if not differing(shots["before"], shots["ten"]) or not differing(shots["ten"], shots["fifty"]) or not differing(shots["fifty"], shots["failed"]):
        failures.append("the held glass does not redraw as the progress moves")
    if differing(shots["before"], shots["after"]):
        failures.append("the document drawn after the update differs from before it")
    return failures


def network_picker(folder):
    """The firmware's network picker (fixtures/network_picker.lumi.json, its state as ui_wifi.c writes a scan) loads as a
    document the host ships: a tap on a network reports its verb, marked local (SEC-20)."""
    scan = {"status": "Pick a network", "scanning": 0, "aps": [
        {"label": "  Café \"Ecke\"  (open)", "verb": "sys.wifi.pick.0"},
        {"label": "  home-5G  (fair)", "verb": "sys.wifi.pick.1"},
        {"label": "Other network...", "verb": "sys.wifi.other"}]}
    said = script(folder, [f"local {PICKER} {json.dumps(scan)}", "tap 160:60", "wait 300"], "--events", "--size", "320x240")
    picked = [line for line in said.splitlines() if line.startswith("@@EVENT verb sys.wifi.")]
    if not picked or not picked[0].endswith(" local"):
        return [f"a tap on the first network reports {picked or 'nothing'}, not its verb marked local: {said[-300:]!r}"]
    return []


def server_patches(folder):
    """A server's patches to an overlay's state (the payloads recorded from a server: a key moved, a key removed by
    null, nested values) merge over what it held (luminode_merge()): the overlay then draws as one loaded with the
    merged state."""
    document = Path(folder) / "overlay.lumi.json"
    document.write_text(json.dumps(screen(label("{page}", id="page", **{"class": "big"}), label("{icon}", id="icon"), label("{lvl}", id="lvl"),
                                          classes={"big": {"font": "title"}})))
    compact = lambda value: json.dumps(value, separators=(",", ":"))   # noqa: E731
    merged = {"page": 7, "lvl": 30, "nested": {"a": {"b": 1}}, "arr": [1, "x", None, True]}
    said = script(folder, [f"overlay {document} {compact({'page': 3, 'icon': 'home', 'lvl': 30})}", "shot first.png",
                           f"overlay-patch {compact({'page': 7})}",
                           f"overlay-patch {compact({'icon': None, 'nested': {'a': {'b': 1}}, 'arr': [1, 'x', None, True]})}",
                           "shot patched.png", "overlay-close", "wait 100", f"overlay {document} {compact(merged)}", "shot fresh.png"])
    shots = shots_taken(folder, "first", "patched", "fresh")
    if len(shots) < 3:
        return [f"the script did not run through: {said[-300:]!r}"]
    failures = []
    if not differing(shots["first"], shots["patched"]):
        failures.append("the patches moved nothing on the overlay")
    if differing(shots["patched"], shots["fresh"]):
        failures.append(f"the patched overlay differs from one loaded with the merged state in {differing(shots['patched'], shots['fresh'])} pixels")
    return failures


CASES += [
    ("a theme recolours a host layer in place", retheme_in_place, ("lumilang.c", "    recolour_records(&r);", "    (void) r;")),
    ("a text size scales the type roles", text_size, ("lumilang_theme.inc", "    if (s_scale == 1.0f) return voc;", "    return voc;")),
    ("a group eases its named values itself", group_eases, ("lumilang_shapes.inc", "    if (e->ms && el < e->ms)\n", "    if (0)\n")),
    ("a text run with hidden instances", hidden_texts, ("lumilang_shapes.inc", "    return instance - hidden;", "    return instance;")),
    ("an edge longer than 2048 px", long_edge, ("lumilang_poly_raster.inc", "    if (left < 0) whole--, left += divisor;", "")),
    ("a look turns a polygon", shape_turns, ("lumilang_look.inc", "    shape->spin = (float) v.num / 10.0f;", "    shape->spin = 0;")),
    ("a server's linked images", linked_images, ("lumilang_image.inc", "    if (!entry || !px || px != bytes - IMAGE_HEADER) {", "    if (!entry || !px) {")),
    ("an update holds the glass", update_held, ("lumilang.c", "notice) && text_keep(&s_said, notice)) surface_dirty_glass();", "notice) && text_keep(&s_said, notice)) (void) 0;")),
    ("a server's patches over an overlay", server_patches, ("luminode_merge.c", "            merged_member(stream, over, slot->member, keep_nulls);", "            merged_member(stream, base, member, true);")),
    ("the network picker", network_picker, ("lumilang.c", "    s_loading_local = true;\n    lumilang_err_t result = lumilang_load(doc_json", "    s_loading_local = false;\n    lumilang_err_t result = lumilang_load(doc_json")),
]


def check(case):
    """The failures of one case, as sentences naming it."""
    name, run, _mutant = case
    with tempfile.TemporaryDirectory() as folder:
        return [f"{name}: {failure}" for failure in run(folder)]


def plant(mutant):
    """The engine file with the mutant in, and the text to put back."""
    file_name, text, replacement = mutant
    path = next(found for found in (ENGINE / file_name, ENGINE / "theme" / file_name) if found.exists())
    source = path.read_text()
    if source.count(text) != 1:
        sys.exit(f"mutant: '{text[:60]}' is in {file_name} {source.count(text)} times, not once")
    path.write_text(source.replace(text, replacement))
    return path, source


def mutants(cases):
    """Each case against its mutant: it passes on the engine as it is and fails on the planted one. The names of the
    cases that do not."""
    global BIN
    sys.path.insert(0, str(HERE / "render_harness"))
    import build   # noqa: E402
    real_binary, survivors = BIN, []
    for case in cases:
        real = check(case)
        path, source = plant(case[2])
        try:
            build.main(variant="-mutant")
            BIN = HERE / "render_harness" / "build" / "render_harness-mutant"
            killed = check(case)
        finally:
            path.write_text(source)
            BIN = real_binary
        print(f"{'KILLED  ' if killed and not real else 'SURVIVED'} {case[0]}: {(killed or real or [''])[0][:160]}")
        if real or not killed:
            survivors.append(case[0])
    return survivors


def main():
    asked = [argument for argument in sys.argv[1:] if argument != "mutants"]
    cases = [case for case in CASES if not asked or case[0] in asked]
    if "mutants" in sys.argv[1:]:
        survivors = mutants(cases)
        if survivors:
            sys.exit(f"{len(survivors)} mutant(s) survived: {', '.join(survivors)}")
        return
    if not BIN.exists():
        sys.exit(f"{BIN} is missing: run python3 lumilang/render_harness/build.py first")
    failed = 0
    for case in cases:
        failures = check(case)
        failed += bool(failures)
        print("\n".join(f"FAIL  {failure}" for failure in failures) or f"ok    {case[0]}")
    print(f"{len(cases) - failed} of {len(cases)} cases pass")
    if failed:
        sys.exit(1)


if __name__ == "__main__":
    main()
