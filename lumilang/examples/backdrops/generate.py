#!/usr/bin/env python3
"""Generate backdrops.lumi.json and one backdrops-<recipe>.lumi.json per recipe of _surfaces.py. @req UI-131

The glass wall is the main document; every other recipe is the same reading card over a different backdrop, so the
renders differ in the backdrop alone. `--check` also holds each recipe to the library's rules: theme tokens only, the
static part under one `cache` box, and a row in lumilang/BACKDROPS.md and in NOTES.md.
"""
import json
import pathlib
import re
import sys

sys.path.append(str(pathlib.Path(__file__).resolve().parent.parent))
import _common  # noqa: E402
import _surfaces  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[3]
STATE = {"living": "21.5°", "kitchen": "19.0°"}
RECIPES = {
    "glass": _surfaces.glass_wall,
    "guilloche": _surfaces.guilloche,
    "cotes": _surfaces.cotes,
    "perforation": _surfaces.dot_grid,
    "checker": lambda: _surfaces.dot_grid("checker"),
    "halftone": lambda: _surfaces.dot_grid("halftone"),
    "vignette": _surfaces.vignette,
    "bezel": _surfaces.machined_bezel,
    "sunray": _surfaces.sunray,
    "hatch": _surfaces.hatch,
    "blank": _surfaces.blank,
}


INK = ("halftone", "hatch")   # full-strength ink under the card: it needs a more opaque one to keep its text legible


def build(name):
    recipe = RECIPES[name]()
    if name == "glass":
        cards = [_surfaces.reading_card(50, 34, 62, 22, "Living room", "living", opacity=75, frosted=True),
                 _surfaces.reading_card(50, 66, 62, 22, "Kitchen", "kitchen", opacity=75, frosted=True)]
    else:
        cards = [_surfaces.reading_card(50, 50, 62, 26, "Living room", "living", opacity=95 if name in INK else 85)]
    doc = _surfaces.document(name, recipe, *cards)
    return _common.tidy(doc) if doc.get("classes") else doc


def check_rules():
    """The library's rules, held on every recipe: tokens only, one cache box, a row in the guide and the notes."""
    guide = (ROOT / "lumilang" / "BACKDROPS.md").read_text()
    notes = (pathlib.Path(__file__).resolve().parent / "NOTES.md").read_text()
    for name in RECIPES:
        text = json.dumps(build(name))
        if re.search(r'"#[0-9a-fA-F]{3,8}"', text):
            sys.exit(f"{name}: a hex colour; name a theme token")
        if name != "blank" and text.count('"cache": true') != 1:
            sys.exit(f"{name}: the static part belongs under exactly one cache box")
        for page in (guide, notes):
            if f"| `{name}` |" not in page:
                sys.exit(f"{name}: no `{name}` row in lumilang/BACKDROPS.md and NOTES.md")


if __name__ == "__main__":
    if "--check" in sys.argv:
        check_rules()
    sys.exit(_common.main(__file__, lambda: build("glass"), STATE,
                          docs={name: (lambda recipe=name: build(recipe)) for name in RECIPES if name != "glass"}))
