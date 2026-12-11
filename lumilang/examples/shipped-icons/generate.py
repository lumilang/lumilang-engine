#!/usr/bin/env python3
"""Generate shipped-icons.lumi.json - Material Design icons that are not among the panel's built-in `mdi:` set, shipped inside
the document as `path` children on their 24-unit `view` (UI-168): five icons at 14 mm and again at 6 mm, one `d` each, drawn
from the record every time, nothing held between draws.

The `d` strings are what `lumilang-icons shape <name>` writes (lumilang-tools packages/lumilang-icons, version 7.4.47+1).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

VIEW = [0, 0, 24, 24]   # the grid Material Design Icons are drawn on
ICONS = {
    "bike": (
        "M5 20.5C3.067 20.5 1.5 18.933 1.5 17 1.5 15.067 3.067 13.5 5 13.5 6.933 13.5 8.5 15.067 8.5 17 8.5 "
        "18.933 6.933 20.5 5 20.5M5 12C2.239 12 0 14.239 0 17 0 19.761 2.239 22 5 22 7.761 22 10 19.761 10 17 "
        "10 14.239 7.761 12 5 12M14.8 10L19 10 19 8.2 15.8 8.2 13.86 4.93C13.57 4.43 13 4.1 12.4 4.1 11.93 "
        "4.1 11.5 4.29 11.2 4.6L7.5 8.29C7.19 8.6 7 9 7 9.5 7 10.13 7.33 10.66 7.85 10.97L11.2 13 11.2 18 13 "
        "18 13 11.5 10.75 9.85 13.07 7.5M19 20.5C17.067 20.5 15.5 18.933 15.5 17 15.5 15.067 17.067 13.5 19 "
        "13.5 20.933 13.5 22.5 15.067 22.5 17 22.5 18.933 20.933 20.5 19 20.5M19 12C16.239 12 14 14.239 14 17 "
        "14 19.761 16.239 22 19 22 21.761 22 24 19.761 24 17 24 14.239 21.761 12 19 12M16 4.8C17 4.8 17.8 4 "
        "17.8 3 17.8 2 17 1.2 16 1.2 15 1.2 14.2 2 14.2 3 14.2 4 15 4.8 16 4.8Z"),
    "garage-variant": (
        "M22 9L22 20 20 20 20 11 4 11 4 20 2 20 2 9 12 5 22 9M19 12L5 12 5 14 19 14 19 12M19 18L5 18 5 20 19 "
        "20 19 18M19 15L5 15 5 17 19 17 19 15Z"),
    "cactus": (
        "M14 16L14 21 10 21 10 18 9 18C7.343 18 6 16.657 6 15L6 12C6 11.448 6.448 11 7 11 7.552 11 8 11.448 8 "
        "12L8 15C8 15.56 8.45 16 9 16L10 16 10 6C10 4.895 10.895 4 12 4 13.105 4 14 4.895 14 6L14 14 15 "
        "14C15.552 14 16 13.552 16 13L16 11C16 10.448 16.448 10 17 10 17.552 10 18 10.448 18 11L18 13C18 "
        "14.657 16.657 16 15 16L14 16Z"),
    "washing-machine": (
        "M14.83 11.17C16.39 12.73 16.39 15.27 14.83 16.83 13.27 18.39 10.73 18.39 9.17 16.83L14.83 11.17M6 "
        "2L18 2C19.105 2 20 2.895 20 4L20 20C20 21.105 19.105 22 18 22L6 22C4.895 22 4 21.105 4 20L4 4C4 "
        "2.895 4.895 2 6 2M7 4C6.448 4 6 4.448 6 5 6 5.552 6.448 6 7 6 7.552 6 8 5.552 8 5 8 4.448 7.552 4 7 "
        "4M10 4C9.448 4 9 4.448 9 5 9 5.552 9.448 6 10 6 10.552 6 11 5.552 11 5 11 4.448 10.552 4 10 4M12 "
        "8C8.686 8 6 10.686 6 14 6 17.314 8.686 20 12 20 15.314 20 18 17.314 18 14 18 10.686 15.314 8 12 8Z"),
    "solar-panel": (
        "M4 2L20 2C21.105 2 22 2.895 22 4L22 14C22 15.105 21.105 16 20 16L15 16 15 20 18 20 18 22 13 22 13 16 "
        "11 16 11 22 6 22 6 20 9 20 9 16 4 16C2.895 16 2 15.105 2 14L2 4C2 2.895 2.895 2 4 2M4 4L4 8 11 8 11 "
        "4 4 4M4 14L11 14 11 10 4 10 4 14M20 14L20 10 13 10 13 14 20 14M20 4L13 4 13 8 20 8 20 4Z"),
}
NAMES = list(ICONS)


def icon(name, size, at):
    """`name`'s outline on the 24-unit grid, `size` a side, centred at `at` percent of the group."""
    return {"type": "path", "class": "ink", "width": size, "height": size, "at": at, "view": VIEW, "d": ICONS[name]}


def build_doc():
    columns = [10 + 20 * index for index in range(len(NAMES))]
    return {
        "lumilang": 1,
        "id": "shipped_icons",
        "classes": {"ink": {"fill-color": "accent"}},
        "root": {"type": "col", "width": "fill", "height": "fill", "align": "center", "justify": "center", "gap": "2mm", "children": [
            {"type": "shapes", "width": "fill", "height": "34mm", "children":
                [icon(name, "14mm", [columns[index], 35]) for index, name in enumerate(NAMES)]
                + [icon(name, "6mm", [columns[index], 80]) for index, name in enumerate(NAMES)]},
            {"type": "label", "style": {"font": "caption", "color": "muted"}, "text": "icons the panel does not carry, shipped in the document"}]},
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
