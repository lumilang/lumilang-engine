#!/usr/bin/env python3
# @req UI-26
"""Does a style class actually reach the arc, and does an absent key still
draw exactly what it drew before?

Every other suite here would pass with these seven keys parsed, validated,
advertised in the manifest and then dropped on the floor. `test_lumilang.py`
holds the schema, the manifest and `lumilang.c`'s own tables equal, which is a
statement about three lists and not about a pixel. `test_layout.py` projects
a render down to geometry ON PURPOSE, so colour and stroke weight are outside
what it can see. `uicheck` grades touch targets. A style property nothing
renders is the twelfth of the checks in this tree that reported success
without observing what it claimed, and this is the one that observes.

## Two assertions, and the second is the one with teeth

    SAME       a class stating the property's DOCUMENTED DEFAULT must draw
               the same framebuffer as no class at all. This is what "every
               existing document renders byte-identically" means, checked
               rather than promised: `arc-color: accent` is `accent` because
               that is what build() has always hard-wired into
               LV_PART_INDICATOR, and if somebody changes one of them this
               fails and names which.
    DIFFERENT  a class stating something else must NOT draw the same
               framebuffer. This is what "the renderer reads this key" means.

Run against the renderer before UI-26 landed, every DIFFERENT case fails
(the key is unknown, counted in `ignored_props`, and the pixels do not move)
and every SAME case passes for the wrong reason. That is the red this suite
was written to produce.

`arc-width` has no SAME case: its default is `lv_theme_default`'s, which no
document can state and no number here should hard-code.

## Children

The last section is not about paint. An arc that hosts children is what makes
hours, minutes and seconds three rings on one dial instead of five bordered
boxes per ring, and what it has to prove is that the children are BUILT, are
CONCENTRIC with the arc, and that the arc's own geometry did not move when it
learned to have them. It reads the tree dump for that, because those are
positions and not colours.

## What it costs

Tier 2: LVGL and a compiler, so a tinylab or CI's host suite. One build and
one lumilangcheck per run, then one render binary start per picture (CI-12).

    python3 lumilang/test_arc.py
    python3 lumilang/test_arc.py --keep DIR    # leave the PNGs to look at
    ARC_DRAW_WRITE=1 python3 lumilang/test_arc.py    # take the strokes' framebuffers as fixtures/arc_draw.golden

## The stroke

The last-but-one section holds every way an arc's stroke is drawn (caps, angles, a hair and a tube, a full ring, a ring
as wide as its radius, a small radius, a sweep through 0) to a framebuffer hash in fixtures/arc_draw.golden. The host
harness fails a run that reaches LVGL's arc drawer (the LUMILANG_LV_NO_ARC trap), so a case that draws at all drew
LumiLang's rows.
"""
import hashlib
import json
import os
import sys
from pathlib import Path

import pixelrun
from pixelrun import FAILS, fail, sendable

# The same carrier `test_layout.py` uses and for the same reason: `--doc`
# replaces the document, so the plugin only supplies a set for plugc to
# resolve and contributes nothing to the tree.
CARRIER = "clock-face"
SIZE = "320x240"


def doc(style=None, arc=None, root_extra=None):
    """One centred arc at 40 of 100, optionally carrying one style class."""
    node = {"type": "arc", "id": "dial", "width": 160, "height": 160, "value": 40}
    if style is not None:
        node["class"] = "probe"
    if arc:
        node.update(arc)
    d = {"lumilang": 1, "id": "arc_probe",
         "root": {"type": "col", "align": "center", "justify": "center",
                  "children": [node]}}
    if style is not None:
        d["classes"] = {"probe": style}
    if root_extra:
        d["root"]["children"][0].update(root_extra)
    return d


def render(tmp, name, document, dump=False):
    """Draw one document and return the framebuffer's digest (and its dump)."""
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document, indent=1))
    r = pixelrun.draw("--doc", str(src), "--png", str(tmp / name),
             *(("--dump", str(tmp / name)) if dump else ("--no-tree",)))
    if r.returncode != 0:
        fail(f"{name}: harness refused to render it:\n{r.stdout}\n{r.stderr}")
        return None, None
    png = tmp / f"{name}-{SIZE}.png"
    if not png.exists():
        fail(f"{name}: no framebuffer at {png}")
        return None, None
    tree = None
    if dump:
        tree = json.loads((tmp / f"{name}-{SIZE}.json").read_text())
    return hashlib.sha256(png.read_bytes()).hexdigest()[:16], tree



# (name, style class, SAME as the bare arc?)
CASES = [
    ("color_default",  {"arc-color": "accent"},        True),
    ("color_changed",  {"arc-color": "danger"},        False),
    ("bg_default",     {"track-color": "surface-3"},         True),
    ("bg_changed",     {"track-color": "accent-container"},  False),
    ("width_hair",     {"arc-width": 2},                   False),
    ("width_tube",     {"arc-width": 20},                  False),
    ("angles_default", {"from": 135, "to": 45}, True),
    ("angles_ring",    {"from": 0, "to": 0},   False),
    ("angles_top",     {"from": 315, "to": 45}, False),
    ("knob_default",   {"arc-knob": True},             True),
    ("knob_off",       {"arc-knob": False},            False),
    ("mode_default",   {"arc-mode": "normal"},         True),
    ("mode_reverse",   {"arc-mode": "reverse"},        False),
    ("mode_symmetric", {"arc-mode": "symmetrical"},    False),
]


def test_paint(tmp):
    base, _ = render(tmp, "baseline", doc())
    if base is None:
        return {}
    seen = {"baseline": base}
    for name, style, same in CASES:
        digest, _ = render(tmp, name, doc(style))
        sendable(tmp, name, doc(style))
        if digest is None:
            continue
        seen[name] = digest
        if same and digest != base:
            fail(f"{name}: {style} is the documented default and must draw "
                 f"the bare arc's framebuffer exactly - it drew {digest} "
                 f"against {base}. Either the default moved or the key is "
                 f"written differently from the way build() seeds it")
        if not same and digest == base:
            fail(f"{name}: {style} drew the bare arc's framebuffer, so the "
                 f"renderer did not read it")
    # @req FMT-24 - a later class wins: a knob a class turns off and the next turns on is the bare arc's.
    later = doc(arc={"class": ["off", "on"]})
    later["classes"] = {"off": {"arc-knob": False}, "on": {"arc-knob": True}}
    digest, _ = render(tmp, "knob_later", later)
    if digest is not None and digest != base:
        fail(f"knob_later: the second class's arc-knob true drew {digest}, not the bare arc's {base}")
    # Two weights of the same stroke are not the same picture, and neither is
    # a ring that starts at the top the same as one that starts at 135.
    for a, b in (("width_hair", "width_tube"), ("angles_ring", "angles_top"),
                 ("mode_reverse", "mode_symmetric")):
        if a in seen and b in seen and seen[a] == seen[b]:
            fail(f"{a} and {b} drew the same framebuffer; one of the two "
                 f"values is not reaching the widget")
    return seen


def arc_and_kids(tree):
    """The arc in a dump, and every widget under it."""
    widgets = tree["widgets"]
    for i, w in enumerate(widgets):
        if w.get("type") != "arc":
            continue
        depth = w["depth"]
        kids = []
        for k in widgets[i + 1:]:
            if k["depth"] <= depth:
                break
            if k["depth"] == depth + 1:
                kids.append(k)
        return w, kids
    return None, []


def centre(w):
    return (w["x"] + w["w"] / 2, w["y"] + w["h"] / 2)


def test_children(tmp):
    """Three rings on one dial, and the outer one where it always was."""
    rings = doc(root_extra={"children": [
        {"type": "arc", "id": "minutes", "width": 120, "height": 120, "value": 25},
        {"type": "arc", "id": "seconds", "width": 80, "height": 80, "value": 55},
    ]})
    _, plain = render(tmp, "children_none", doc(), dump=True)
    _, nested = render(tmp, "children_three", rings, dump=True)
    sendable(tmp, "children_three", rings)
    if plain is None or nested is None:
        return
    bare, no_kids = arc_and_kids(plain)
    outer, kids = arc_and_kids(nested)
    if no_kids:
        fail(f"an arc with no children got {len(no_kids)} anyway")
    if len(kids) != 2:
        fail(f"an arc with two child arcs built {len(kids)}: "
             f"{[k.get('name') for k in kids]}")
        return
    if {k.get("name") for k in kids} != {"minutes", "seconds"}:
        fail(f"the children built are not the document's: "
             f"{[k.get('name') for k in kids]}")
    for k in kids:
        if centre(k) != centre(outer):
            fail(f"child '{k.get('name')}' is centred at {centre(k)} and its "
                 f"arc at {centre(outer)}: concentric is the whole point")
    # Hosting children must not have made the arc a container: a container
    # stretches on the cross axis, and an arc that started doing that would
    # move every arc already on a panel.
    for key in ("x", "y", "w", "h"):
        if bare[key] != outer[key]:
            fail(f"the arc's own {key} moved from {bare[key]} to "
                 f"{outer[key]} when it was given children")


def test_each_is_still_a_containers(tmp):
    """`each` is a container's, KNOWN_KINDS says so, and an arc that started
    reading it would be reading a key its own report calls unread."""
    d = doc(root_extra={"each": {"$": "rooms", "limit": 4},
                        "children": [{"type": "label", "text": "x"}]})
    _, tree = render(tmp, "arc_each", d, dump=True)
    if tree is None:
        return
    _, kids = arc_and_kids(tree)
    if len(kids) != 1:
        fail(f"an arc with `each` built {len(kids)} children; `each` is a "
             f"container's and the arc's report says it is not read here")


GOLDEN = Path(__file__).absolute().parent / "fixtures" / "arc_draw.golden"
SIZES = {"hair": 2, "tube": 20, "half": 80}
# (name, size, style class, value): each stroke path of arc_stroke()
STROKES = [
    ("caps_270", 160, {"from": 135, "to": 45}, 40),
    ("caps_90_right", 160, {"from": 0, "to": 90}, 60),
    ("caps_90_bottom", 160, {"from": 90, "to": 180}, 60),
    ("caps_90_left", 160, {"from": 180, "to": 270}, 60),
    ("caps_90_top", 160, {"from": 270, "to": 0}, 60),
    ("through_zero", 160, {"from": 300, "to": 60}, 50),
    ("over_half", 160, {"from": 200, "to": 100}, 90),
    ("full_ring", 160, {"from": 0, "to": 360}, 40),
    ("hair", 160, {"from": 135, "to": 45, "arc-width": SIZES["hair"]}, 40),
    ("tube", 160, {"from": 135, "to": 45, "arc-width": SIZES["tube"]}, 40),
    ("as_wide_as_radius", 160, {"from": 135, "to": 45, "arc-width": 80}, 40),
    ("wider_than_radius", 160, {"from": 135, "to": 45, "arc-width": 120}, 40),
    ("small_radius_12", 24, {"from": 135, "to": 45, "arc-width": 4}, 40),
    ("small_radius_6", 12, {"from": 135, "to": 45, "arc-width": 3}, 40),
    ("one_degree", 160, {"from": 10, "to": 11}, 100),
    ("empty_value", 160, {"from": 135, "to": 45}, 0),
    ("reverse", 160, {"from": 135, "to": 45, "arc-mode": "reverse"}, 40),
    ("symmetrical", 160, {"from": 135, "to": 45, "arc-mode": "symmetrical"}, 70),
]


def test_stroke(work_directory, write):
    """Every way the stroke is drawn, one framebuffer hash each, equal to the golden's."""
    got = {}
    for name, size, style, value in STROKES:
        document = doc(style, {"width": size, "height": size, "value": value})
        digest, _ = render(work_directory, "stroke_" + name, document)
        if digest is not None:
            got[name] = digest
    if write:
        GOLDEN.write_text("".join(f"{name} {digest}\n" for name, digest in sorted(got.items())))
        return print(f"wrote {GOLDEN}")
    want = dict(line.rsplit(" ", 1) for line in GOLDEN.read_text().splitlines())
    for name, digest in sorted(got.items()):
        if want.get(name) != digest:
            fail(f"stroke {name}: framebuffer {digest}, golden {want.get(name)}")
    for name in sorted(set(want) - set(got)):
        fail(f"stroke {name}: in the golden, not drawn")
    if len(set(got.values())) < len(got) - 1:   # the empty value and a one degree sweep may meet
        fail("stroke: two cases of different strokes drew the same framebuffer")


def main():
    write = os.environ.get("ARC_DRAW_WRITE") == "1"
    with pixelrun.session(__doc__, CARRIER, SIZE) as tmp:
        test_stroke(tmp, write)
        if write:
            return 0
        seen = test_paint(tmp)
        test_children(tmp)
        test_each_is_still_a_containers(tmp)
    print(f"\narc: {len(CASES)} paint case(s), "
          f"{len(set(seen.values()))} distinct framebuffer(s), "
          f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
