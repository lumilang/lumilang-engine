#!/usr/bin/env python3
"""The motion model: timing and curve by role and display class.

    motion.py table                    every role x display class
    motion.py check                    the model's own invariants
    motion.py header [out.h]           regenerate lumilang_motion_data.h

`lumilang-tools/packages/lumilangcheck/motion.json` is the numbers; this file answers from them on a host,
`lumilang/engine/theme/lumilang_motion.c` answers from the generated header on the
panel, and `lumilang/test_motion.py` holds the two to the same answer - the
same arrangement as theme.py / lumilang_theme.c, for the same reason: a device
that quietly moved differently from what the server was told would not be
caught by one implementation. SPEC.md section 9.
"""
import argparse
import json
import sys
from pathlib import Path

from _gen import emit, report

HERE = Path(__file__).absolute().parent
DATA = json.loads((HERE.parent / "lumilang-tools/packages/lumilangcheck" / "motion.json").read_text())

CURVES = list(DATA["curves"])
ROLES = [k for k in DATA["roles"] if k != "_"]
CLASSES = [k for k in DATA["classes"] if k != "_"]
AMBIENT_KINDS = [k for k in DATA["ambient"] if k != "_"]
TRANSITION_PROPS = list(DATA["transition_props"]["props"])
FOLLOW = DATA["roles"]["follow"]
REVEAL = DATA["reveal"]
FLOW_LOOP = DATA["ambient"]["flow"]["loop_ms"]
CAP_MS = DATA["transition_cap_ms"]
EASE_CAP_MS = DATA["ease_cap_ms"]
STILL = (0, "step-end")


def animates(display):
    return bool(DATA["classes"][display]["animate"])


def follow_period(a_ms, b_ms):
    """A steady period from two consecutive retarget intervals, or 0.

    Within the model's tolerance of each other they are one period, capped;
    otherwise the retargets are not a clock and the value role applies."""
    if a_ms <= 0 or b_ms <= 0:
        return 0
    if abs(a_ms - b_ms) > FOLLOW["tolerance"] * max(a_ms, b_ms):
        return 0
    return min((a_ms + b_ms) // 2, FOLLOW["cap_ms"])


def motion_for(role, display, period_ms=0):
    """(ms, curve) for one role on one display class."""
    if role not in DATA["roles"]:
        raise KeyError(role)
    if not animates(display):
        return STILL
    if role == "follow":
        return (min(period_ms, FOLLOW["cap_ms"]), FOLLOW["curve"]) if period_ms > 0 \
            else motion_for("value", display)
    r = DATA["roles"][role]
    return (r["ms"], r["curve"])


def eased(display, curve, ms):
    """(ms, curve) for a binding's own `ease`: its own curve, for at most the
    cap, on a class that animates; still everywhere else.
    @req UI-49
    """
    if curve not in CURVES:
        raise KeyError(curve)
    if not animates(display) or ms <= 0:
        return STILL
    return (min(ms, EASE_CAP_MS), curve)


def reveal_delay_ms(index, display):
    """When sibling `index` (0-based, layout order) starts its reveal: one
    stagger step per sibling, held so the whole screen is in by total_ms."""
    if not animates(display):
        return 0
    latest = max(0, REVEAL["total_ms"] - DATA["roles"]["reveal"]["ms"])
    return min(max(index, 0) * REVEAL["stagger_ms"], latest)


def ambient_kinds(display):
    """The kinds this display class draws - what a device advertises."""
    return list(AMBIENT_KINDS) if animates(display) else []


def flow_loop_ms(display, magnitude):
    """One loop of `flow` at a magnitude in 0.0-1.0; 0 means drawn still."""
    if not animates(display):
        return 0
    lo, hi = FLOW_LOOP
    return int(round(lo + (hi - lo) * min(max(magnitude, 0.0), 1.0)))


def _check_roles():
    bad = []
    for role in ROLES:
        r = DATA["roles"][role]
        if r["curve"] not in CURVES:
            bad.append(f"{role}: curve {r['curve']!r} is not one of {CURVES}")
        if role != "follow" and r["ms"] > CAP_MS:
            bad.append(f"{role}: {r['ms']} ms is past the cap")
    if DATA["roles"]["press_down"]["ms"] >= DATA["press_floor_ms"]:
        bad.append("press_down must acknowledge inside the press floor (TOUCH.md 6)")
    if DATA["roles"]["history"] != {"ms": 0, "curve": "step-end"}:
        bad.append("history steps, never eases")
    if not FLOW_LOOP[0] > FLOW_LOOP[1] > 0:
        bad.append("flow: loop_ms must run slow-at-min to fast-at-max")
    if REVEAL["total_ms"] < DATA["roles"]["reveal"]["ms"] or REVEAL["stagger_ms"] <= 0:
        bad.append("reveal: total_ms must cover one reveal and the stagger must be positive")
    return bad


def _check_still_classes():
    bad = []
    for d in (d for d in CLASSES if not animates(d)):
        bad += [f"{d}: {role} does not snap" for role in ROLES
                if motion_for(role, d, 500) != STILL]
        bad += [f"{d}: ease {c} does not snap" for c in CURVES
                if eased(d, c, 500) != STILL]
        if ambient_kinds(d) or reveal_delay_ms(3, d):
            bad.append(f"{d}: advertises an ambient kind or delays a reveal")
    return bad


def check():
    """The invariants a number in motion.json has to keep."""
    return _check_roles() + _check_still_classes()


def table():
    return [(d, role, *motion_for(role, d, 1000)) for d in CLASSES for role in ROLES]


def header(out=None):
    """Emit lumilang/engine/theme/lumilang_motion_data.h - the same numbers, in C."""
    def names(xs):
        return ", ".join('"%s"' % x for x in xs)
    rows = "\n".join('  {"%s", %d, %d},' % (role, DATA["roles"][role].get("ms", 0),
                                              CURVES.index(DATA["roles"][role]["curve"]))
                     for role in ROLES)
    def enum(prefix, items):
        return "".join(f"    {prefix}{name.upper().replace('-', '_')},\n" for name in items)
    text = f"""/* GENERATED from lumilang-tools/packages/lumilangcheck/motion.json - do not edit.
 * Regenerate with:  python3 lumilang/motion.py header  */
#pragma once

#include <stdint.h>

/* The roles and the curves in motion.json's order: LUMILANG_MOTION_ROLES and LUMILANG_CURVES are indexed by these. */
typedef enum {{
{enum("LUMILANG_MOTION_", ROLES)}    LUMILANG_MOTION_ROLE_COUNT
}} lumilang_motion_role_t;

typedef enum {{
{enum("LUMILANG_CURVE_", CURVES)}}} lumilang_curve_t;

typedef struct {{ const char *name; uint16_t ms; uint8_t curve; }} lumilang_motion_row_t;

static const char *const LUMILANG_CURVES[] = {{{names(CURVES)}}};
static const lumilang_motion_row_t LUMILANG_MOTION_ROLES[] = {{
{rows}
}};
#define LUMILANG_FOLLOW_CAP_MS {FOLLOW["cap_ms"]}
#define LUMILANG_FOLLOW_TOLERANCE_PCT {int(round(FOLLOW["tolerance"] * 100))}
#define LUMILANG_PRESS_FLOOR_MS {DATA["press_floor_ms"]}
#define LUMILANG_TRANSITION_CAP_MS {CAP_MS}
#define LUMILANG_EASE_CAP_MS {EASE_CAP_MS}
#define LUMILANG_REVEAL_STAGGER_MS {REVEAL["stagger_ms"]}
#define LUMILANG_REVEAL_TOTAL_MS {REVEAL["total_ms"]}
{chr(10).join(f'#define LUMILANG_ROLE_{role.upper()}_MS {DATA["roles"][role].get("ms", 0)}' + chr(10) + f'#define LUMILANG_ROLE_{role.upper()}_CURVE LUMILANG_CURVE_{DATA["roles"][role]["curve"].upper().replace("-", "_")}' for role in ROLES)}
#define LUMILANG_FLOW_LOOP_MS_MIN {FLOW_LOOP[0]}
#define LUMILANG_FLOW_LOOP_MS_MAX {FLOW_LOOP[1]}
static const char *const LUMILANG_AMBIENT_KINDS[] = {{{names(AMBIENT_KINDS)}}};
static const uint8_t LUMILANG_CLASS_ANIMATES[] = {{{", ".join("1" if animates(d) else "0" for d in CLASSES)}}};
static const char *const LUMILANG_CLASS_NAMES[] = {{{names(CLASSES)}}};
"""
    return emit(text, out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("table", help="every role x display class")
    sub.add_parser("check", help="the model's own invariants")
    s = sub.add_parser("header", help="regenerate lumilang_motion_data.h")
    s.add_argument("out", nargs="?",
                   default=str(HERE.parent / "lumilang" / "engine" / "theme"
                               / "lumilang_motion_data.h"))
    a = ap.parse_args(argv)
    if a.cmd == "table":
        for d, role, ms, curve in table():
            print(f"{d:8} {role:11} {ms:5} {curve}")
        return 0
    if a.cmd == "check":
        return report("motion", check())
    header(a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
