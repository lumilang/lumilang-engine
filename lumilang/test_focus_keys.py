#!/usr/bin/env python3
# @req UI-100 @req HW-33
"""A key board's keys on a grid of buttons and a slider: next and previous, jump, the four directions, and edit mode.

    python3 lumilang/test_focus_keys.py

SPEC section 12, Keys. Stops are the buttons and the slider in tree order; next and previous wrap, jump moves five stops
and never wraps, the directions move spatially and never wrap, act presses a stop's tap or enters a slider's edit mode,
where next and previous step it, act commits once and back restores what it was. What a defect would break is the stop
that holds focus and the verb act reported, read from the dump's states and the document's events. Needs
`python3 lumilang/render_harness/build.py`.
"""
import hostscenario


def button(number):
    return {"type": "button", "id": f"b{number}", "text": f"b{number}", "width": "40mm", "height": "9mm", "on": {"tap": {"emit": f"b{number}.tap"}}}


ROWS = [{"type": "row", "gap": "2mm", "children": [button(first), button(first + 1)]} for first in (1, 3, 5, 7)]
SLIDER = {"type": "slider", "id": "level", "min": 0, "max": 100, "step": 5, "value": "{level}", "width": "60mm", "on": {"change": "level.set"}}
DOCUMENT = {"lumilang": 1, "id": "focus_keys", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "2mm", "gap": "2mm", "children": [
    {"type": "col", "gap": "2mm", "children": ROWS}, SLIDER]}}


def main():
    scenarios = hostscenario.Scenarios()
    check = scenarios.check

    def pressed(roles):
        """(events, the stops in focus, the stops in edit mode) after the keys, 100 ms apart."""
        steps = [argument for index, role in enumerate(roles) for argument in ("--key", f"{role}@{100 + 100 * index}")]
        frame = hostscenario.render(DOCUMENT, state={"level": 40}, size="480x480", args=(*steps, "--tick", 1200))
        return (frame.events, [name for name, node in frame.nodes.items() if "focused" in node["state"]],
                [name for name, node in frame.nodes.items() if "edited" in node["state"]])

    def lands(roles):
        """The stop act reaches after `roles`: the verb it reported, or `level` when it entered the slider."""
        events, focused, edited = pressed([*roles, "act"])
        return events[0][0] if events else (edited or focused)[0]

    check("the first stop holds focus, and act presses its tap", pressed(["act"])[:2], ([("b1.tap",)], ["b1"]))
    check("next moves to the next stop", lands(["next"]), "b2.tap")
    check("previous wraps from the first stop to the last, the slider", lands(["prev"]), "level")
    check("jump moves five stops", lands(["jump_next"]), "b6.tap")
    check("and never wraps past the last", lands(["jump_next", "jump_next"]), "level")
    check("jump back stops at the first", lands(["jump_next", "jump_prev"]), "b1.tap")
    check("and does not wrap before it", lands(["jump_prev"]), "b1.tap")
    check("right moves along a row", lands(["right"]), "b2.tap")
    check("down moves to the row below", lands(["down", "down", "right"]), "b6.tap")
    check("down from the last row reaches the slider", lands(["down"] * 4), "level")
    check("and stays there", lands(["down"] * 5), "level")
    check("up and left from the first stop do not wrap", (lands(["up"]), lands(["left"])), ("b1.tap", "b1.tap"))

    entered = pressed(["jump_next", "jump_next", "act"])
    check("act on a slider enters edit mode and reports nothing", (entered[0], entered[2]), ([], ["level"]))
    committed = pressed(["jump_next", "jump_next", "act", "next", "next", "act"])
    check("next steps it by its step and act commits once, ending edit mode", (committed[0], committed[2]), ([("level.set", 50.0)], []))
    check("previous steps it down", pressed(["jump_next", "jump_next", "act", "prev", "prev", "act"])[0], [("level.set", 30.0)])
    restored = pressed(["jump_next", "jump_next", "act", "next", "back"])
    check("back leaves edit mode and restores the value, reporting nothing", (restored[0], restored[2]), ([], []))
    check("back with nothing to leave is the app's", pressed(["back"])[0], [("app back",)])
    scenarios.finish()


if __name__ == "__main__":
    main()
