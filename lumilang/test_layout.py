#!/usr/bin/env python3
# @req UI-12
"""Does the layout engine still do the arithmetic it did yesterday?

Nothing else in this tree asks that. `test_lumilang.py` checks that the schema,
`lumilang.c`'s reads and the manifest describe one property set, which is drift.
`uicheck.py` grades a dump against the rules in `TOUCH.md`, which is policy. A
document can satisfy both and still have moved 73 pixels: that is exactly what
`clock-face` did when the `align` fix landed in `b717a64`, and `uicheck`'s
output was byte-identical across both sixty-document runs. Geometry is a third
question and it needs a third test.

It matters because `lumilang/engine/lumilang.c` has produced four layout defects and no
test found any of them - `align` never placing its track, `wrap` accepted and
never implemented, `%` plus `gap` overflowing the parent, `resolve_classes()`
never setting `round`. Each was found by a person reading code or looking at a
render. The `align` one had been in the tree long enough that `ui_lock.c`
carried a workaround whose comment stated the defect as if it were the
renderer's contract. That is what an undetected layout bug turns into: first
documentation, then a foundation.

## What this is

Eight documents under `fixtures/layout_*.lumi.json`, each rendered at every
geometry in GEOMETRIES, against a committed dump of where every node landed.
The documents are chosen to exercise the engine, not to look like screens:

    layout_align_col      col x align{start,center,end}, children narrower
                          than the container, exactly it, and wider
    layout_align_row      the same on a row, where the cross axis is height
    layout_justify_row    row x justify{start,center,end,between}, content
                          shorter than the container, exactly it, and longer
    layout_justify_col    the same on a col
    layout_wrap           wrap into two tracks and three, `align` on a
                          wrapping container (which is align-content as well
                          as align-items, SPEC section 3), `justify` on a
                          wrapping container, and a col that wraps
    layout_percent        `%` against fill, against padding, nested, mixed
                          with `fill` and pixels, and on the cross axis -
                          each with and without a gap
    layout_mm             millimetres for size, gap, padding and fractions,
                          which is why GEOMETRIES carries four densities
    layout_classes        one box per size class, a row that becomes a col on
                          a round panel, a patched pad and gap

There are no labels and no text anywhere in them. A label hugs its glyphs, so
a font change in `lumilang/theme.json` would move one, and this suite would then
fail for a reason that is not the layout engine. Every box states its own size.

Note while reading them that `start`, `end` and `between` appear nowhere else:
every `align` in the whole tree is `center`, so those paths had never been
rendered by anything before these fixtures.

## The failure output is the point

A boolean pass/fail would be nearly useless here. What makes a layout change
safe to land is knowing *which node moved and by how much* - the table in
`~/research/lumilang-track.md` is what a person had to produce by hand to land a
one-line change, and this is that table, generated. So a failure names the
document, the geometry, the node, the axis and the delta.

## An intended layout change

    python3 lumilang/test_layout.py --regen

is the one command, and it prints the same table before it writes. The point
is not that layout never changes; it is that it never changes silently, and
that the diff of the expected dumps sits in the same commit as the change that
caused it.

## What is deliberately not here

`align: "between"` has no fixture, and it should. `flex_align()` in `lumilang.c`
accepts it, `SPEC.md` section 3 says `align` takes it, and on a wrapping
container it does spread the tracks - but `lumilang.schema.json` restricts `align`
to `start`/`center`/`end`, so `lumilangcheck` refuses any document that asks, and
`test_lumilang.py` would then refuse the fixture. The schema is what has to move
first. Recorded in UI-12's note rather than worked around here.

## What it costs

Tier 2: LVGL and a compiler, so a tinylab or the host-suite CI job - not the
`lumilang documents` job, which has neither. Measured in `esp32-lab-layout`:
23.6s from an empty `plugin/host/build`, of which 7.8s is host LVGL that the
host suite has already paid for by the time this runs, and 15-17s warm. The
render itself is 11 ms x 40; the rest is starting `harness.py` 32 times.
`check_axes` (HW-95) adds two `render_harness` renders at non-square densities, 0.3 s.

    python3 lumilang/test_layout.py                 # check
    python3 lumilang/test_layout.py --regen         # accept
    python3 lumilang/test_layout.py align           # just the ones matching
"""
import argparse
import collections
import difflib
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
HARNESS = ROOT / "plugin" / "host" / "harness.py"
FIXTURES = HERE / "fixtures"
EXPECTED = FIXTURES / "expected"

Geom = collections.namedtuple("Geom", "w h dpi shape")

# A small fixed set, and every one of them is a panel this project has
# measured against rather than a number somebody liked. Between them they
# raise every size class `resolve_classes()` can set - round, compact,
# regular, wide, portrait, landscape - and four densities, which is what
# gives `layout_mm` something to say.
GEOMETRIES = (
    Geom(240, 320, 167, "rect"),    # compact, portrait
    Geom(320, 240, 167, "rect"),    # compact, landscape - the bench
    Geom(480, 320, 165, "rect"),    # regular, landscape - dlc35010r
    Geom(800, 480, 133, "rect"),    # regular, wide, landscape
    Geom(466, 466, 461, "round"),   # round, compact, landscape
)

# `harness.py render` draws a plugin's view, and `--doc` replaces the document
# it draws. The carrier only supplies a set for plugc to resolve; it has no
# capabilities and contributes nothing to the tree, which is why the dumps
# below start at the screen. Any app would do; this one is named so that the
# choice is a decision somebody can find rather than an argument in a string.
CARRIER = "clock-face"

# The producer's fields, minus everything that is not geometry. Colour and
# font live in the dump too (`fg`, `bg`, `font`) and they are the theme's
# business, not this suite's: including them would make every palette change a
# layout failure, and would put this file in a fight with `lumilang/theme.json`
# over what a green run means. `cx`/`cy` are dropped as well - they are
# x + w/2, so carrying them doubles the size of every diff and says nothing.
PANEL_KEYS = ("w", "h", "dpi", "shape", "classes", "safe", "nav", "bar")
# `cols` and `span` are geometry in the only sense that matters here: they are
# the difference between a four-column grid and a row that happens to wrap four
# across, and no coordinate distinguishes those. lumilang.c falls back to a flow
# when a grid asks for more rows than it will lay out, and without these two
# fields in the projection that fallback is a change this suite cannot see.
NODE_KEYS = ("depth", "type", "name", "x", "y", "w", "h",
             "hidden", "clickable", "scroll", "scrollbar", "gesture", "layer",
             "cols", "span")
GEOM_KEYS = ("x", "y", "w", "h")


# Pairs of documents that must draw the same screen: the shipped one, and the
# same screen with its repeated geometry hoisted into a style class (UI-19).
#
# This is the check the committed dumps above cannot be. They project a node
# down to its geometry on purpose - colour and font are the theme's business
# and including them would make every palette change a layout failure - but a
# class carries paint as well as shape, and hoisting geometry into a class
# moves a node's paint and its geometry through the same resolution of the
# same `s` list. So the pair is compared on the *whole* dump, colour and font
# included, which is sound here because both arms are rendered by the same
# binary in the same run: a theme change moves both and the comparison says
# nothing about it.
#
# The flat arm is the real shipped document rather than a fixture, so what is
# proved is that this document, the one on the panel, is unchanged by the
# transform - not that two fixtures agree with each other.
EQUIVALENT = (
    (ROOT / "plugin" / "plugins" / "samsung-tv" / "samsung_tv_keys.lumi.json",
     FIXTURES / "samsung_keys_hoisted.lumi.json"),
)


def documents(pattern=None):
    docs = sorted(FIXTURES.glob("layout_*.lumi.json"))
    if pattern:
        docs = [d for d in docs if pattern in d.name]
    return docs


def stem(doc):
    return doc.name[:-len(".lumi.json")]


def expected_path(doc, g):
    return EXPECTED / f"{stem(doc)}-{g.w}x{g.h}.tree.jsonl"


def project(dump):
    """A tree dump reduced to the panel and the geometry of every node."""
    panel = {k: dump["panel"].get(k) for k in PANEL_KEYS}
    nodes = [{k: w.get(k) for k in NODE_KEYS} for w in dump["widgets"]]
    return panel, nodes


def serialise(panel, nodes):
    """One JSON object per line: readable in a diff, parsed without a parser.

    A node per line is the whole reason this is not `json.dumps(indent=2)`.
    A node that moves is one changed line naming itself, rather than two
    changed lines reading `"x": 26,` somewhere inside three hundred."""
    out = [json.dumps({"panel": panel}, separators=(",", ":"))]
    out += [json.dumps(n, separators=(",", ":")) for n in nodes]
    return "\n".join(out) + "\n"


def parse(text):
    lines = [l for l in text.splitlines() if l.strip()]
    panel = json.loads(lines[0])["panel"]
    return panel, [json.loads(l) for l in lines[1:]]


def render_full(docs, tmp, tag):
    """Every document at every geometry, as the whole dump the renderer wrote.

    Same invocation as render() below and deliberately not shared with it:
    that one projects, and the point of this one is that it does not."""
    by_run = collections.defaultdict(list)
    for g in GEOMETRIES:
        by_run[(g.dpi, g.shape)].append(g)
    out, failed = {}, []
    for doc in docs:
        for (dpi, shape), geoms in sorted(by_run.items()):
            prefix = Path(tmp) / f"{tag}-{stem(doc)}-{dpi}-{shape}"
            r = subprocess.run(
                [sys.executable, str(HARNESS), "render", CARRIER,
                 "--doc", str(doc),
                 "--size", ",".join(f"{g.w}x{g.h}" for g in geoms),
                 "--dpi", str(dpi), "--shape", shape,
                 "--nav", "gesture", "--scale", "1.0",
                 "--tick", "1000", "--seed", "1",
                 "--dump", str(prefix)],
                capture_output=True, text=True, cwd=str(ROOT))
            if r.returncode != 0:
                failed.append(f"{stem(doc)} at {dpi} dpi {shape}: render exited "
                              f"{r.returncode}\n{r.stderr.strip()}")
                continue
            for g in geoms:
                f = Path(f"{prefix}-{g.w}x{g.h}.json")
                if not f.exists():
                    failed.append(f"{stem(doc)} at {g.w}x{g.h}: no dump written")
                    continue
                out[(doc, g)] = json.loads(f.read_text())
    return out, failed


def check_equivalence(tmp):
    """Each pair in EQUIVALENT must produce the same screen. @req UI-19"""
    report, n = [], 0
    for flat, hoisted in EQUIVALENT:
        if not hoisted.exists() or not flat.exists():
            report.append(f"{flat.name} / {hoisted.name}: one of the pair is "
                          f"not in the tree")
            continue
        dumps, bad = render_full([flat, hoisted], tmp, "eq")
        report += bad
        for g in GEOMETRIES:
            a, b = dumps.get((flat, g)), dumps.get((hoisted, g))
            if a is None or b is None:
                continue
            n += 1
            if a["panel"] != b["panel"]:
                report.append(f"{hoisted.name} @ {g.w}x{g.h}: the panel block "
                              f"differs from {flat.name}'s")
            wa, wb = a["widgets"], b["widgets"]
            if len(wa) != len(wb):
                report.append(f"{hoisted.name} @ {g.w}x{g.h}: {len(wa)} widget(s) "
                              f"flat, {len(wb)} hoisted")
                continue
            for i, (x, y) in enumerate(zip(wa, wb)):
                if x == y:
                    continue
                diff = sorted(set(x) | set(y))
                report.append(
                    f"{hoisted.name} @ {g.w}x{g.h}: widget {i} "
                    f"({x.get('name') or x.get('type')}) differs — "
                    + "; ".join(f"{k}: {x.get(k)!r} -> {y.get(k)!r}"
                                for k in diff if x.get(k) != y.get(k)))
    return n, report


def render(docs, tmp):
    """Render every document at every geometry. Returns {(doc, geom): (panel, nodes)}.

    `--dpi` and `--shape` are per invocation and `--size` is not, so the
    geometries are grouped by the two that cannot vary within a run. The
    executable is built once and reused across all of them.
    """
    by_run = collections.defaultdict(list)
    for g in GEOMETRIES:
        by_run[(g.dpi, g.shape)].append(g)

    out, failed = {}, []
    for doc in docs:
        for (dpi, shape), geoms in sorted(by_run.items()):
            prefix = Path(tmp) / f"{stem(doc)}-{dpi}-{shape}"
            r = subprocess.run(
                [sys.executable, str(HARNESS), "render", CARRIER,
                 "--doc", str(doc),
                 "--size", ",".join(f"{g.w}x{g.h}" for g in geoms),
                 "--dpi", str(dpi), "--shape", shape,
                 # pinned rather than defaulted: a change to what the harness
                 # assumes must not silently re-render this suite
                 "--nav", "gesture", "--scale", "1.0",
                 "--tick", "1000", "--seed", "1",
                 "--dump", str(prefix)],
                capture_output=True, text=True, cwd=str(ROOT))
            if r.returncode != 0:
                failed.append(f"{stem(doc)} at {dpi} dpi {shape}: "
                              f"render exited {r.returncode}\n{r.stderr.strip()}")
                continue
            for g in geoms:
                f = Path(f"{prefix}-{g.w}x{g.h}.json")
                if not f.exists():
                    failed.append(f"{stem(doc)} at {g.w}x{g.h}: no dump written")
                    continue
                out[(doc, g)] = project(json.loads(f.read_text()))
    return out, failed


def ident(n):
    """What makes a node the same node across two runs: its place in the tree
    and its name. Not its coordinates - those are the thing under test."""
    return (n["depth"], n["type"], n["name"])


def label(n, i):
    return n["name"] or f"<{n['type']} #{i}>"


def compare(want_panel, want, got_panel, got):
    """The moved-node table, as lines. Empty means identical."""
    lines = []
    for k in PANEL_KEYS:
        if want_panel.get(k) != got_panel.get(k):
            lines.append(f"    panel.{k}: {want_panel.get(k)!r} -> "
                         f"{got_panel.get(k)!r}")

    sm = difflib.SequenceMatcher(a=[ident(n) for n in want],
                                 b=[ident(n) for n in got], autojunk=False)
    moved = resized = 0
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal":
            for i, j in zip(range(i1, i2), range(j1, j2)):
                a, b = want[i], got[j]
                deltas = [f"{k} {a[k]} -> {b[k]} ({b[k] - a[k]:+d})"
                          for k in GEOM_KEYS if a[k] != b[k]]
                # `.get`, not `[k]`: an expected dump committed before a
                # field existed has no key for it, and the run that adds one
                # should print a diff rather than a KeyError.
                other = [f"{k} {a.get(k)!r} -> {b.get(k)!r}" for k in NODE_KEYS
                         if k not in GEOM_KEYS and k not in ("depth", "type",
                                                             "name")
                         and a.get(k) != b.get(k)]
                if deltas or other:
                    if any(d.startswith(("x ", "y ")) for d in deltas):
                        moved += 1
                    if any(d.startswith(("w ", "h ")) for d in deltas):
                        resized += 1
                    lines.append(f"    {label(a, i)}  ({a['type']}, depth "
                                 f"{a['depth']})  " + "; ".join(deltas + other))
            continue
        for i in range(i1, i2):
            lines.append(f"    - {label(want[i], i)}  ({want[i]['type']}, "
                         f"depth {want[i]['depth']})  gone")
        for j in range(j1, j2):
            lines.append(f"    + {label(got[j], j)}  ({got[j]['type']}, "
                         f"depth {got[j]['depth']})  new, at "
                         f"x={got[j]['x']} y={got[j]['y']} "
                         f"w={got[j]['w']} h={got[j]['h']}")
    if lines:
        tail = f"  {moved} node(s) moved, {resized} resized"
        if len(want) != len(got):
            tail += f", node count {len(want)} -> {len(got)}"
        lines.append("  " + tail.strip())
    return lines


# ------------------------------------------------------- a scrolled `each` --

# A virtualised list whose template carries a NOTE and a LITERAL `emit`, at four
# offsets: every realised row keeps its names (FMT-2's per-document arena, which
# once handed rows 2+ NULL and once dangled) and sits where its index puts it
# (#186). Behaviour, not a recorded dump. @req UI-15 @req FMT-2
EACH_DOC = FIXTURES / "each_names.lumi.json"
EACH_STATE = FIXTURES / "each_names.state.json"
EACH_OFFSETS = (0, 400, 800, 1200)


def bench_render(doc, state, *extra):
    """One render of `doc` at the bench geometry, every pinned setting as render() pins it."""
    return subprocess.run(
        [sys.executable, str(HARNESS), "render", CARRIER, "--doc", str(doc), "--state", state,
         "--size", "320x240", "--dpi", "150", "--shape", "rect", "--nav", "gesture",
         "--scale", "1.0", "--tick", "1000", "--seed", "1", *extra],
        capture_output=True, text=True, cwd=str(ROOT))


def row_place(report, px, rows, first):
    """Each realised row at row 0's top plus its index's pitches, less the scroll; `first` is taken from offset 0."""
    ys = {int(w["name"].rsplit("_", 1)[1]): w["y"] for w in rows}
    if not first:
        first.update(top=ys.get(0), pitch=ys.get(1, 0) - ys.get(0, 0))
    want = {i: first["top"] + i * first["pitch"] - px for i in ys}
    off = {i: (ys[i], want[i]) for i in ys if ys[i] != want[i]}
    if off:
        report.append(f"each_names @ scroll {px}: rows off their place (y, wanted): {off}")


def check_scrolled_each():
    """Every realised row of a scrolled `each` keeps its verb and its note, and sits where its index puts it."""
    report, runs, first = [], 0, {}
    if not EACH_DOC.exists() or not EACH_STATE.exists():
        return 0, [f"{EACH_DOC.name}: the fixture is not in the tree"]
    want_note = json.loads(EACH_DOC.read_text())["root"]["children"][0] \
                    ["children"][0]["note"]
    for px in EACH_OFFSETS:
        r = bench_render(EACH_DOC, EACH_STATE.read_text(), "--scroll", f"lst={px}")
        if r.returncode != 0:
            report.append(f"each_names @ scroll {px}: render exited "
                          f"{r.returncode} - a crash here is the dangling "
                          f"arena, see this section's header\n"
                          f"{r.stderr.strip()[-400:]}")
            continue
        runs += 1
        rows = [json.loads(l[4:]) for l in r.stdout.splitlines()
                if l.startswith("@@W ") and json.loads(l[4:])["type"] == "button"]
        if not rows:
            report.append(f"each_names @ scroll {px}: no row was realised; "
                          f"the window moved past the list or nothing built")
            continue
        row_place(report, px, rows, first)
        for w in rows:
            if w["emit"] != "pick":
                report.append(f"each_names @ scroll {px}: row {w['name']} has "
                              f"emit {w['emit']!r}, wanted 'pick'")
            if w["note"] != want_note:
                report.append(f"each_names @ scroll {px}: row {w['name']} has "
                              f"note {w['note']!r}, wanted {want_note!r}")
    return runs, report


# A bound number swept through values of every length leaves every box where it
# was: its decimals come from `step`, its width from `min`/`max` or `reserve`.
STABLE_DOC = FIXTURES / "stable_text.lumi.json"
STABLE_SWEEP = ((19.5, "19.5"), (20, "20.0"), (20.5, "20.5"), (-5, "-5.0"), (100, "100.0"))


def check_stable_text():
    """Every node's box, the swept labels' own included, is the same at every value. @req UI-7"""
    report, first = [], None
    for v, want in STABLE_SWEEP:
        r = bench_render(STABLE_DOC, json.dumps({"t": v, "t_txt": f"{want} °C"}))
        if r.returncode != 0:
            report.append(f"stable_text @ {v}: render exited {r.returncode}\n{r.stderr.strip()[-400:]}")
            continue
        nodes = [json.loads(line[4:]) for line in r.stdout.splitlines() if line.startswith("@@W ")]
        got = {w["name"]: w["text"] for w in nodes}
        if got.get("num") != want:
            report.append(f"stable_text @ {v}: num reads {got.get('num')!r}, wanted {want!r}")
        boxes = [(label(w, i), tuple(w[k] for k in GEOM_KEYS)) for i, w in enumerate(nodes)]
        if first is None:
            first = (v, boxes)
        elif [b[0] for b in boxes] != [b[0] for b in first[1]]:
            report.append(f"stable_text @ {v}: the tree is not the one drawn at {first[0]}")
        else:
            report += [f"stable_text: {n} at {v} is x,y,w,h {b}, at {first[0]} {a}"
                       for (n, a), (_, b) in zip(first[1], boxes) if a != b]
    return len(STABLE_SWEEP), report


# Pixels that are not square: the Waveshare P4 7B's densities, 1024 columns over 154.21 mm and 600 rows over 85.92 mm.
# A 20 mm square is 133 x 140 px, and turned 90 degrees in millimetres it still is (in pixels it would be 140 x 133).
# render_harness, not harness.py: it alone takes --dpi-x/--dpi-y. @req HW-95
RENDER_HARNESS = HERE / "render_harness" / "build" / "render_harness"
AXES = ("--size", "1024x600", "--dpi", "177", "--dpi-x", "168.66", "--dpi-y", "177.37")


def axes_render(scratch, name, node):
    """`node` alone at the P4 7B's densities: the dump's panel and `node`'s box, and the PNG's drawn span."""
    from displaysim import read_png
    doc = {"lumilang": 1, "id": f"fx_{name}", "classes": {"cell": {"background_color": "accent"}, "petal": {"fill_color": "accent"}},
           "root": {"type": "col", "width": "fill", "height": "fill", "padding": 0, "align": "center",
                    "justify": "center", "children": [node]}}
    path = Path(scratch) / f"{name}.lumi.json"
    path.write_text(json.dumps(doc))
    result = subprocess.run([str(RENDER_HARNESS), "--doc", str(path), *AXES, "--out", str(path.with_suffix(".png")),
                             "--dump", str(path.with_suffix(".dump"))], capture_output=True, text=True)
    if result.returncode:
        return None, None, None, f"{name}: render_harness exited {result.returncode}\n{result.stderr.strip()[-400:]}"
    dump = json.loads(path.with_suffix(".dump").read_text())
    box = next((entry for entry in dump["nodes"] if entry.get("name") == node["id"]), None)
    width, height, rows = read_png(path.with_suffix(".png"))
    ground = rows[0][0:3]
    # Two bands through the centre: the row band finds the span across, the column band the span down.
    drawn = [(x, y) for y in range(250, 350) for x in range(width) if rows[y][3 * x:3 * x + 3] != ground] + \
            [(x, y) for y in range(height) for x in range(462, 562) if rows[y][3 * x:3 * x + 3] != ground]
    span = (max(x for x, _ in drawn) - min(x for x, _ in drawn) + 1,
            max(y for _, y in drawn) - min(y for _, y in drawn) + 1) if drawn else (0, 0)
    return dump["panel"], box, span, None


def check_axes():
    """A millimetre is one on both axes: a box, its uicheck twin, and a turn. @req HW-95 @req UI-7 @req UI-50"""
    import uicheck
    if not RENDER_HARNESS.exists():
        return 0, [f"{RENDER_HARNESS} is not built: python3 lumilang/render_harness/build.py"]
    report = []
    with tempfile.TemporaryDirectory() as scratch:
        for name, node in (("axes_box", {"type": "box", "id": "mm_box", "width": "20mm", "height": "20mm",
                                         "class": "cell"}),
                           ("axes_turn", {"type": "polygon", "id": "mm_turn", "width": "20mm", "height": "20mm",
                                          "class": "petal", "points": [[0, 0], [100, 0], [100, 100], [0, 100]],
                                          "rotate": 90})):
            panel, box, span, bad = axes_render(scratch, name, node)
            if bad:
                report.append(bad)
                continue
            twin = uicheck.Panel(panel)
            want = (twin.px(20, "x"), twin.px(20, "y"))
            if want != (133, 140):
                report.append(f"{name}: uicheck makes 20 mm {want} px from the dump's panel {panel}, wanted (133, 140)")
            if not box or (box["w"], box["h"]) != want:
                report.append(f"{name}: the box is {box and (box['w'], box['h'])} px, uicheck's twin says {want}")
            if span != want:
                report.append(f"{name}: {span[0]} x {span[1]} px drawn, wanted {want[0]} x {want[1]}")
        rounds, round_bad = check_round(scratch)
    return 2 + rounds, report + round_bad


# A pixel aspect of 0.95: 30 mm is 199.0 px across and 209.5 px down, so a circle a single radius draws misses by 10 px.
ROUND_AXES = ("--size", "1024x600", "--dpi", "177", "--dpi-x", "168.50", "--dpi-y", "177.37")
ROUND_DPI = (168.50, 177.37)
ROUND_ROWS, ROUND_COLUMNS = range(150, 450), range(350, 680)   # the 30 mm node, centred, with room
ROUND_CLASSES = {"ring": {"from": 0, "to": 0, "arc_width": "3mm", "arc_knob": False, "arc_color": "accent",
                          "track_color": "accent"},
                 "sweep": {"from": 0, "to": 270, "arc_width": "3mm", "arc_knob": False, "arc_color": "accent",
                           "track_color": "accent"},
                 "dial": {"from": 0, "to": 0, "scale_width": "1mm", "scale_tick_length": "3mm", "scale_color": "accent"},
                 "disc": {"background_color": "accent", "border_radius": "15mm"}}
ROUND_NODES = (("ring", {"type": "arc", "value": {"$": "v", "min": 0, "max": 100}}, True),
               ("sweep", {"type": "arc", "value": {"$": "v", "min": 0, "max": 100}}, False),
               ("dial", {"type": "scale", "scale_mode": "round_inner", "scale_ticks": 13, "scale_labels": False}, False),
               ("disc", {"type": "box"}, True))


def round_ink(scratch, name, node):
    """`node` 30 mm square at ROUND_AXES: whether pixel (x, y) is nearer its colour than the ground, or an error."""
    from displaysim import read_png
    doc = {"lumilang": 1, "id": f"fx_round_{name}", "classes": ROUND_CLASSES,
           "root": {"type": "col", "width": "fill", "height": "fill", "padding": 0, "align": "center", "justify": "center",
                    "children": [dict(node, id=name, width="30mm", height="30mm", **{"class": name})]}}
    path = Path(scratch) / f"round_{name}.lumi.json"
    path.write_text(json.dumps(doc))
    path.with_suffix(".state").write_text(json.dumps({"v": 60}))
    result = subprocess.run([str(RENDER_HARNESS), "--doc", str(path), "--state", str(path.with_suffix(".state")), *ROUND_AXES,
                             "--out", str(path.with_suffix(".png"))], capture_output=True, text=True)
    if result.returncode:
        return None, f"round {name}: render_harness exited {result.returncode}\n{result.stderr.strip()[-400:]}"
    _, _, rows = read_png(path.with_suffix(".png"))
    ground = rows[0][0:3]
    def distance(x, y):
        return sum((channel - floor) ** 2 for channel, floor in zip(rows[y][3 * x:3 * x + 3], ground))
    far = max(distance(x, y) for y in ROUND_ROWS for x in ROUND_COLUMNS)
    return (lambda x, y: distance(x, y) * 4 > far), None


def round_faults(name, inked, closed, want):
    """What is wrong with one round node's ink: its span on either axis, and for a closed one its 45-degree chord."""
    if not inked:
        return [f"round {name}: nothing drawn"]
    left, right = min(x for x, _ in inked), max(x for x, _ in inked) + 1
    top, bottom = min(y for _, y in inked), max(y for _, y in inked) + 1
    faults = []
    if abs(right - left - want[0]) > 1 or abs(bottom - top - want[1]) > 1:
        faults.append(f"round {name}: {right - left} x {bottom - top} px, wanted {want[0]:.1f} x {want[1]:.1f}")
    if closed:
        centre_y, radius_x, radius_y = (top + bottom) / 2, want[0] / 2, want[1] / 2
        row = round(centre_y - radius_y / 2 ** 0.5 - 0.5)
        chord = 2 * radius_x * (1 - ((row + 0.5 - centre_y) / radius_y) ** 2) ** 0.5
        across = [x for x, y in inked if y == row]
        if not across or abs(max(across) + 1 - min(across) - chord) > 1:
            faults.append(f"round {name}: row {row} is {across and max(across) + 1 - min(across)} px across, "
                          f"the ellipse's {chord:.1f}")
    return faults


def check_round(scratch):
    """A 30 mm ring, arc, scale and disc are 30 mm on both axes at a pixel aspect of 0.95, and the ring and the disc an
    ellipse: their chord 45 degrees off the centre is the ellipse's, within 1 px. @req HW-95 @req UI-26 @req UI-93"""
    want = (30 * ROUND_DPI[0] / 25.4, 30 * ROUND_DPI[1] / 25.4)
    report = []
    for name, node, closed in ROUND_NODES:
        ink, bad = round_ink(scratch, name, node)
        report += [bad] if bad else round_faults(name, [(x, y) for y in ROUND_ROWS for x in ROUND_COLUMNS if ink(x, y)],
                                                 closed, want)
    return len(ROUND_NODES), report


def whole_run_checks(scratch):
    """The checks beyond the recorded dumps, each (renders, faults)."""
    return check_equivalence(scratch), check_scrolled_each(), check_stable_text(), check_axes()


def compare_all(docs, rendered):
    """Every render against its committed dump: (changed, missing, report lines)."""
    changed = missing = 0
    report = []
    for doc in docs:
        for g in GEOMETRIES:
            if (doc, g) not in rendered:
                continue
            got_panel, got = rendered[(doc, g)]
            p = expected_path(doc, g)
            where = f"{stem(doc)} @ {g.w}x{g.h} ({g.dpi} dpi, {g.shape})"
            if not p.exists():
                missing += 1
                report.append(f"{where}\n    no expected dump committed "
                              f"({p.relative_to(ROOT)}); --regen writes it")
                continue
            want_panel, want = parse(p.read_text())
            lines = compare(want_panel, want, got_panel, got)
            if lines:
                changed += 1
                report.append(where + "\n" + "\n".join(lines))
    return changed, missing, report


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("pattern", nargs="?",
                    help="only documents whose file name contains this")
    ap.add_argument("--regen", action="store_true",
                    help="write the expected dumps from this run, after "
                         "printing what it is about to change")
    a = ap.parse_args(argv)

    docs = documents(a.pattern)
    if not docs:
        print("FAIL no fixtures matched")
        return 1

    t0 = time.time()
    with tempfile.TemporaryDirectory() as tmp:
        rendered, bad = render(docs, tmp)
        # Only on a full run: `test_layout.py align` is somebody narrowing to
        # one document, and a pair check that ran anyway would make the narrow
        # run slower than the whole suite.
        (n_eq, eq_bad), (n_each, each_bad), (n_stable, stable_bad), (n_axes, axes_bad) = \
            ((0, []),) * 4 if a.pattern else whole_run_checks(tmp)
    took = time.time() - t0
    changed, missing, report = compare_all(docs, rendered)

    n = len(rendered)
    print(f"layout: {len(docs)} document(s) x {len(GEOMETRIES)} geometries "
          f"= {n} render(s), {sum(len(v[1]) for v in rendered.values())} "
          f"nodes, {len(EQUIVALENT) if n_eq else 0} hoisted pair(s) over "
          f"{n_eq} geometry render(s), {n_each} scrolled each render(s), "
          f"{n_stable} stable-text sweep render(s), {n_axes} non-square render(s), "
          f"{took:.1f}s")

    if a.regen:
        EXPECTED.mkdir(exist_ok=True)
        for line in report:
            print("\n" + line)
        wrote = 0
        for (doc, g), (panel, nodes) in rendered.items():
            p = expected_path(doc, g)
            text = serialise(panel, nodes)
            if not p.exists() or p.read_text() != text:
                p.write_text(text)
                wrote += 1
        print(f"\nregenerated: {wrote} of {n} expected dump(s) rewritten "
              f"under {EXPECTED.relative_to(ROOT)}")
        print("commit them beside the change that moved them.")
        return 1 if bad else 0

    faults = bad + eq_bad + each_bad + stable_bad + axes_bad
    for line in report + faults:
        print("\nFAIL " + line)
    if changed or missing or faults:
        print(f"\n{changed} dump(s) differ, {missing} not committed, "
              f"{len(bad)} render(s) failed, {len(eq_bad)} hoisted-pair "
              f"difference(s), {len(each_bad)} scrolled-each fault(s), "
              f"{len(stable_bad)} stable-text fault(s), {len(axes_bad)} non-square fault(s). If the "
              f"move is intended, `python3 lumilang/test_layout.py --regen` and "
              f"commit the diff — but a hoisted pair that differs is never "
              f"intended (the two documents are meant to be the same screen), "
              f"and a scrolled-each fault is never a recorded figure moving: "
              f"it is a row that lost what its document gave it.")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
