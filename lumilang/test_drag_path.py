#!/usr/bin/env python3
# @req UI-57 @req UI-27 @req UI-68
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


def drag(document, steps, state=None, tick=1200, size="320x240"):
    return hostscenario.render(document, state=state or {"grip": 0}, size=size, args=(*steps, "--tick", tick))


def ended(frame):
    """The value its last drag-end reported, None when it reported none."""
    reports = [event for event in frame.events if event[0] == "grip.end"]
    return reports[-1][1] if reports else None


def settled(document, size="320x240"):
    return hostscenario.render(document, state={"grip": 0}, size=size, args=("--tick", 300)).node("grip")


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


def straight(box, start, millimetres, waver=0, count=11):
    """A straight stroke of `millimetres` up (negative: down) from `start` on a 12 mm or wider knob, `waver` px to each side in turn."""
    pixels = millimetres * PIXELS_PER_MM
    return [(start[0] + (waver if index % 2 else 0), round(start[1] - pixels * index / (count - 1))) for index in range(count)]


ROOMY = "480x480"   # a 20 mm stroke up and down from a knob in the middle
PIXELS_PER_MM = 150 / 25.4   # hostscenario draws at 150 dpi


def knob_page(side, drag_part=None, **drag_keys):
    document = drag_document({"angle": part(**(drag_part or {})), **drag_keys}, side)
    document["root"]["children"].insert(0, {"type": "box", "id": "room", "height": "24mm", "width": "fill"})
    return document


def knobs(check):
    """A knob is dragged up and down, the same from every start point and on every size, and never steps back. @req UI-68"""
    for side in ("12mm", "24mm"):
        page = knob_page(side)
        box = settled(page, ROOMY)
        reach = box["w"] * 2 // 5
        starts = {"the centre": (0, 0), "the left": (-reach, 0), "the right": (reach, 0), "the top": (0, -reach), "the bottom": (0, reach)}
        for name, (across, down) in starts.items():
            for way, value, want in ((1, 20, 70), (-1, 80, 30)):
                start = (box["cx"] + across, box["cy"] + down)
                for waver in (0, 3):
                    drawn = drag(page, path(*straight(box, start, 20 * way, waver), every=300), {"grip": value}, tick=5000, size=ROOMY)
                    live = [value] + [event[1] for event in drawn.events]
                    steps = [(after - before) * way for before, after in zip(live, live[1:])]
                    check(f"20 mm {'up' if way > 0 else 'down'} from {name} of a {side} knob, {waver} px of waver, moves half its range",
                          near(ended(drawn), want, 1.0), want)
                    check("and no step of it runs back", (len(steps) > 6, min(steps, default=-1) >= 0), (True, True))

    page = knob_page("12mm")
    box = settled(page, ROOMY)
    centre = (box["cx"], box["cy"])
    check("a press on a knob moves and reports nothing", drag(page, path(centre, centre), {"grip": 40}, size=ROOMY).events, [])
    rim = (box["cx"] + box["w"] * 2 // 5, box["cy"])
    check("nor does a press beside its centre", drag(page, path(rim, rim), {"grip": 40}, size=ROOMY).events, [])
    for keys, drag_keys, want, note in (({"travel": "20mm"}, {}, 100, "`travel` states a knob's whole range in finger height"),
                                        ({"direction": "counter-clockwise"}, {}, 50, "up raises a knob whatever its direction"),
                                        ({"min-angle": 135, "max-angle": 45}, {"mode": "relative"}, 50, "a mode and angles change nothing"),
                                        ({}, {"zone": {"ring": {"inner": "3mm"}}}, 50, "nor does a dead zone, from the centre")):
        turned = drag(knob_page("12mm", keys, **drag_keys), path(*straight(box, centre, 20)), {"grip": 0}, tick=3000, size=ROOMY)
        check(note, near(ended(turned), want, 1.0), want)
    for still in ({"slop": 0}, {"start": "press"}, {"slop": 0, "start": "press"}):
        pressed = drag(knob_page("12mm", {"step": 5}, **still), path(centre, centre, centre), {"grip": 42}, size=ROOMY)
        check(f"nor does a press with {still}", (pressed.events, pressed.node("shown")["text"]), ([], "42"))
    for across, down in ((1, 0), (2, -1), (0, -1)):
        first = path(centre, (centre[0] + across, centre[1] + down), *straight(box, (centre[0] + across, centre[1]), 20)[1:])
        started = drag(knob_page("12mm", slop=0), first, {"grip": 40}, tick=3000, size=ROOMY)
        check(f"a knob with slop 0 takes a first move of {across}, {down} px and the whole stroke after it", near(ended(started), 90, 1.0), 90)
    tapped = knob_page("12mm", slop=0)
    tapped["root"]["children"][-1]["children"] = [{"type": "box", "id": "cap", "width": "fill", "height": "fill", "on": {"tap": "tapped"}}]
    aside = path(centre, (centre[0] + 20, centre[1]), (centre[0] + 60, centre[1] - 60), (centre[0] + 60, centre[1] - 100))
    check("one with a tap on it still gives a sideways stroke away",
          [event for event in drag(tapped, aside, {"grip": 40}, size=ROOMY).events if event[0].startswith("grip")], [])
    turned = drag(knob_page("12mm", {"travel": 0}), path(*straight(box, centre, 20)), {"grip": 0}, tick=3000, size=ROOMY)
    check("a travel of nothing is the default one", near(ended(turned), 50, 1.0), 50)
    wrapped = drag(knob_page("12mm", {"cyclic": True}), path(*straight(box, centre, 20)), {"grip": 80}, tick=3000, size=ROOMY)
    check("a cyclic knob goes on past its end", near(ended(wrapped), 30, 1.0), 30)
    snapping = drag(knob_page("12mm", {"step": 50, "ease": {"duration": 1000}}), path(*straight(box, centre, 8), every=50), {"grip": 0}, tick=1100, size=ROOMY)
    check("a knob's release eases to its step", (ended(snapping), 0 < float(snapping.node("shown")["text"]) < 20), (0.0, True))

    for scroll, children, across, down, moves in (("x", "row", -1, 0, True), ("y", "col", 0, -1, False)):
        scroller = knob_page("12mm")
        scroller["root"].update(type=children, scroll=scroll)
        scroller["root"]["children"].append({"type": "box", "id": "tail", "height": "120mm", "width": "120mm"})
        grip = drag(scroller, (), {"grip": 40}, size=ROOMY).node("grip")
        stroke = [(grip["cx"] + across * travel, grip["cy"] + down * travel) for travel in (0, 15, 30, 60, 60)]
        moved = drag(scroller, path(*stroke), {"grip": 40}, size=ROOMY)
        check(f"a stroke along {scroll} from a knob {'scrolls the page and moves nothing' if moves else 'moves the knob and never the page'}",
              ((moved.node("grip")["cx"], moved.node("grip")["cy"]) != (grip["cx"], grip["cy"]), bool(moved.events)), (moves, not moves))
    sideways = path(centre, (centre[0] + 20, centre[1]), (centre[0] + 60, centre[1] - 60), (centre[0] + 60, centre[1] - 100))
    check("a first movement to the side gives a knob's press away", drag(page, sideways, {"grip": 40}, size=ROOMY).events, [])

    arc_knob = {"lumilang": 1, "id": "arc_knob", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "4mm", "children": [
        {"type": "arc", "id": "grip", "width": "30mm", "height": "30mm", "bind": {"$": "grip", "min": 0, "max": 100, "gesture": "vertical"}},
        {"type": "label", "id": "shown", "text": "{grip}"}]}}
    face = settled(arc_knob, ROOMY)
    del arc_knob["root"]["children"][0]["bind"]["gesture"]
    rim = (face["cx"] - face["w"] * 2 // 5, face["cy"])
    circled = drag(arc_knob, path(rim, (rim[0], rim[1] - 20), (face["cx"], face["cy"] - face["h"] * 2 // 5)), {"grip": 70}, tick=3000, size=ROOMY)
    check("and one that says nothing is set to where the finger is on it", near(float(circled.node("shown")["text"]), 50, 2.0), 50)
    arc_knob["root"]["children"][0]["bind"]["gesture"] = "vertical"
    turned = drag(arc_knob, path(*straight(face, (face["cx"] + face["w"] * 2 // 5, face["cy"] + 40), 20)), {"grip": 20}, tick=3000, size=ROOMY)
    check("an arc bound with gesture vertical is a knob", near(float(turned.node("shown")["text"]), 70, 1.0), 70)


def polar(check):
    dial = drag_document({"angle": part(gesture="circle")})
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
    # Straight up at one and a half radii: the value is the finger's angle there, and its height adds nothing.
    aside = ring["cx"] + ring["w"] * 3 // 4
    outside = drag(dial, path(round_at(90), (aside, ring["cy"]), (aside, ring["cy"] + ring["w"] * 3 // 4)))
    check("a circled drag reads the angle alone outside its ring too", near(ended(outside), 12.5, 1.0), 12.5)
    wheel = drag_document({"angle": part(), "radius": {"set": "far", "min": 0, "max": 100}})
    turned = drag(wheel, path(round_at(150), round_at(165), round_at(180)))
    check("an angle beside a radius circles", near([value for verb, value in turned.events if verb == "grip.end"][0], 25, 1.5), 25)
    spread = drag(drag_document({"mode": "relative", "radius": part(travel="10mm")}), path((ring["cx"] + 30, ring["cy"]), (ring["cx"] + 45, ring["cy"]), (ring["cx"] + 60, ring["cy"])))
    check("a relative radius part moves by its travel", near(ended(spread), 50.8, 2.0), 50.8)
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
    """The verbs a tap `aside` px left of a 5 mm button reported, its grab area grown by `pad` (none: the default)."""
    small = {"type": "button", "id": "small", "text": "x", "width": "5mm", "height": "5mm", "on": {"tap": {"emit": "small.tap"}}}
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
    check("a tap in the gap just past the grab area goes to its nearest edge", tapped(None, 7), [("small.tap",)])
    check("a stated zone.pad widens it, and ends where it says", (tapped("4mm", 12), tapped("4mm", 40)), ([("small.tap",)], []))


def main():
    scenarios = hostscenario.Scenarios()
    along = linear(scenarios.check)
    releases(scenarios.check, along)
    knobs(scenarios.check)
    polar(scenarios.check)
    zones(scenarios.check)
    scenarios.finish()


if __name__ == "__main__":
    main()
