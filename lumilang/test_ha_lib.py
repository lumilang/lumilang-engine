#!/usr/bin/env python3
# @req UI-65
"""The HA library's round-face rule, over every component: keys at the 7 mm floor, fewer of them.

    python3 lumilang/test_ha_lib.py

TOUCH.md 1's floor is 7 mm on every panel, a 1.28" or 1.43" round face
included, so a round face shows fewer keys rather than smaller ones:

- the `key` and `seg` classes are never under 7 mm, round or not, and a row of keys keeps
  at least 1 mm between them on a round face;
- a tile shows at most two keys on a round face, counted across its rows; a secondary key is class
  `aux`, hidden on a round face, and its tile's hold emits `more` - the
  entity's sheet, where every key is; the consumer routes it, and every aux
  tile in the gallery has a sheet its `<id>.more` opens;
- a card is that sheet: a row of two or more controls (a key, a segment, anything with an
  `id`) among three or more parts wraps on a round face.

The layout itself is tools/lumilangdump/test_ha_dump.py's; this holds the rule
for a component that no gallery page shows yet.
"""
import json
import re
import sys
from pathlib import Path

HA = Path(__file__).resolve().parent / "lib" / "ha"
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
    """A key and a segment are tap targets: neither under TOUCH.md's 7 mm, on any class, round included."""
    for name, axes in (("key", ("width", "height")), ("seg", ("height",))):
        cls = lib["classes"][name]
        sizes = [cls.get(a) for a in axes]
        for patch in (cls.get("when") or {}).values():
            sizes += [patch.get(a) for a in axes]
        small = [s for s in sizes if s is not None and (mm(s) or 0) < 7]
        if small:
            fail(f"the {name} class is under TOUCH.md's 7 mm floor somewhere: {small}")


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


def check_aux(name, n, root):
    """An aux key hides on a round face, and its tile's hold reaches it: `more`, the entity's sheet."""
    if not round_of(n, "hidden"):
        fail(f"{name}: aux key '{n.get('id')}' shows on a round face")
    hold = (root.get("on") or {}).get("hold")
    if not (isinstance(hold, dict) and hold.get("emit") == "more"):
        fail(f"{name}: aux key '{n.get('id')}' hides with no hold → `more` to reach it")


def check_component(name, d):
    root = d["root"]
    tile = "tile" in classes(root)
    if tile:
        check_tile_keys(name, root)
    for n in nodes(root):
        check_keys(name, n)
        if not tile:
            check_card_row(name, n)
        if "aux" in classes(n):
            check_aux(name, n, root)


def aux_components():
    """The components whose hold marks `more`: a round face hides keys behind it."""
    out = set()
    for f in (HA / "components").glob("*.json"):
        hold = (json.loads(f.read_text())["root"].get("on") or {}).get("hold")
        if isinstance(hold, dict) and hold.get("emit") == "more":
            out.add(f.stem)
    return out


def check_gallery_routes(aux):
    """Every aux tile in the gallery leads somewhere: a layer its `<id>.more` opens - the consumer's job, shown."""
    seen = 0
    for doc_path in sorted((ROOT / "lumilang" / "examples").glob("ha_widgets*/*.lumi.json")):
        doc = json.loads(doc_path.read_text())
        opens = {(layer.get("hidden") or {}).get("$") for layer in doc.get("layers", []) if isinstance(layer, dict)}
        for n in nodes(doc["root"]):
            comp = str(n.get("type", "")).removeprefix("ha.")
            if comp in aux and n.get("id"):
                seen += 1
                if f"{n['id']}.more" not in opens:
                    fail(f"{doc_path.parent.name}: {n['id']} ({comp}) holds `more` into nothing: no layer opens on {n['id']}.more")
    if not seen:
        fail("the gallery shows no tile with an aux key: the route check proves nothing")


def main():
    lib = json.loads((HA / "library.json").read_text())
    if "aux" not in lib["classes"]:
        fail("the library defines no `aux` class")
    check_key_class(lib)
    comps = sorted((HA / "components").glob("*.json"))
    for f in comps:
        check_component(f.stem, json.loads(f.read_text()))
    check_gallery_routes(aux_components())
    print(f"test_ha_lib: {'FAIL' if FAILS else 'ok'} - {len(comps)} components, {len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
