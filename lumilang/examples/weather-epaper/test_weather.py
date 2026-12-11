#!/usr/bin/env python3
"""weather-epaper on the two e-paper boards with the keyed board's system bar: nothing clipped, the axis true.

    python3 lumilang/examples/weather-epaper/test_weather.py     # needs python3 lumilang/render_harness/build.py

Every state fixture, TRMNL OG 800x480 @125 dpi and NM-EPD-420 400x300 @119 dpi, hearth-light mono, `--nav buttons`
(a board with keys gets the bar, which takes 38-40 px; render_harness draws none, so its PNG hid the clipping the glass
showed). Each visible label lies inside every ancestor's box and 4 px inside the screen above the bar; no label
overlaps another or the chart's track; inside the day slot every label clears its edge (the focus ring) by 4 px. The
chart: each hour label under its own hour (+-2 px), "Now" against the track's left edge, the rain scale
("5 mm/h", or the peak when higher) at the rain band's top and a "1" at the 1 mm/h line on the wide chart, day names in `body` (`title` on the wide panel), no rule, every pixel black or white. @req UI-99
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "lumilang"))
from displaysim import read_png  # noqa: E402

START = 16      # the local hour the fixtures' window starts at (generate.py `day`)
MARGIN = 4      # px
BOARDS = (("800x480", 125, "day_wide", "title"), ("400x300", 119, "day", "body"))
PX = {"label": 14, "body": 17, "title": 22}
FAILS = []


def check(ok, message):
    if not ok:
        FAILS.append(message)
        print("FAIL  " + message)
    return ok


def render(folder, state, size, dpi):
    prefix = Path(folder) / state
    subprocess.run([sys.executable, str(ROOT / "plugin/host/harness.py"), "render", "calculator", "--doc",
                    str(HERE / "weather-epaper.lumi.json"), "--state", str(HERE / f"weather-epaper-{state}.state.json"),
                    "--size", size, "--dpi", str(dpi), "--display", "mono", "--theme", "hearth-light", "--nav", "buttons",
                    "--dump", str(prefix), "--png", str(prefix)], check=True, capture_output=True)
    dump = json.loads(Path(f"{prefix}-{size}.json").read_text())
    nodes, parents, stack = dump["widgets"], [], []
    for index, node in enumerate(nodes):
        del stack[node["depth"]:]
        parents.append(stack[-1] if stack else None)
        stack.append(index)
    return dump["panel"], nodes, parents, read_png(Path(f"{prefix}-{size}.png"))[2]


def flat(state, size, dpi):
    """The frame as render_harness draws it for the 1-bit glass (no bar: the bar's icons are the firmware's)."""
    with tempfile.TemporaryDirectory() as folder:
        png = Path(folder) / "frame.png"
        subprocess.run([str(ROOT / "lumilang/render_harness/build/render_harness"), "--doc", str(HERE / "weather-epaper.lumi.json"),
                        "--state", str(HERE / f"weather-epaper-{state}.state.json"), "--size", size, "--dpi", str(dpi),
                        "--color", "i1", "--theme", "hearth-light", "--theme-display", "mono", "--tick", "3000",
                        "--out", str(png)], check=True, capture_output=True)
        return read_png(png)[2]


def box(node):
    return node["x"], node["y"], node["x"] + node["w"], node["y"] + node["h"]


def inside(first, second, margin=0):
    return first[0] >= second[0] + margin and first[1] >= second[1] + margin and first[2] <= second[2] - margin and first[3] <= second[3] - margin


def ink(node):
    """A label's drawn box: a two-digit hour or "Now" is narrower than the box that centres or ends it."""
    x0, y0, x1, y1 = box(node)
    width = min(node["w"], round(0.62 * PX.get(node["font"], 17) * len(node["text"])))
    return (x0 + (node["w"] - width) // 2, y0, x0 + (node["w"] + width) // 2, y1)


def visible_labels(nodes, bar_top):
    """Indexes of the labels drawn above the bar (the bar's own icons are the firmware's)."""
    return [index for index, node in enumerate(nodes) if node["type"] == "label" and node["text"] and not node["hidden"] and node["y"] < bar_top]


def chain(parents, index):
    out = []
    while parents[index] is not None:
        index = parents[index]
        out.append(index)
    return out


def one_label(tag, panel, nodes, parents, index, slot):
    """A label inside the screen above the bar, every ancestor's box and, in the slot, clear of its edge."""
    node, screen = nodes[index], (0, 0, panel["w"], panel["h"] - panel["bar"])
    name = f"{tag}: \"{node['text']}\""
    check(inside(ink(node), screen, MARGIN), f"{name} drawn within the screen by {MARGIN} px, {ink(node)}")
    for ancestor in chain(parents, index):
        check(inside(ink(node), box(nodes[ancestor])), f"{name} inside its ancestor's box {box(nodes[ancestor])}, drawn {ink(node)}")
    if slot in chain(parents, index):
        check(inside(ink(node), box(nodes[slot]), MARGIN), f"{name} {MARGIN} px clear of the day slot's edge")


def apart(first, second):
    return first[2] <= second[0] or second[2] <= first[0] or first[3] <= second[1] or second[3] <= first[1]


def clipping(tag, panel, nodes, parents, slot):
    labels = visible_labels(nodes, panel["h"] - panel["bar"])
    for index in labels:
        one_label(tag, panel, nodes, parents, index, slot)
    for row, index in enumerate(labels):
        for other in labels[row + 1:]:
            check(apart(ink(nodes[index]), ink(nodes[other])), f"{tag}: \"{nodes[index]['text']}\" overlaps \"{nodes[other]['text']}\"")


def hour_labels(tag, nodes, track, state):
    """The hour labels: the state's own ticks, each centred under its hour."""
    ticks = [node for node in nodes if node["type"] == "label" and node["text"].isdigit() and len(node["text"]) == 2
             and not node["hidden"] and node["y"] >= track["y"] + track["h"]]
    data = json.loads((HERE / f"weather-epaper-{state}.state.json").read_text())
    want = sorted(tick for tick in data["ht_a"] + data["ht_b"] if tick)
    check(sorted(node["text"] for node in ticks) == want, f"{tag}: hour labels {want}, found {sorted(node['text'] for node in ticks)}")
    for node in ticks:
        at = track["x"] + (((int(node["text"]) - START) % 24) + 0.5) * track["w"] / 24
        check(abs(node["x"] + node["w"] / 2 - at) <= 2, f"{tag}: label {node['text']} centred {node['x'] + node['w'] / 2:.0f}, its hour at {at:.0f}")


def rain_scale(tag, nodes, track, state, gid):
    """The full-scale amount beside the rain band's top; a "1" at the 1 mm/h line only on the wide chart and where the line shows."""
    data = json.loads((HERE / f"weather-epaper-{state}.state.json").read_text())
    check(any(node["text"] == data["hscale"] and node["x"] + node["w"] <= track["x"] + 2 and track["y"] + 0.55 * track["h"] < node["y"] < track["y"] + 0.8 * track["h"]
              for node in nodes if node["type"] == "label"), f"{tag}: \"{data['hscale']}\" beside the rain band's top")
    ones = [node for node in nodes if node["type"] == "label" and node["text"] == "1" and not node["hidden"]]
    check(len(ones) == (data["hmark"] >= 8 and gid == "day_wide"), f"{tag}: the 1 mm/h mark where the line shows")


def axis_marks(tag, nodes, track, state, gid):
    """"Now" against the track's left edge, the rain scale, no label over the track."""
    now = [node for node in nodes if node["text"] == "Now" and node["type"] == "label"]
    check(len(now) == 1 and abs(now[0]["x"] + now[0]["w"] - track["x"]) <= 2, f"{tag}: \"Now\" ends at the track's left edge")
    rain_scale(tag, nodes, track, state, gid)
    for node in nodes:
        if node["type"] == "label" and node["text"] and not node["hidden"]:
            check(apart(box(node), box(track)), f"{tag}: \"{node['text']}\" overlaps the track")


def chart(tag, nodes, gid, state):
    if any(node["name"] == gid and not node["hidden"] for node in nodes):
        track = next(node for node in nodes if node["name"] == f"{gid}_h")
        hour_labels(tag, nodes, track, state)
        axis_marks(tag, nodes, track, state, gid)


def check_fixture(folder, state, size, dpi, gid, face):
    tag = f"{state} {size}"
    panel, nodes, parents, _ = render(folder, state, size, dpi)
    slot = next(index for index, node in enumerate(nodes) if node["name"] == "slot")
    check(not any(node["name"] == "rule" for node in nodes), f"{tag}: no rule above the slot")
    check(all(value in (0, 255) for row in flat(state, size, dpi) for value in row), f"{tag}: every pixel black or white")
    clipping(tag, panel, nodes, parents, slot)
    chart(tag, nodes, gid, state)
    days = [node for node in nodes if node["type"] == "label" and node["text"] in ("Today", "Tue", "Wed", "Thu", "Fri") and not node["hidden"]]
    if days:
        check(len(days) == 5 and all(node["font"] == face for node in days), f"{tag}: five day names in `{face}`")


def main():
    states = sorted(ancestor.name[len("weather-epaper-"):-len(".state.json")] for ancestor in HERE.glob("weather-epaper-*.state.json"))
    with tempfile.TemporaryDirectory() as folder:
        for state in states:
            for board in BOARDS:
                check_fixture(folder, state, *board)
    print(f"{len(states)} fixtures x {len(BOARDS)} boards, {len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
