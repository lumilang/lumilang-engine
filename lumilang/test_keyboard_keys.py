#!/usr/bin/env python3
# @req UI-106 @req UI-100
"""The panel's own keyboard, typed by pixel and walked by keys, on the text-entry example at 480x480.

    python3 lumilang/test_keyboard_keys.py

SPEC section 7, Text entry, and section 12, Keys. A tap on a field raises the keyboard; a key under the finger types it;
enter reports once and closes it; a password shows bullets and a short one is refused. With keys, act raises it and the
ring walks its keys: next and previous through every key, the directions spatially, jump five, back closes it before it
goes on to the app. What a defect would break is the field's text and state in the dump, the verbs reported, and the
picture. The keys' pixels are the keyboard's own rows at this size (dpi 150). Needs `python3 lumilang/render_harness/build.py`.
"""
import json
from pathlib import Path

import hostscenario

DOCUMENT = json.loads((Path(__file__).absolute().parent / "examples" / "text-entry" / "text-entry.lumi.json").read_text())
STATE = {"ssid": "Workshop", "status": "Not connected"}
LETTERS = {**{letter: (22 + 48 * index, 269) for index, letter in enumerate("qwertyuiop")},
           **{letter: (48 + 48 * index, 329) for index, letter in enumerate("asdfghjkl")},
           **{letter: (96 + 48 * index, 389) for index, letter in enumerate("zxcvbnm")},
           "shift": (35, 389), "delete": (443, 389), "enter": (431, 449)}
DIGITS = {**{str(digit): (79 + 160 * ((digit - 1) % 3), 269 + 60 * ((digit - 1) // 3)) for digit in range(1, 10)},
          "0": (239, 449), "delete": (79, 449), "enter": (399, 449)}


def main():
    scenarios = hostscenario.Scenarios()
    check = scenarios.check

    def typed(taps, layout=LETTERS, opened="ssid", more=(), tick=1500):
        """The frame after a tap on the field `opened`, then a tap on each named key of `layout`, 100 ms apart."""
        steps = ["--tap", f"{opened}@100"]
        for index, key in enumerate(taps):
            steps += ["--tap", f"{layout[key][0]}:{layout[key][1]}@{300 + 100 * index}"]
        return hostscenario.render(DOCUMENT, state=STATE, size="480x480", args=(*steps, *more, "--tick", tick))

    def keys(sequence):
        return hostscenario.render(DOCUMENT, state=STATE, size="480x480",
                                   args=[argument for index, role in enumerate(sequence) for argument in ("--key", f"{role}@{100 + 100 * index}")] + ["--tick", 900])

    closed = hostscenario.render(DOCUMENT, state=STATE, size="480x480", args=("--tick", 900))
    opened = typed([])
    check("a tap on a field raises the keyboard and edits it", (opened.node("ssid")["state"], opened.digest != closed.digest), (["focused", "edited"], True))
    check("a key held down shows its preview", typed([], more=("--down", "190:329@400")).digest not in (opened.digest, closed.digest), True)

    outside = hostscenario.render(DOCUMENT, state=STATE, size="480x480", args=("--tap", "ssid@100", "--tap", "240:20@300", "--tick", 900))
    check("a tap outside the keyboard closes it without sending", ("edited" in outside.node("ssid")["state"], outside.events), (False, []))
    named = typed(["delete"] * 4 + ["shift", "s", "x"])
    check("delete takes a character, shift capitalises one", named.node("ssid")["text"], "WorkSx")
    sent = typed(["enter"])
    check("enter reports once and closes the keyboard", (sent.events, "edited" in sent.node("ssid")["state"]), ([("wifi.ssid",)], False))

    short = hostscenario.render(DOCUMENT, state=STATE, size="480x480", args=(
        "--tap", "password@100", *[argument for index, key in enumerate("hunt") for argument in ("--tap", f"{LETTERS[key][0]}:{LETTERS[key][1]}@{300 + 100 * index}")],
        "--tap", "431:449@800", "--tick", 1200))
    check("a password shows bullets, and enter short of its length does nothing", (short.node("password")["text"], short.events), ("•" * 4, []))
    longer = hostscenario.render(DOCUMENT, state=STATE, size="480x480", args=(
        "--tap", "password@100", *[argument for index, key in enumerate("huntabcd") for argument in ("--tap", f"{LETTERS[key][0]}:{LETTERS[key][1]}@{300 + 100 * index}")],
        "--tap", "431:449@1200", "--tick", 1500))
    check("and eight characters are sent", longer.events, [("wifi.join",)])

    pin = typed(["0", "4", "2", "0", "delete", "7"], DIGITS, "code")
    check("the number pad types digits, and the pin shows bullets", pin.node("code")["text"], "•" * 4)
    check("enter on the pad reports the code", typed(["0", "4", "2", "0", "enter"], DIGITS, "code").events, [("door.code",)])

    check("act raises the keyboard, next lands on its first key, act types it", keys(["act", "next", "act"]).node("ssid")["text"], "Workshopq")
    check("next again walks to the second key", keys(["act", "next", "next", "act"]).node("ssid")["text"], "Workshopw")
    check("right moves along a row", keys(["act", "next", "right", "right", "act"]).node("ssid")["text"], "Workshope")
    check("down moves to the row below", keys(["act", "next", "down", "act"]).node("ssid")["text"], "Workshopa")
    check("jump moves five keys", keys(["act", "next", "jump_next", "act"]).node("ssid")["text"], "Workshopy")
    walked = keys(["act", "next", "prev", "act"])
    check("previous wraps to the last key, enter, which reports", (walked.events, "edited" in walked.node("ssid")["state"]), ([("wifi.ssid",)], False))
    closing = keys(["act", "next", "back"])
    check("back closes the keyboard before it goes on to the app", (closing.node("ssid")["state"], closing.events), (["focused"], []))
    check("and the next back is the app's", keys(["act", "next", "back", "back"]).events, [("app back",)])
    scenarios.finish()


if __name__ == "__main__":
    main()
