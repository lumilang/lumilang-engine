#!/usr/bin/env python3
"""Generate system_monitor.lumi.json - the panel's own health, the way a task manager shows a computer's.

Every figure is a global the panel's firmware feeds (g.sys.*, UI-164), never screen state: the document declares each
key with the default it shows where the firmware has none, and the panel samples the keys only while a document on the
glass declares one.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

INTERNAL_FULL = 327_680  # bytes: the internal bar's full scale, about an esp32s3's internal RAM
PSRAM_FULL = 8_388_608   # bytes: an 8 MB part
TREND_SAMPLES = 30       # one a second: the last half minute
NO_SENSOR = -40          # the contract's floor: no die reads it indoors, so it stands for a chip without a sensor

# What a renderer with no firmware shows: a running panel's figures for memory, none for PSRAM and the sensor.
GLOBALS = {"g.sys.heap": 142_336, "g.sys.heap_min": 98_304, "g.sys.block": 65_536, "g.sys.psram": 0,
           "g.sys.temp": NO_SENSOR, "g.sys.cpu": 12}


def kib(key):
    return f"{{fixed({key} / 1024, 0)}}"


def heading(text):
    return {"type": "label", "class": "heading", "text": text}


def figure_row(name, *figures):
    """A name on the left and its figures on the right; a figure is (id, text, widest text, hidden or None)."""
    labels = [{"type": "label", "id": figure_id, "class": "figure", "text": text, "reserve": widest,
               **({"hidden": hidden} if hidden else {})} for figure_id, text, widest, hidden in figures]
    return {"type": "row", "width": "fill", "justify": "space-between", "align": "center",
            "children": [{"type": "label", "class": "muted", "text": name}, *labels]}


def card(share, *children, tall=True):
    """A panel of the screen: `share` of its row's width and as tall as the row, or of its column's height and as wide."""
    return {"type": "col", "grow": share, **({"height": "fill"} if tall else {"width": "fill"}), "gap": "0.6mm",
            "align": "start", "class": "card", "children": list(children)}


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "system_monitor",
        "globals": GLOBALS,
        "classes": {
            "card": {"background-color": "surface-1", "border-radius": "1.5mm", "padding": "1.2mm"},
            "heading": {"font": "label", "color": "fg"},
            "muted": {"font": "label", "color": "muted"},
            "figure": {"font": "label", "color": "fg"},
        },
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1mm",
            "children": [
                {"type": "row", "width": "fill", "justify": "space-between", "align": "center", "children": [
                    {"type": "label", "id": "title", "style": {"font": "title", "color": "fg"}, "text": "System"},
                    {"type": "row", "gap": "1mm", "align": "center", "children": [
                        {"type": "label", "class": "muted", "text": "Chip"},
                        {"type": "label", "id": "temp", "class": "figure", "text": "{g.sys.temp} °C", "reserve": "-88 °C",
                         "hidden": f"{{g.sys.temp <= {NO_SENSOR}}}"},
                        {"type": "label", "id": "temp_none", "class": "figure", "text": "no sensor", "reserve": "no sensor",
                         "hidden": f"{{g.sys.temp > {NO_SENSOR}}}"},
                    ]},
                ]},
                {"type": "row", "width": "fill", "height": "fill", "grow": 1, "gap": "1mm", "children": [
                    card(
                        3, heading("Free memory"),
                        figure_row("Internal", ("heap", f"{kib('g.sys.heap')} KB", "888 KB", None)),
                        {"type": "bar", "id": "heap_bar", "width": "fill", "height": 10,
                         "value": {"$": "g.sys.heap", "min": 0, "max": INTERNAL_FULL}},
                        figure_row("Lowest", ("heap_min", f"{kib('g.sys.heap_min')} KB", "888 KB", None)),
                        figure_row("Largest block", ("block", f"{kib('g.sys.block')} KB", "888 KB", None)),
                        figure_row("PSRAM", ("psram", "{fixed(g.sys.psram / 1048576, 1)} MB", "88.8 MB",
                                             "{g.sys.psram == 0}"),
                                   ("psram_none", "none", "none", "{g.sys.psram > 0}")),
                        {"type": "bar", "id": "psram_bar", "width": "fill", "height": 10,
                         "value": {"$": "g.sys.psram", "min": 0, "max": PSRAM_FULL}},
                    ),
                    {"type": "col", "grow": 2, "height": "fill", "gap": "1mm", "children": [
                        card(1, heading("Internal, 30 s"),
                             {"type": "line", "id": "heap_trend", "width": "fill", "grow": 1,
                              "poc-trend": {"value": {"$": "g.sys.heap"}, "count": TREND_SAMPLES, "min": 0,
                                            "max": INTERNAL_FULL}}, tall=False),
                        card(0, heading("Load"), figure_row("Cores", ("cpu", "{g.sys.cpu} %", "100 %", None)),
                             {"type": "bar", "id": "cpu_bar", "width": "fill", "height": 10,
                              "value": {"$": "g.sys.cpu", "min": 0, "max": 100}}, tall=False),
                    ]},
                ]},
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, {}))
