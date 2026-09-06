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
               rather than promised: `arc_color: accent` is `accent` because
               that is what build() has always hard-wired into
               LV_PART_INDICATOR, and if somebody changes one of them this
               fails and names which.
    DIFFERENT  a class stating something else must NOT draw the same
               framebuffer. This is what "the renderer reads this key" means.

Run against the renderer before UI-26 landed, every DIFFERENT case fails
(the key is unknown, counted in `ignored_props`, and the pixels do not move)
and every SAME case passes for the wrong reason. That is the red this suite
was written to produce.

`arc_w` has no SAME case: its default is `lv_theme_default`'s, which no
document can state and no number here should hard-code.

## Children

The last section is not about paint. An arc that hosts children is what makes
hours, minutes and seconds three rings on one dial instead of five bordered
boxes per ring, and what it has to prove is that the children are BUILT, are
CONCENTRIC with the arc, and that the arc's own geometry did not move when it
learned to have them. It reads the tree dump for that, because those are
positions and not colours.

## What it costs

Tier 2: LVGL and a compiler, so a tinylab or CI's host suite. One harness
start per case, ~15 renders.

    python3 lumilang/test_arc.py
    python3 lumilang/test_arc.py --keep DIR    # leave the PNGs to look at
"""
import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
HARNESS = ROOT / "plugin" / "host" / "harness.py"
MANIFEST = HERE / "manifest.example.json"
LUMILANGCHECK = HERE / "lumilangcheck.py"

# The same carrier `test_layout.py` uses and for the same reason: `--doc`
# replaces the document, so the plugin only supplies a set for plugc to
# resolve and contributes nothing to the tree.
CARRIER = "clock-face"
SIZE = "320x240"

FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def doc(style=None, arc=None, root_extra=None):
    """One centred arc at 40 of 100, optionally carrying one style class."""
    node = {"t": "arc", "id": "dial", "w": 160, "h": 160, "value": 40}
    if style is not None:
        node["s"] = "probe"
    if arc:
        node.update(arc)
    d = {"lumilang": 1, "id": "arc_probe",
         "root": {"t": "col", "align": "center", "justify": "center",
                  "children": [node]}}
    if style is not None:
        d["styles"] = {"probe": style}
    if root_extra:
        d["root"]["children"][0].update(root_extra)
    return d


def render(tmp, name, document, dump=False):
    """Draw one document and return the framebuffer's digest (and its dump)."""
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document, indent=1))
    args = [sys.executable, str(HARNESS), "render", CARRIER,
            "--doc", str(src), "--size", SIZE,
            "--png", str(tmp / name)]
    if not dump:
        args.append("--no-tree")
    else:
        args += ["--dump", str(tmp / name)]
    r = subprocess.run(args, capture_output=True, text=True)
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


def sendable(tmp, name, document):
    """lumilangcheck must accept it too: a property the renderer reads and the
    validator refuses is a feature nobody can use, which is the other half of
    the failure `test_lumilang.py` was written for."""
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document, indent=1))
    r = subprocess.run([sys.executable, str(LUMILANGCHECK), str(src),
                        "--manifest", str(MANIFEST)],
                       capture_output=True, text=True)
    if r.returncode == 2:
        return          # no jsonschema here; test_lumilang.py owns that case
    if r.returncode != 0:
        fail(f"{name}: lumilangcheck refused a document the renderer draws:\n"
             f"{r.stdout}")


# (name, style class, SAME as the bare arc?)
CASES = [
    ("color_default",  {"arc_color": "accent"},        True),
    ("color_changed",  {"arc_color": "danger"},        False),
    ("bg_default",     {"arc_bg": "surface3"},         True),
    ("bg_changed",     {"arc_bg": "accent_container"},  False),
    ("width_hair",     {"arc_w": 2},                   False),
    ("width_tube",     {"arc_w": 20},                  False),
    ("angles_default", {"arc_from": 135, "arc_to": 45}, True),
    ("angles_ring",    {"arc_from": 0, "arc_to": 0},   False),
    ("angles_top",     {"arc_from": 315, "arc_to": 45}, False),
    ("knob_default",   {"arc_knob": True},             True),
    ("knob_off",       {"arc_knob": False},            False),
    ("mode_default",   {"arc_mode": "normal"},         True),
    ("mode_reverse",   {"arc_mode": "reverse"},        False),
    ("mode_symmetric", {"arc_mode": "symmetrical"},    False),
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
        {"t": "arc", "id": "minutes", "w": 120, "h": 120, "value": 25},
        {"t": "arc", "id": "seconds", "w": 80, "h": 80, "value": 55},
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
    d = doc(root_extra={"each": {"$": "rooms", "max": 4},
                        "children": [{"t": "label", "text": "x"}]})
    src = tmp / "arc_each.state.json"
    src.write_text(json.dumps({"rooms": [{"n": 1}, {"n": 2}, {"n": 3}]}))
    _, tree = render(tmp, "arc_each", d, dump=True)
    if tree is None:
        return
    _, kids = arc_and_kids(tree)
    if len(kids) != 1:
        fail(f"an arc with `each` built {len(kids)} children; `each` is a "
             f"container's and the arc's report says it is not read here")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--keep", help="write the renders here instead of a "
                                   "temporary directory")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(a.keep) if a.keep else Path(td)
        tmp.mkdir(parents=True, exist_ok=True)
        seen = test_paint(tmp)
        test_children(tmp)
        test_each_is_still_a_containers(tmp)
        if a.keep:
            print(f"renders in {tmp}")
    print(f"\narc: {len(CASES)} paint case(s), "
          f"{len(set(seen.values()))} distinct framebuffer(s), "
          f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
