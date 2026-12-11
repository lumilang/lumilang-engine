#!/usr/bin/env python3
"""Generate widget_drag_surfaces.lumi.json: a slider, an arc and an X/Y pad, plain nodes with no step boxes.

A widget gives the engine a press and no drag, so the Android app lays dense tap areas over each of them, 3.5 mm
apart, and each tap sets the value at its position. The document says nothing about it. @req DEV-66
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402


def build_doc():
    return {
        "lumilang": 1,
        "id": "widget_drag_surfaces",
        "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1.2mm", "gap": "2mm", "children": [
            {"type": "slider", "id": "level", "width": "fill", "height": "5mm",
             "value": {"$": "level", "min": 0, "max": 100}, "on": {"change": "level.set"}},
            {"type": "row", "width": "fill", "grow": 1, "gap": "3mm", "align": "center", "children": [
                {"type": "arc", "id": "warmth", "width": "30mm", "height": "30mm",
                 "value": {"$": "warmth", "min": 0, "max": 100}, "on": {"change": "warmth.set"}},
                {"type": "col", "gap": "1mm", "children": [
                    {"type": "box", "id": "position", "style": {"background-color": "surface-2", "border-radius": "2mm"}, "width": "15mm", "height": "15mm",
                     "drag": {"x": {"set": "pad_x", "min": 0, "max": 100}, "y": {"set": "pad_y", "min": 0, "max": 100}},
                     "on": {"drag-end": "position.set"}, "children": [
                        {"type": "box", "style": {"background-color": "accent", "border-radius": "50mm"},
                         "width": "2.5mm", "height": "2.5mm", "at": {"x": "{pad_x}", "y": "{pad_y}"}}]},
                    {"type": "label", "style": {"font": "caption", "color": "muted"}, "text": "{fixed(pad_x, 0)} / {fixed(pad_y, 0)}"}]}]}]},
    }


STATE = {"level": 60, "warmth": 40, "pad_x": 50, "pad_y": 50}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
