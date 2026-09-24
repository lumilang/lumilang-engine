#!/usr/bin/env python3
# @req UI-42
"""
lumilangcheck.py's expr_node_count()/check_expr(), asked the way every other
check in this file is: fixtures with a known answer, and an assertion the
checker gives it.

The one property worth more than the rest here is PARITY: expr_node_count()
is a from-scratch Python reimplementation of panel/main/lumilang_expr.inc's
own recursive-descent compiler, in the same "two implementations, shared
numbers, no shared code" shape theme.py already has for UI-11 - and the
whole reason it exists is so a document over budget is refused here,
before a device ever sees it, the same way count_nodes() already refuses
an over-budget `each`. If the two ever disagree about a count, one side
accepts an expression the other refuses, which is the exact "a list of
rooms passes here and is refused by the panel" failure count_nodes()'s
own docstring warns against, aimed at this budget instead.

The fixture list below is intentionally the SAME STRINGS
panel/test/test_lumilang_expr.c's fixture_parity() asserts against the real
C compiler - restated here as data because there is no C<->Python bridge
to share it through, exactly the shape VIRT_VIEW_LINES/EXPR_MAX_NODES
themselves are already restated in. Keep the two lists in sync by hand;
a mismatch between them is the bug this whole test exists to catch.

Runs on a host in milliseconds. No toolchain, no emulator, no board.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from lumilangcheck import (EXPR_MAX_NODES, EXPR_MAX_NAMES, ExprError, check_expr,
                        expr_node_count, _points_expr_desugar, points_expr_node_count,
                        _check_h_expr, H_EXPR_REFUSED_NAMES, RESERVED_EXPR_NAMES)

# Mirrors panel/test/test_lumilang_expr.c's fixture_parity() list exactly.
PARITY_FIXTURES = [
    ("1", 1),
    ("1+2", 3),
    ("1+2*3", 5),
    ("i % 5 == 0 ? 100 : 1", 8),
    ("clamp(cos(i*360/total)*0.5+0.5,0,1)", 13),
    ("rand(i)", 2),
    ("-5mm", 2),
    ("a+b+c+d", 7),
    ("i % 5 == 0 ? clamp(cos(i * 360 / total) * 0.5 + 0.5, 0, 1) : 0", 20),
]


def test_parity_with_c(fail):
    for src, want in PARITY_FIXTURES:
        got = expr_node_count(src)
        if got != want:
            fail(f"expr_node_count({src!r}) = {got}, want {want} to match "
                f"panel/test/test_lumilang_expr.c's fixture_parity()")


def test_caps_match_c_and_js(fail):
    """lumilang_expr.h's caps, restated here and in lumiexpr.js (lumilangcheck.js's
    and the docs editor's). #829 raised the C and Python caps to 64/8; the
    JS port kept 24/4 and refused a 64-node-legal document in CI."""
    root = Path(__file__).resolve().parent.parent
    h = (root / "panel/main/lumilang_expr.h").read_text()
    js = (root / "lumilang/lumiexpr.js").read_text()
    for c_name, js_name, py in (("LUMIEXPR_MAX_INSTR", "EXPR_MAX_NODES", EXPR_MAX_NODES),
                                ("LUMIEXPR_MAX_NAMES", "EXPR_MAX_NAMES", EXPR_MAX_NAMES)):
        c = int(re.search(rf"#define {c_name}\s+(\d+)", h).group(1))
        j = int(re.search(rf"export const {js_name} = (\d+);", js).group(1))
        if not c == j == py:
            fail(f"{c_name}={c} (lumilang_expr.h), {js_name}={j} (lumiexpr.js), "
                 f"{py} (lumilangcheck.py) - all three must agree")


def test_precedence_chain_is_counted_flat(fail):
    """The mod -> comparison -> ternary chain the brief names directly:
    every operator in it is exactly one node, regardless of nesting depth
    in the source text, because the count is of AST nodes, not characters."""
    got = expr_node_count("i % 5 == 0 ? 100 : 1")
    # i, 5, %, 0, ==, 100, 1, ternary
    if got != 8:
        fail(f"'i %% 5 == 0 ? 100 : 1' should count 8 nodes, got {got}")


def test_cap_boundary(fail):
    at_cap = "+".join(["1"] * ((EXPR_MAX_NODES + 1) // 2))
    n = expr_node_count(at_cap)
    if n > EXPR_MAX_NODES:
        fail(f"the constructed at-cap fixture actually counted {n} nodes, "
            f"over EXPR_MAX_NODES ({EXPR_MAX_NODES}) - fixture is wrong, "
            f"not the checker")
    problems = []
    check_expr(at_cap, "test", problems)
    if problems:
        fail(f"an expression at exactly the cap must not be refused: {problems}")

    over_cap = "+".join(["1"] * (EXPR_MAX_NODES + 4))
    problems = []
    check_expr(over_cap, "test", problems)
    kinds = {kind for kind, _ in problems}
    if "budget" not in kinds:
        fail("an expression over the cap must be refused with a 'budget' problem")


def test_malformed_is_refused_not_raised_uncaught(fail):
    cases = ["", "1 +", "(1 + 2", "1 + 2)", "1 ? 2", "min(1)", "min(1,2,3)",
            "nope(1)", "5cm", "5px", "@"]
    for src in cases:
        try:
            expr_node_count(src)
            fail(f"{src!r} should raise ExprError, parsed cleanly instead")
        except ExprError:
            pass
        problems = []
        check_expr(src, "test", problems)
        kinds = {kind for kind, _ in problems}
        if "expr" not in kinds:
            fail(f"check_expr({src!r}, ...) should append an 'expr' problem")


def test_percent_vs_mod_adjacency(fail):
    # "50%" is one literal node; "50 % 3" is three nodes (50, mod, 3).
    if expr_node_count("50%") != 1:
        fail("'50%' (no space) should be a single percent-literal node")
    if expr_node_count("50 % 3") != 3:
        fail("'50 % 3' (space before %) should be 50, 3, and the mod operator")


def test_px_suffix_is_refused(fail):
    # This schema has no "px" - a bare number already means pixels
    # everywhere else in lumilang.schema.json; inventing a suffix for the
    # default would read as a second spelling of the same thing.
    try:
        expr_node_count("5px")
        fail("'5px' should be refused: this schema has no px suffix")
    except ExprError:
        pass


# Mirrors points_expr_desugar() (panel/main/lumilang_style.inc) - both the
# desugared TEXT and the resulting node count, verified against the real
# C function directly (a small standalone harness compiling the extracted
# points_expr_desugar()/_number()/match_suffix() functions, not this
# file's own reasoning about what they should do). @req UI-43
POINTS_EXPR_PARITY_FIXTURES = [
    ("8vw", "(8*vw)", 3),
    ("20vh", "(20*vh)", 3),
    ("10mm", "(10*mm)", 3),
    ("30%", "(30*pct)", 3),
    ("level + vw", "level + vw", 3),
    ("vh*(100 - level)", "vh*(100 - level)", 5),
    ("1.5vw", "(1.5*vw)", 3),
    ("clamp(cos(i*360/total)*0.5+0.5,0,1)", "clamp(cos(i*360/total)*0.5+0.5,0,1)", 13),
    ("-5mm", "-(5*mm)", 4),
    ("50 % 3", "50 % 3", 3),
]


def test_points_expr_parity_with_c(fail):
    for src, want_text, want_count in POINTS_EXPR_PARITY_FIXTURES:
        got_text = _points_expr_desugar(src)
        if got_text != want_text:
            fail(f"_points_expr_desugar({src!r}) = {got_text!r}, want "
                f"{want_text!r} to match points_expr_desugar()")
        got_count = points_expr_node_count(src)
        if got_count != want_count:
            fail(f"points_expr_node_count({src!r}) = {got_count}, want "
                f"{want_count}")


# --- h-expr (UI-41): a box's bound `h`, the one $defs/binding consumer the
# schema scopes the `expr` arm to - `_check_h_expr()`'s own two jobs. -------

def _h_expr_kinds(expr):
    """The set of problem `kind`s `_check_h_expr()` reports for one `expr`
    string - every case below reduces to "compile it, read back which kind
    of refusal fired", so it is one helper rather than three near-identical
    copies."""
    problems = []
    _check_h_expr("root/box.h", {"expr": expr}, problems)
    return {kind for kind, _ in problems}


def test_h_expr_cap_and_malformed_reuse_check_expr(fail):
    """`_check_h_expr()` is `check_expr()` (unused before UI-41 - no other
    schema property carried a global-`%` expression string) plus one more
    refusal; the cap and malformed-syntax cases need no fixture of their
    own beyond proving the plumbing actually calls it."""
    if "expr" not in _h_expr_kinds("1 +"):
        fail("a malformed h-expr should be refused with an 'expr' problem")

    over_cap = "+".join(["1"] * (EXPR_MAX_NODES + 4))
    if "budget" not in _h_expr_kinds(over_cap):
        fail("an h-expr over the node cap should be refused with a "
            "'budget' problem")

    many_names = "+".join(f"n{i}" for i in range(EXPR_MAX_NAMES + 2))
    if "expr" not in _h_expr_kinds(many_names):
        fail("an h-expr over the distinct-name budget should be refused "
            "with an 'expr' problem")


def test_h_expr_refuses_reserved_names(fail):
    """UI-41's own new refusal: `tick`/`progress`/`vw`/`vh`/`mm`/`pct` have
    no per-frame or resize trigger on a plain box's bound `h`, unlike a
    `line`'s own points - referencing one here would compile and run and
    then sit frozen between state changes, so it is refused by name."""
    for name in sorted(H_EXPR_REFUSED_NAMES):
        problems = []
        _check_h_expr(f"root/box.h[{name}]", {"expr": name}, problems)
        if not any(name in msg for kind, msg in problems if kind == "schema"):
            fail(f"an h-expr referencing {name!r} should be refused by name, "
                f"got {problems}")

    problems = []
    _check_h_expr("root/box.h[ok]", {"expr": "rail - tilt"}, problems)
    if problems:
        fail(f"an h-expr over ordinary state keys should not be refused: "
            f"{problems}")


def test_h_expr_i_total_refused_outside_repeat_allowed_inside(fail):
    """UI-47's one carve-out in UI-41's own refusal: `i`/`total` stay
    refused with no `in_repeat` argument (every pre-UI-47 call site, and
    any node outside a `repeat` template), and are allowed once
    `in_repeat=True` - the other four reserved names (`tick`, `progress`,
    `vw`, `vh`, `mm`, `pct` via RESERVED_EXPR_NAMES) stay refused either
    way, since `repeat` gives `h` no new per-frame or resize trigger."""
    for name in ("i", "total"):
        outside = _h_expr_kinds(name)
        if "schema" not in outside:
            fail(f"an h-expr referencing {name!r} with no in_repeat should "
                f"still be refused, got {outside}")

        problems = []
        _check_h_expr(f"root/box.h[{name}]", {"expr": name}, problems,
                      in_repeat=True)
        if problems:
            fail(f"an h-expr referencing {name!r} INSIDE a repeat template "
                f"should not be refused, got {problems}")

    for name in RESERVED_EXPR_NAMES:
        problems = []
        _check_h_expr(f"root/box.h[{name}]", {"expr": name}, problems,
                      in_repeat=True)
        if not any(kind == "schema" for kind, _ in problems):
            fail(f"{name!r} has no per-frame/resize trigger on `h` even "
                f"inside a repeat template, and should still be refused; "
                f"got {problems}")


def main():
    bad = []

    def fail(msg):
        bad.append(msg)

    for t in (test_parity_with_c, test_caps_match_c_and_js, test_precedence_chain_is_counted_flat,
             test_cap_boundary, test_malformed_is_refused_not_raised_uncaught,
             test_percent_vs_mod_adjacency, test_px_suffix_is_refused,
             test_points_expr_parity_with_c,
             test_h_expr_cap_and_malformed_reuse_check_expr,
             test_h_expr_refuses_reserved_names,
             test_h_expr_i_total_refused_outside_repeat_allowed_inside):
        t(fail)

    print(f"lumilangcheck expr: {len(PARITY_FIXTURES)} parity fixture(s), "
         f"{len(POINTS_EXPR_PARITY_FIXTURES)} points-expr parity fixture(s), "
         f"EXPR_MAX_NODES={EXPR_MAX_NODES}")
    for msg in bad:
        print("\nFAIL " + msg)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
