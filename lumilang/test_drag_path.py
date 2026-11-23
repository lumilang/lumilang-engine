#!/usr/bin/env python3
# @req UI-57 @req UI-27
"""A finger's path through a drag: down, moves, up, as pixels, through the pointer a board's touch driver feeds.

    python3 lumilang/test_drag_path.py

SPEC section 6, Drag. Each path is `--down X:Y@MS`, `--move X:Y@MS` ... `--up X:Y@MS`, its points taken from where the
dump puts the dragged node, so no object is named and the scenario holds for any renderer behind the harness. What a defect
would break is the value a release reports, the value a label reads while the finger is down, the `dragging` state, and
what the keys hold after the lift (`release`). Needs `python3 lumilang/render_harness/build.py`.
"""
import math

import hostscenario


def drag_document(drag, side="30mm", on=None):
    node = {"type": "box", "id": "grip", "width": "fill" if side == "fill" else side, "height": "12mm" if side == "fill" else side,
            "style": {"background-color": "accent"}, "drag": drag, "on": on or {"drag": "grip.live", "drag-end": "grip.end"}}
    return {"lumilang": 1, "id": "drag_path", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "3mm", "children": [
        {"type": "label", "id": "shown", "text": "{grip}"}, node]}}


def part(**more):
    return {"set": "grip", "min": 0, "max": 100, **more}


def path(*points, start=100, every=100):
    """--down at the first point, --move through the rest, --up at the last, `every` ms apart."""
    steps = []
    for index, point in enumerate(points):
        flag = "--down" if index == 0 else "--up" if index == len(points) - 1 else "--move"
        steps += [flag, f"{point[0]}:{point[1]}@{start + index * every}"]
    return steps


def near(got, want, tolerance=1.0):
    """`want` when `got` is within `tolerance` of it, so a check compares one value."""
    return want if got is not None and abs(got - want) <= tolerance else got


def drag(document, steps, state=None, tick=1200):
    return hostscenario.render(document, state=state or {"grip": 0}, args=(*steps, "--tick", tick))


def ended(frame):
    """The value its last drag-end reported, None when it reported none."""
    reports = [event for event in frame.events if event[0] == "grip.end"]
    return reports[-1][1] if reports else None


def settled(document):
    return hostscenario.render(document, state={"grip": 0}, args=("--tick", 300)).node("grip")


def linear(check):
    bar = drag_document({"x": part(step=1)}, "fill")
    box = settled(bar)

    def along(percent):
        return (box["x"] + int(box["w"] * percent / 100), box["cy"])

    moved = drag(bar, path(along(10), along(40), along(75)))
    check("an absolute drag reports where the finger lifted", ended(moved), 75.0)
    check("and the label read it", moved.node("shown")["text"], "75")
    midway = drag(bar, path(along(10), along(40), along(75))[:4], tick=300)
    check("a label bound to the key reads the finger's value while it is down", midway.node("shown")["text"], "40")
    check("the node is in the dragging state while the finger moves it, and not once it lifted",
          ("dragging" in midway.node("grip")["state"], "dragging" in moved.node("grip")["state"]), (True, False))
    over = drag(bar, path(along(50), (box["x"] + box["w"] + 40, box["cy"]), along(90)))
    check("a finger that ran past the end holds it there, then follows back", (over.events[0], ended(over)), (("grip.live", 100.0), 90.0))
    check("a press that never passes the slop is a tap: the value is where it landed", ended(drag(bar, path(along(30), along(30)))), 30.0)

    relative = drag_document({"mode": "relative", "slop": "2mm", "x": part(travel="40mm")}, "fill")
    check("a relative drag moves by the travel, never jumping to the finger",
          near(ended(drag(relative, path(along(10), along(35), along(60)))), 60.0, 1.5), 60.0)
    check("and a tap on it moves and reports nothing", drag(relative, path(along(10), along(10))).events, [])

    column = drag_document({"y": part(direction="to-top")})
    pad = settled(column)
    lift = drag(column, path((pad["cx"], pad["y"] + pad["h"] - 4), (pad["cx"], pad["y"] + pad["h"] // 2), (pad["cx"], pad["y"] + pad["h"] // 4)))
    check("a vertical part running upwards reads the top as its end", near(ended(lift), 75.0, 3.0), 75.0)

    fling = drag_document({"x": part(), "release": "fling"}, "fill")
    check("a fling carries the value on past where the finger lifted",
          ended(drag(fling, path(along(10), along(30), along(50), every=16), tick=3000)), 100.0)
    threshold = drag_document({"x": part(threshold=60), "past": "high"}, "fill", on={"threshold": "grip.crossed", "drag-end": "grip.end"})
    crossed = drag(threshold, path(along(10), along(45), along(80)), tick=1500)
    check("passing the threshold fires on.threshold once", [event[0] for event in crossed.events if event[0] == "grip.crossed"], ["grip.crossed"])
    return along


def releases(check, along):
    for release, state, want, note in (("spring", {"grip": 0}, "0", "a spring release puts the key back at rest"),
                                       ("restore", {"grip": 20}, "20", "a restore release puts back the value the press replaced"),
                                       ("clear", {"grip": 20}, "20", "a clear release shows the server's value again")):
        released = {"set": "grip", "min": -100, "max": 100, "rest": 0} if release == "spring" else part()
        document = drag_document({"x": released, "release": release}, "fill", on={})
        check(note, drag(document, path(along(50), along(70), along(95)), state, tick=2000).node("shown")["text"], want)
    press = drag_document({"x": part(), "start": "press"}, "fill")
    landed = drag(press, ["--down", f"{along(70)[0]}:{along(70)[1]}@100"], tick=300)
    check("start: press writes from the moment the finger lands", landed.node("shown")["text"][:2], "69")


def polar(check):
    dial = drag_document({"angle": part()})
    ring = settled(dial)
    radius = ring["w"] * 3 // 4 // 2

    def round_at(degrees):
        """The pixel `degrees` clockwise from twelve o'clock, three quarters of the way out."""
        angle = math.radians(degrees)
        return (ring["cx"] + int(radius * math.sin(angle)), ring["cy"] - int(radius * math.cos(angle)))

    for degrees in (0, 45, 180, 270):
        turned = drag(dial, path(round_at(degrees - 30), round_at(degrees - 15), round_at(degrees)))
        want = ((degrees - 90) % 360) / 3.6
        check(f"an angle part reads the finger {degrees} degrees round", near(ended(turned), want, 1.5), want)
    out = drag(drag_document({"radius": part()}), path((ring["cx"], ring["cy"] - 3), (ring["cx"] + radius // 2, ring["cy"]), (ring["cx"] + radius, ring["cy"])))
    check("a radius part grows with the distance from the centre", 0 < (ended(out) or 0) <= 100, True)

    arc = {"lumilang": 1, "id": "arc", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "4mm", "children": [
        {"type": "arc", "id": "dial", "value": "{grip}", "min": 0, "max": 100, "width": "40mm", "height": "40mm", "on": {"change": "grip.end"}}]}}
    face = hostscenario.render(arc, state={"grip": 0}, args=("--tick", 300)).node("dial")

    def on_arc(degrees):
        angle = math.radians(degrees)
        return (face["cx"] + int(0.85 * face["w"] / 2 * math.sin(angle)), face["cy"] - int(0.85 * face["w"] / 2 * math.cos(angle)))

    for degrees, value in ((270, 17), (0, 50), (90, 83)):
        turned = drag(arc, path(on_arc(degrees - 30), on_arc(degrees - 15), on_arc(degrees), on_arc(degrees)))
        check(f"a finger {degrees} degrees round a native arc sets it to {value}", near(ended(turned), value, 1.5), value)


def grabbed(pad, above):
    """Whether a drag path begun `above` px over a 3 mm bar moved its value, for a bar whose grab area grows by `pad`."""
    thin = drag_document({"x": part(), "zone": {"pad": pad}}, "fill")
    thin["root"]["children"][1]["height"] = "3mm"
    bar_box = settled(thin)
    row_above = bar_box["y"] - above
    return ended(drag(thin, path((bar_box["x"] + 40, row_above), (bar_box["x"] + 100, row_above), (bar_box["x"] + 160, row_above)))) is not None


def tapped(pad, aside):
    """The verbs a tap `aside` px left of a 6 mm button reported, its grab area grown by `pad` (none: the default)."""
    small = {"type": "button", "id": "small", "text": "x", "width": "6mm", "height": "6mm", "on": {"tap": {"emit": "small.tap"}}}
    if pad:
        small["zone"] = {"pad": pad}
    page = {"lumilang": 1, "id": "zones", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "10mm", "children": [small]}}
    button = hostscenario.render(page, args=("--tick", 300)).node("small")
    return hostscenario.render(page, args=("--tap", f"{button['x'] - aside}:{button['cy']}@100", "--tick", 300)).events


def zones(check):
    check("a press inside the grab area beyond the box takes the drag", (grabbed("1mm", 5), grabbed("6mm", 30)), (True, True))
    check("and one past the grab area does not", (grabbed("1mm", 15), grabbed("6mm", 45)), (False, False))
    check("a tap just off a small button reaches it through the default grab area", tapped(None, 3), [("small.tap",)])
    check("a tap further off does not", tapped(None, 12), [])
    check("a stated zone.pad widens it, and ends where it says", (tapped("4mm", 12), tapped("4mm", 25)), ([("small.tap",)], []))


def main():
    scenarios = hostscenario.Scenarios()
    along = linear(scenarios.check)
    releases(scenarios.check, along)
    polar(scenarios.check)
    zones(scenarios.check)
    scenarios.finish()


if __name__ == "__main__":
    main()
