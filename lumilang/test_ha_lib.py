#!/usr/bin/env python3
# @req UI-65
"""The HA library's round-face rule, over every component: keys at 7 mm, fewer of them.

    python3 lumilang/test_ha_lib.py

TOUCH.md 1's floor is 6 mm on every panel, and a target under 7 mm needs a clear 7 mm
square that 1 mm between keys does not give, so the library's keys stay 7 mm and a round
face shows fewer keys rather than smaller ones:

- the `key` and `seg` classes are never under 7 mm, round or not, and a row of keys keeps
  at least 1 mm between them on a round face;
- a tile shows at most two keys on a round face, counted across its rows; a secondary key is class
  `aux`, hidden on a round face, and a tap on its tile's head (icon and name) opens
  the entity's sheet, where every key is: it emits `more`, or `nav`s to a card; the
  consumer routes `more`, and every such tile in the gallery has a sheet its `<id>.more` opens;
- no touch target holds another (TOUCH.md 2): a node with an `on` has none below it, in a
  component or a gallery page, so a press between a card's keys operates nothing;
- every target is one of README's four kinds, with that kind's press look: a key or segment
  (`surface-3`), a surface - a tile, a head, a picker row (`surface-2`), an icon circle (its
  glyph at 90 %), or a slider; a label or an image is never one;
- every slider is one model: one axis writing its key live, snapped to `step`, one verb on
  release, a 7 mm cross size, and the same thumb - 1.5 mm of `fg`, `accent` while dragging;
- a card is that sheet: a row of two or more controls (a key, a segment, anything with an
  `id`) among three or more parts wraps on a round face.

The layout itself is tools/lumilangdump/test_ha_dump.py's; this holds the rule
for a component that no gallery page shows yet.
"""
import json
import re
import sys
from pathlib import Path

HA = Path(__file__).absolute().parent / "lib" / "ha"
ROOT = HA.parent.parent.parent
FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def classes(n):
    k = n.get("class")
    return [k] if isinstance(k, str) else [x for x in (k or []) if isinstance(x, str)]


def nodes(n):
    yield n
    for k in n.get("children", []):
        yield from nodes(k)


def mm(v):
    m = re.fullmatch(r"(\d+(?:\.\d+)?)mm", v) if isinstance(v, str) else None
    return float(m.group(1)) if m else None


def hidden_on_round(n):
    """A node a round face does not show: hidden itself, or by the `round` or `compact` class (a round face is both)."""
    w = n.get("when") or {}
    return any((w.get(c) or {}).get("hidden") is True for c in ("round", "compact")) or \
        (n.get("hidden") is True and (w.get("round") or {}).get("hidden") is not False)


def check_key_class(lib):
    """A key and a segment are tap targets: neither under 7 mm, TOUCH.md's clear square, on any class, round included."""
    for name, axes in (("key", ("width", "height")), ("seg", ("height",))):
        cls = lib["classes"][name]
        sizes = [cls.get(a) for a in axes]
        for patch in (cls.get("when") or {}).values():
            sizes += [patch.get(a) for a in axes]
        small = [s for s in sizes if s is not None and (mm(s) or 0) < 7]
        if small:
            fail(f"the {name} class is under TOUCH.md's 7 mm square somewhere: {small}")


def round_of(n, key, default=None):
    return ((n.get("when") or {}).get("round") or {}).get(key, default)


def check_keys(name, n):
    """A row of keys 1 mm apart on a round face."""
    keys = [k for k in n.get("children", []) if "key" in classes(k)]
    gap = round_of(n, "gap", n.get("gap"))
    if len(keys) >= 2 and gap is not None and (mm(gap) or 0) < 1:
        fail(f"{name}: a row of keys is {gap} apart on a round face, under 1 mm")


def shown_keys(n):
    """The keys a round face shows anywhere in `n`: a hidden node hides its subtree."""
    if hidden_on_round(n):
        return []
    own = [n] if "key" in classes(n) else []
    return own + [k for c in n.get("children", []) for k in shown_keys(c)]


def check_tile_keys(name, root):
    """A tile shows two keys at most on a round face, however many rows hold them."""
    shown = shown_keys(root)
    if len(shown) > 2:
        fail(f"{name}: a tile shows {len(shown)} keys on a round face ({[k.get('id') for k in shown]}), two at most")


def check_card_row(name, n):
    """A card's row of two or more controls among three or more parts wraps on a round face."""
    parts = [k for k in n.get("children", []) if k.get("type") != "repeat" and not hidden_on_round(k)]
    controls = [k for k in parts if {"key", "seg"} & set(classes(k)) or "id" in k]
    crowded = n.get("type") == "row" and "columns" not in n and len(parts) >= 3 and len(controls) >= 2
    if crowded and round_of(n, "wrap") is not True:
        fail(f"{name}: a card's row of {len(controls)} controls among {len(parts)} parts neither fits nor wraps "
             "on a round face")


def acts(n):
    """A touch target: anything with an `on` (a tap, a hold, a drag, or a parameter naming one)."""
    return bool(n.get("on"))


def opens_sheet(n):
    """A tap that opens the entity's sheet: it emits `more`, or it navigates to the entity's card."""
    tap = (n.get("on") or {}).get("tap")
    return isinstance(tap, dict) and (tap.get("emit") == "more" or "nav" in tap)


def targets(root):
    return (n for n in nodes(root) if acts(n))


def label(n):
    return n.get("id") or n.get("type")


def check_nested(name, root, inner=acts):
    """No touch target holds another: the outer one would take every press between the inner ones."""
    for n in targets(root):
        held = [label(k) for c in n.get("children", []) for k in nodes(c) if inner(k)]
        if held:
            fail(f"{name}: '{label(n)}' is a touch target holding {held}")


THUMB = {"background-color": "fg", "border-radius": "0.75mm", "while": [{"state": "dragging", "background-color": "accent"}]}


def press_looks(n, lib):
    """Every `pressed` entry that reaches `n`: its classes' first, then its own and its style's."""
    own = [*(n.get("while") or []), *((n.get("style") or {}).get("while") or [])]
    looks = [*(e for c in classes(n) for e in lib["classes"].get(c, {}).get("while", [])), *own]
    return [e for e in looks if e.get("state") == "pressed"]


def target_kind(n, lib):
    """Which of the four kinds a node with an `on` is, by the look a press gives it, or None."""
    if "drag" in n:
        return "slider"
    grounds = {look.get("background-color") for look in press_looks(n, lib)}
    if n.get("type") in ("row", "box") and grounds == {"surface-3"} and {"key", "seg"} & set(classes(n)):
        return "key"
    if n.get("type") in ("row", "box") and grounds == {"surface-2"}:
        return "surface"
    if "ico" in classes(n) and any(e.get("scale") == 90 for k in nodes(n) for e in press_looks(k, lib)):
        return "icon"
    return None


def check_targets(name, root, lib):
    """Every touch target is one of the four kinds, so the same action draws the same press."""
    for n in (t for t in targets(root) if not target_kind(t, lib)):
        fail(f"{name}: '{label(n)}' takes a finger but is no key, surface, icon or slider")


def slider_axis(n):
    """The one axis a slider drags, when it drags one with set, min, max and step, else None."""
    axes = n["drag"]
    axis, spec = next(iter(axes.items())) if len(axes) == 1 else (None, {})
    return axis if axis in ("x", "y") and {"set", "min", "max", "step"} <= set(spec) else None


def check_slider(name, n):
    """A slider: one axis, live and snapped, one verb on release, 7 mm across, the shared thumb."""
    axis = slider_axis(n)
    if not axis:
        fail(f"{name}: slider '{n.get('id')}' does not drag one axis with set, min, max and step")
        return
    if set(n.get("on") or {}) != {"drag-end"}:
        fail(f"{name}: slider '{n.get('id')}' acts on {sorted(n.get('on') or {})}, not once on release")
    across = n.get("height" if axis == "x" else "width")
    if across != "fill" and (mm(across) or 0) < 7:
        fail(f"{name}: slider '{n.get('id')}' is {across} across, under 7 mm")
    along = "width" if axis == "x" else "height"
    if sum(k.get(along) == "1.5mm" and k.get("style") == THUMB for k in n.get("children", [])) != 1:
        fail(f"{name}: slider '{n.get('id')}' has no shared thumb (1.5 mm of fg, accent while dragging)")


def check_aux(name, n, root):
    """An aux key hides on a round face, and a tap on its tile's head reaches it: the entity's sheet."""
    if not round_of(n, "hidden"):
        fail(f"{name}: aux key '{n.get('id')}' shows on a round face")
    if not any(opens_sheet(k) for k in nodes(root)):
        fail(f"{name}: aux key '{n.get('id')}' hides with no tap to the entity's sheet to reach it")


def check_component(name, d, lib):
    root = d["root"]
    check_nested(name, root)
    check_targets(name, root, lib)
    tile = "tile" in classes(root)
    if tile:
        check_tile_keys(name, root)
    for n in nodes(root):
        if "drag" in n:
            check_slider(name, n)
        check_keys(name, n)
        if not tile:
            check_card_row(name, n)
        if "aux" in classes(n):
            check_aux(name, n, root)


def components():
    return {f.stem: json.loads(f.read_text()) for f in sorted((HA / "components").glob("*.json"))}


def emits_more(d):
    """A component some action of which emits `more`: the gallery answers it with a sheet."""
    return any(isinstance(a, dict) and a.get("emit") == "more" for n in nodes(d["root"]) for a in (n.get("on") or {}).values())


def comp_of(n):
    """The library component an instance names, `ha.tile` -> `tile`."""
    return str(n.get("type", "")).removeprefix("ha.")


def gallery():
    """(page name, document) for every HA gallery page."""
    for doc_path in sorted((ROOT / "lumilang" / "examples").glob("ha_widgets*/*.lumi.json")):
        yield doc_path.parent.name, json.loads(doc_path.read_text())


def check_gallery_nesting(comps):
    """No page puts a touch target around an instance that holds one."""
    acting = {name for name, d in comps.items() if any(map(acts, nodes(d["root"])))}
    inner = lambda n: acts(n) or comp_of(n) in acting
    for page, doc in gallery():
        sheets = [layer["root"] for layer in doc.get("layers") or ()]
        check_nested(page, {"children": [doc["root"], *sheets]}, inner)   # a page and its layers, under no target


def check_gallery_routes(aux):
    """Every aux tile in the gallery leads somewhere: a layer its `<id>.more` opens - the consumer's job, shown."""
    seen = 0
    for page, doc in gallery():
        opens = {m[1] for layer in doc.get("layers", []) if isinstance(layer, dict)
                 if (m := re.match(r"\{([\w.]+)", layer.get("hidden") or ""))}
        for n in (k for k in nodes(doc["root"]) if comp_of(k) in aux and k.get("id")):
            seen += 1
            if f"{n['id']}.more" not in opens:
                fail(f"{page}: {n['id']} ({comp_of(n)}) opens `more` into nothing: no layer opens on {n['id']}.more")
    if not seen:
        fail("the gallery shows no tile with an aux key: the route check proves nothing")


def main():
    lib = json.loads((HA / "library.json").read_text())
    if "aux" not in lib["classes"]:
        fail("the library defines no `aux` class")
    check_key_class(lib)
    comps = components()
    for name, d in comps.items():
        check_component(name, d, lib)
    check_gallery_nesting(comps)
    check_gallery_routes({name for name, d in comps.items() if emits_more(d)})
    print(f"test_ha_lib: {'FAIL' if FAILS else 'ok'} - {len(comps)} components, {len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
