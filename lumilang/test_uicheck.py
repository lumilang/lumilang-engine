#!/usr/bin/env python3
# @req UI-2
"""
Checks that the touch checks fail on the things they claim to fail on.

A checker nobody has tested is a checker whose green run means nothing, and
these ones have a specific way of going wrong: the failure mode is not a crash
but *silence*. A dump it cannot read, a field it does not find, a hit model
that returns the screen for every point — each of those produces a clean run
with no findings, which is indistinguishable from a screen that is fine. So
most of what is below is a fixture with a known fault and an assertion that the
fault is reported, by rule and by widget name.

The fixtures are hand-written JSON in test_trees/ rather than captured from
anything. That is the point of the split: every check here is a pure function
of a tree dump, so the fixtures can be written by hand, they run in
milliseconds on a host, and they will keep working when the dump starts coming
from the host harness instead of the emulator. Two of them are marked
`derived` — geometry worked out by hand from documents this project ships —
and they are here because a checker that finds nothing on the code it was
written for is a checker nobody trusts.

Runs on a host in milliseconds. No toolchain, no emulator, no board.
"""

import json
import sys
from pathlib import Path

import uicheck

HERE = Path(__file__).resolve().parent
TREES = HERE / "test_trees"


def sig(findings, level=None):
    """Findings as comparable (level, rule, where) triples."""
    return {(f.level, f.rule, f.where) for f in findings
            if level is None or f.level == level}


def load(name):
    return uicheck.load(TREES / name)


def check(fail, name, expect_errors, note=""):
    """Every expected error is reported, and no error is reported that is not.

    Both halves matter. The first is the check doing its job; the second is
    what keeps it usable, because a check that also fails on correct screens
    gets switched off and takes the useful half with it.
    """
    found = uicheck.run(load(name))
    got = {(f.rule, f.where) for f in uicheck.errors(found)}
    want = set(expect_errors)
    for missing in sorted(want - got):
        fail(f"{name}: expected an error {missing} and got none. {note}")
    for extra in sorted(got - want):
        fail(f"{name}: reported {extra}, which the fixture does not have. "
             f"An error on a correct screen is how a required check gets "
             f"disabled. {note}")


# --------------------------------------------------------------- hit model


def test_hit_model(fail):
    """resolve() must agree with LVGL's search: topmost clickable, and a
    subtree with nothing clickable in it does not consume the press."""
    s = load("swallowed_row.json")
    row = next(w for w in s.widgets if w.name == "row_icon_and_text")
    btn = next(w for w in s.widgets if w.name == "btn_play")
    scr = next(w for w in s.widgets if w.name == "scr")

    if s.resolve(80, 120) is not row:
        fail("a clickable child covering its clickable parent must win the "
             "press; that is the bug this whole file exists for")
    if s.resolve(276, 36) is None:
        fail("a press on a plain button must resolve to it")
    if s.resolve(200, 200) is not scr:
        fail("a press on nothing must fall through to the screen, which LVGL "
             "leaves clickable — pretending otherwise would hide the case "
             "check_hit_spread has to treat as a miss rather than a misfire")
    # Two overlapping siblings: later in the dump means drawn later means on
    # top. Without this case a hit model that searched children in document
    # order instead of reverse passed every other test in this file, which is
    # exactly the kind of hole that makes a green suite worthless.
    ov = load("overlapping.json")
    if (ov.resolve(110, 120) or ov).name != "btn_b":
        fail("where two targets overlap, the later sibling is on top and takes "
             "the press; document order decides, which is rule 2's complaint "
             "about overlap in the first place")
    if (ov.resolve(40, 120) or ov).name != "btn_a":
        fail("outside the overlap the earlier sibling still takes its own "
             "presses")

    if btn.target is not True or row.target is not False:
        fail("a widget with an emit is a target and a clickable container "
             "without one is a blocker; collapsing the two is what made the "
             "screen object itself fail every rule")


def test_geometry(fail):
    """The millimetre conversion is lumilang.c's, not an approximation of it."""
    p = uicheck.Panel({"w": 320, "h": 240, "dpi": 167})
    if p.px(7.0) != 46:
        fail(f"7 mm at 167 dpi is 46 px in lumilang.c and {p.px(7.0)} here; a "
             f"checker that rounds differently grades against a floor the "
             f"panel is not using")
    if uicheck.Panel({"w": 240, "h": 240, "dpi": 461}).px(7.0) != 127:
        fail("7 mm on the 461 dpi round panel is 127 px — the number that "
             "makes a flat pixel floor wrong, per TOUCH.md rule 1")
    if uicheck.Panel({"w": 320, "h": 240}).dpi != 150:
        fail("a dump that states no density must assume 150, the same default "
             "lumilang.c states, or the two disagree silently")


def test_clipping(fail):
    """A rect is what survives its ancestors, not what lv_obj_get_coords says."""
    s = load("clipped.json")
    w = next(x for x in s.widgets if x.name == "btn_in_list")
    if w.visible_rect(s.panel) != (10, 120, 120, 40):
        fail(f"a child of a container that ran out of room is clipped to it; "
             f"got {w.visible_rect(s.panel)}, and trusting the dumped rect is "
             f"how a button two thirds off the panel passes a size check")


# ------------------------------------------------------------- the fixtures


def test_fixtures(fail):
    check(fail, "pass_transport.json", [],
          "This is the fixture that guards against false failures: a correct "
          "screen must come back with nothing at all.")

    check(fail, "swallowed_row.json", [("TOUCH-2", "btn_play")],
          "A row used only to put an icon beside a label, left clickable, in "
          "front of the button — the bug that already cost this tree a "
          "debugging session in the wrong file.")

    check(fail, "overlapping.json", [("TOUCH-2", "btn_a")])

    check(fail, "tiny_and_crowded.json",
          [("TOUCH-1", n) for n in ("s1", "s2", "s3", "s4")] +
          [("TOUCH-3", n) for n in ("s1", "s2", "s3", "s4")] +
          [("TOUCH-3", "")],
          "Four 30 px sources 2 px apart: under the floor, and an 8 mm "
          "contact aimed at any of them reaches its neighbour.")

    check(fail, "tiny_but_stated.json", [],
          "The same geometry with a stated reason on every node. TOUCH.md "
          "rule 17: an exemption that is machine-visible passes where silence "
          "fails, and it is the only escape there is.")

    check(fail, "clipped.json",
          [("TOUCH-16", "btn_in_list"), ("TOUCH-16", "btn_off_bottom"),
           ("TOUCH-1", "btn_in_list"), ("TOUCH-1", "btn_off_bottom")])

    # The system gesture strips. @req UI-4
    #
    # Three cases in one fixture, and the one that is *not* reported is the
    # important one: btn_edge sits hard against the left rim and produces
    # nothing, because a strip does not consume taps. If that ever starts
    # failing, the check has been rewritten as "no target near an edge", which
    # would land on nearly every screen in this tree and be switched off within
    # a week.
    check(fail, "gesture_strips.json",
          [("TOUCH-21", "sld_wide"), ("TOUCH-21", "sld_bottom")],
          "a slider whose ends are in the back strips loses the drag it exists "
          "for; a slider claiming the bottom strip is claiming something the "
          "runtime ignores. A button on the rim is neither.")
    check(fail, "gesture_safe.json", [],
          "the same panel laid out correctly: a slider inset to the safe area, "
          "one that claimed a strip it is allowed to claim, and a button on "
          "the rim. None of these is a finding.")

    check(fail, "round_corner.json",
          [("TOUCH-13", "btn_corner"), ("TOUCH-3", "")],
          "A corner of a round display is not there, and every rectangular "
          "screenshot of it looks fine.")

    check(fail, "no_way_out.json", [("TOUCH-18", "")],
          "Three transport buttons and no way back: a person in front of a "
          "wall panel with no keyboard.")

    check(fail, "no_clickable_field.json",
          [("UI-2/dump", ""), ("TOUCH-18", ""), ("TOUCH-14", "")],
          "Today's @@W line, unchanged. It must fail loudly for want of the "
          "fields, because the alternative is a green run that means "
          "'unreadable' and reads as 'fine'.")


def test_exemptions(fail):
    """A note excuses; its absence does not, and neither does a flag."""
    s = load("tiny_and_crowded.json")
    if not uicheck.errors(uicheck.check_size_floor(s)):
        fail("a 30 px target on a 167 dpi panel is 4.6 mm and must fail")
    ok = load("tiny_but_stated.json")
    if uicheck.errors(uicheck.check_size_floor(ok)):
        fail("a stated reason must downgrade the floor to advice, or the "
             "guide's own exemption mechanism is not implemented")
    if not uicheck.check_size_floor(ok):
        fail("an excused node must still be reported as advice; an exemption "
             "that disappears from the output is an exemption nobody reviews")


def test_exit_exemptions(fail):
    """Rule 18 lifts where nobody can be stranded, and only there."""
    s = load("no_way_out.json")
    if not uicheck.check_exit(s, {"kind": "app"}):
        fail("an app with no exit verb must fail")
    if uicheck.check_exit(s, {"kind": "app", "home": True}):
        fail("the home app is exempt: there is nothing to return to")
    if uicheck.check_exit(s, {"kind": "library"}):
        fail("a library plugin draws no screen and has no way out to draw")
    ex = uicheck.check_exit(s, {"kind": "app", "ui_exempt": {
        "exit": "a carousel launcher: the way onward is the way out"}})
    if uicheck.errors(ex) or not ex:
        fail("a stated exemption must pass, and must still be visible as "
             "advice — TOUCH.md rule 18's carousel case")


def test_scrolling(fail):
    """A view that scrolls, and the three things that makes different."""
    check(fail, "scrolling_list.json", [],
          "A correct scrolling view: a bar, a row straddling the fold, two "
          "rows past it. If this reports an error, every scrolling document "
          "in the fleet reports one and the check comes straight back out.")
    check(fail, "scroll_no_hint.json", [("TOUCH-20", "list")],
          "The same list with no scrollbar and no row peeking: nothing on the "
          "glass says the content continues.")
    check(fail, "scrolled_exit.json", [("TOUCH-18", "home")],
          "The way out is one drag below the fold. Rule 18 asks for visible, "
          "and this is the case the word was doing work for.")

    s = load("scrolling_list.json")
    folded = [w.name for w in s.targets if s.folded(w)]
    if folded != ["row4", "row5"]:
        fail(f"below the fold should be row4 and row5, got {folded}")
    if uicheck.errors(uicheck.check_onscreen(s)):
        fail("a row below a fold is not clipped: clipped means the panel will "
             "never show it, and this one is a drag away. Reporting both is "
             "how the distinction stops meaning anything")
    if uicheck.errors(uicheck.check_size_floor(s)):
        fail("a row straddling the fold must be graded at the size a drag "
             "brings into view, not at the sliver currently showing — "
             "otherwise a correct list fails the floor for being scrolled")
    if not uicheck.check_below_fold(s):
        fail("nine rows in a five-row viewport and nothing said about it: "
             "the third state has to be reported, or it is not a state")

    # The same geometry with the scrolling taken away. Every one of those rows
    # is then genuinely unreachable, and the verdict must flip back — which is
    # what proves the dump's `scroll` field is what separates the two and not
    # something the checker inferred.
    dump = json.loads((TREES / "scrolling_list.json").read_text())
    for w in dump["widgets"]:
        w["scroll"] = ""
    pinned = uicheck.load(dump)
    if not uicheck.errors(uicheck.check_onscreen(pinned)):
        fail("with nothing scrolling, rows past the bottom of their container "
             "are clipped and must be reported as such")


def test_millimetres_agree(fail):
    """The checker converts millimetres the way lumilang.c does — on purpose.

    TOUCH.md rule 1 carries the table, lumilang.c's mm_to_px produces it, and
    this asserts the checker's Panel.px against the same figures. They used to
    agree by both rounding to nearest, which made them agree on 45 px for a
    7 mm floor at 165 dpi — 6.93 mm, under the floor, reported as meeting it.
    Two implementations of one rule agreeing on a wrong answer is the failure
    mode this file exists for.
    """
    table = [(167, 46), (165, 46), (133, 37), (265, 73), (461, 127), (150, 42)]
    for dpi, want in table:
        got = uicheck.Panel({"w": 320, "h": 240, "dpi": dpi}).px(7.0)
        if got != want:
            fail(f"7 mm at {dpi} dpi should be {want} px, got {got}: the "
                 f"checker and lumilang.c must convert identically or the guide "
                 f"means two different things")
        if uicheck.Panel({"w": 320, "h": 240, "dpi": dpi}).mm(got) < 6.99:
            fail(f"{got} px at {dpi} dpi is under 7 mm: a floor that rounds "
                 f"down is not a floor")


def test_derived_documents(fail):
    """The two documents this project ships, at bench size.

    Marked derived because the pixels are arithmetic from the document's own
    flow rather than a capture — no host renderer exists yet to dump the real
    thing. The ids and the emits are exact, read straight off the documents, so
    the findings that do not depend on geometry stand on their own: the
    calculator has a way out and the Sonos remote does not.
    """
    calc = load("derived_calculator_320x240.json")
    if uicheck.errors(uicheck.check_exit(calc, {"kind": "app"})):
        fail("the calculator draws calc_home emitting 'home' and must pass "
             "rule 18")
    if not uicheck.errors(uicheck.check_onscreen(calc)):
        fail("five rows at a 7 mm minimum plus padding come to 246 px on a "
             "240 px panel: the bottom key row cannot fit and the check must "
             "say so")

    sonos = load("derived_sonos_320x240.json")
    if not uicheck.errors(uicheck.check_exit(sonos, {"kind": "app"})):
        fail("sonos.lumi.json contains no exit verb at all — this finding "
             "needs no layout and must not depend on the derived geometry")
    vol = next(w for w in sonos.widgets if w.name == "sonos_vol")
    if not vol.target:
        fail("a slider emits on change rather than on tap and is still a "
             "touch target; missing that hides every thin slider there is")


def main():
    bad = []

    def fail(msg):
        bad.append(msg)

    for t in (test_hit_model, test_geometry, test_clipping, test_fixtures,
              test_exemptions, test_exit_exemptions, test_scrolling,
              test_millimetres_agree, test_derived_documents):
        t(fail)

    n = len(list(TREES.glob("*.json")))
    print(f"uicheck: {n} tree fixtures, "
          f"{len(uicheck.REQUIRED)} required check(s) + "
          f"{len(uicheck.REQUIRED_APP)} app check(s) + "
          f"{len(uicheck.OPTIONAL)} optional")
    for msg in bad:
        print("\nFAIL " + msg)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
