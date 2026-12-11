#!/usr/bin/env python3
"""Generate touch_arbitration.lumi.json - which gesture a stroke belongs to, live.

Left, a register of what the finger did, on panel-local state only; right, a scroller holding a vertical blind
with a tap inside it, a horizontal drag, a plain tap tile and Home Assistant's cover tile (`dimmer`) as
display-fleet-ha 849f838 generates it. panel/test/test_touch_arbitration.mjs drives this document. @req UI-57
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, read  # noqa: E402

TAP = lambda name: {"set": {"taps": calc("taps + 1"), "last": name}}  # noqa: E731


def reading(label, value, nid):
    return {"type": "row", "width": "fill", "gap": "1mm", "children": [
        {"type": "label", "class": "key", "width": "fill", "text": label},
        {"type": "label", "id": nid, "class": "val", "text": value}]}


def bar(nid, axis, key, flag, **size):
    """A drag box writing `key` 0-100 along `axis`; `flag` is 1 while the finger holds it."""
    span = calc(f"{key} * 1%")
    fill = {"width": span, "height": "fill"} if axis == "x" else {"width": "fill", "height": span, "at": {"x": 50, "y": 100}}
    return {"type": "box", "id": nid, "class": "rail", "padding": 0, **size,
            "drag": {axis: {"set": key, "min": 0, "max": 100, "step": 1}, "pressed": flag},
            "children": [{"type": "box", "class": "fill", **fill}]}


BLIND = bar("blind", "y", "blind", "blind_on", width="fill", height="24mm")
BLIND["drag"]["y"]["direction"] = "to-top"
BLIND["children"].append({"type": "button", "id": "stop", "style": {"font": "label", "background-color": "surface-3", "border-radius": "2mm"}, "text": "stop",
                          "width": "14mm", "height": "9mm", "at": {"x": 50, "y": 50}, "on": {"tap": TAP("stop")}})

# display-fleet-ha's `dimmer` component (tiles.py `_dimmer()`): its one-node classes inlined, the chip untoned.
DIMMER = {
    "params": {"name": None, "icon": None, "lines": 1, "lo": 0, "hi": 100, "step": 1, "fill": "fill"},
    "root": {"type": "col", "gap": "2mm", "style": {"background-color": "surface-1", "border-radius": "2.5mm", "padding": "1.5mm", "while": [{"state": "pressed", "background-color": "surface-2"}]}, "children": [
        {"type": "row", "gap": "2mm", "align": "center", "width": "fill", "id": "head", "style": {"border-radius": "2mm", "while": [{"state": "pressed", "background-color": "surface-2"}]},
         "checked": read("on", eq=1), "on": {"tap": "tap"}, "children": [
             {"type": "col", "style": {"background-color": "surface-2", "border-radius": "3.75mm", "width": "7.5mm", "height": "7.5mm"}, "justify": "center", "align": "center",
              "children": [{"type": "label", "style": {"font": "icon", "color": "muted"}, "text": {"param": "icon"}}]},
             {"type": "col", "width": "fill", "justify": "center", "gap": "0.5mm", "children": [
                 {"type": "label", "style": {"font": "label", "color": "fg"}, "width": "fill", "max-lines": {"param": "lines"},
                  "text-overflow": "ellipsis", "text": {"param": "name"}},
                 {"type": "label", "style": {"font": "label", "color": "muted"}, "width": "fill", "text": read("txt")}]}]},
        {"type": "box", "id": "lvl", "class": "rail", "width": "fill", "height": "9mm",
         "drag": {"x": {"set": "lvl", "min": {"param": "lo"}, "max": {"param": "hi"}, "step": {"param": "step"}}},
         "on": {"drag-end": "lvl"},
         "children": [{"type": "box", "class": {"param": "fill"}, "height": "fill",
                       "width": calc("(lvl - lo) * 100 / (hi - lo) * 1%")}]}]},
}

CLASSES = {
    "key": {"font": "caption", "color": "muted"},
    "val": {"font": "label", "color": "fg"},
    "plain": {"background-color": "surface-1", "border-radius": "2mm", "padding": "1.5mm", "width": "fill",
              "height": "12mm"},
    "rail": {"background-color": "surface-2", "border-radius": "2mm"},
    "fill": {"background-color": "accent", "border-radius": "2mm"},
}

def PLAIN(i):  # noqa: N802
    return {"type": "box", "id": f"plain{i}", "class": "plain", "children": [{"type": "label", "text": "plain content"}]}


REGISTER = {"type": "col", "id": "register", "style": {"background-color": "surface-1", "border-radius": "2mm", "padding": "1.5mm", "gap": "1mm"}, "width": "40%", "height": "fill", "children": [
    {"type": "label", "style": {"font": "label", "color": "fg"}, "text": "Touch register"},
    reading("taps", read("taps"), "r_taps"),
    reading("last tap", read("last"), "r_last"),
    reading("blind", read("blind"), "r_blind"),
    reading("slider", read("h"), "r_h"),
    reading("cover", read("cov.lvl"), "r_cov"),
    reading("blind held", read("blind_on"), "r_bon"),
    reading("slider held", read("h_on"), "r_hon"),
    {"type": "label", "style": {"font": "caption", "color": "muted"}, "width": "fill", "max-lines": 2, "text": "scroll offset: not in state"},
]}

PAGE = {"type": "col", "id": "page", "scroll": "y", "width": "fill", "height": "fill", "gap": "2mm", "children": [
    BLIND,
    bar("hdrag", "x", "h", "h_on", width="fill", height="9mm"),
    {"type": "box", "id": "tile", "class": "plain", "on": {"tap": TAP("tile")},
     "children": [{"type": "label", "text": "tap tile"}]},
    PLAIN(0),
    {"type": "dimmer", "id": "cov", "name": "Living blind", "icon": "^"},
    PLAIN(1),
    PLAIN(2),
]}

DOC = {"lumilang": 1, "id": "touch_arbitration", "classes": CLASSES, "components": {"dimmer": DIMMER},
       "root": {"type": "row", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
                "children": [REGISTER, PAGE]}}
STATE = {"taps": 0, "last": "-", "blind": 40, "h": 30, "blind_on": 0, "h_on": 0,
         "cov.lvl": 60, "cov.on": 1, "cov.txt": "Open · 60 %"}

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: DOC, STATE))
