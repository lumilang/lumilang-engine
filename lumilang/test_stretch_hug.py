#!/usr/bin/env python3
# @req UI-7
# @req SEC-22
"""A row stretched across a col that hugs its width is never 0 wide, and still matches its siblings (#1117, #1230).

    python3 lumilang/test_stretch_hug.py

Alone in the col, the row was pct(100) of a width that did not count it: 0 wide,
so a tap on a child fired nothing. Beside a wider sibling it must still take that
width, and beside a narrower one keep its own. A `max-width` or a scroll changes
none of that; a fixed length is what its children stretch into, `grow` or not; and
a bound `%` is the written one at its value, built or patched; a patch that grows a
text in a hugging col resizes it and its shares. Needs
`python3 lumilang/render_harness/build.py`.
"""
import json
import re
import sys
import tempfile

import test_while as tw
from test_while import Run, fail, read_png
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc, read  # noqa: E402


def keys(ids, width, prefix="k", tap=False):
    """One 4 mm box per id; with `tap`, each fires its own `<id>.tap`."""
    return [{"type": "box", "id": f"{prefix}{i}", "width": width, "height": "4mm",
             **({"on": {"tap": f"{prefix}{i}.tap"}} if tap else {})} for i in ids]


def keys_doc(extra=()):
    row = {"type": "row", "id": "r", "gap": "2mm", "style": {"background-color": "accent"}, "children": keys((1, 2), "4mm", tap=True)}
    return {"lumilang": 1, "id": "rowbug", "root": {"type": "col", "padding": 40, "children": [*extra, row]}}


def row_width(r, doc):
    """The row's width on its middle line: the run of its fill from its left edge, in px."""
    out = r.png(doc, "--tick", 400)
    if not out:
        return None
    w, _, rows = read_png(out)
    line = rows[40 + 12]   # 40 px padding, half the 4 mm row at 150 dpi
    fill = line[41 * 3:41 * 3 + 3]
    return sum(1 for x in range(40, w) if line[x * 3:x * 3 + 3] == fill)


def taps(r, doc, what):
    """A tap on the first key of `doc` fires its verb."""
    r.png(doc, "--tap", "k1@100", "--tick", 400)
    if '"verb":"k1.tap"' not in r.log:
        fail(f"a tap on a key in {what} fires nothing")


def mm(v):
    return round(v * 150 / 25.4)


def boxes(r, doc, steps=None):
    """Every named node's box after the last --state step, and how many times the screen was built."""
    argv = ["--tick", 400, "--dump", r.tmp / "tree.json"]
    if steps:
        argv += ["--state", r.state("steps", steps), "--step-ms", 100, "--builds"]
    if not r.png(doc, *argv):
        return {}, None
    built = re.search(r"@@BUILDS (\d+)", r.err)
    tree = json.loads((r.tmp / "tree.json").read_text())["nodes"]
    return {n["name"]: n for n in tree if n["name"]}, int(built.group(1)) if built else None


def key_row(extra, sibling=None):
    """Two keys in a row (`extra` on the row) in a col that hugs, alone or beside a box `sibling` wide."""
    box = [{"type": "box", "id": "s", "width": sibling, "height": "1mm"}] if sibling else []
    return {"lumilang": 1, "id": "bounded", "root": {"type": "col", "padding": 10, "children": [
        {"type": "col", "id": "o", "width": "hug", "children": [
            {"type": "row", "id": "r", **extra, "children": keys((1, 2), "4mm", tap=True)}, *box]}]}}


def check_fixed_with_grow(r):
    """A stated length is what its children stretch into: a row of keys wider than it is cut to it, never spilled."""
    for grow in ({}, {"grow": 1}):
        col = {"type": "col", "id": "c", "width": "60mm", **grow, "children": [
            {"type": "row", "id": "keys", "children": keys(range(5), "16mm")}]}
        doc = {"lumilang": 1, "id": "fixed", "root": {"type": "col", "padding": 10, "children": [
            {"type": "row", "id": "outer", "width": "hug", "children": [col]}]}}
        b, _ = boxes(r, doc)
        if b and b["keys"]["w"] > min(b["c"]["w"], mm(60)) + 2:
            fail(f"a row of keys in a 60 mm col{' with grow' if grow else ''} in a hugging row is {b['keys']['w']} px "
                 f"in a col of {b['c']['w']} px: cut to the col, never wider")


def check_max_and_scroll(r):
    """A row with a `max-width` or a scroll is never 0 wide alone in a hugging col, and still takes a sibling's width up to its max."""
    content = boxes(r, key_row({"width": "hug"}))[0]["r"]["w"]
    for what, extra in (("max-width 30mm", {"max-width": "30mm"}), ("scroll x", {"scroll": "x"})):
        alone = boxes(r, key_row(extra))[0]["r"]["w"]
        if alone < content:
            fail(f"a row with {what} alone in a hugging col is {alone} px, its content {content} px")
        taps(r, key_row(extra), f"a row with {what} alone in a hugging col")
    got = [boxes(r, key_row(extra, sib))[0]["r"]["w"] for extra, sib in
           (({"max-width": "30mm"}, "20mm"), ({"max-width": "30mm"}, "50mm"), ({"scroll": "x"}, "50mm"))]
    if any(abs(g - mm(want)) > 2 for g, want in zip(got, (20, 30, 50))):
        fail(f"beside a 20 mm sibling max 30 mm takes 20, beside 50 mm it stops at 30, a scroll takes 50 (mm): {got} px")


def bound_doc(width, sibling):
    """`width` on a row and on a col holding a row of wide keys, in a col that hugs."""
    kids = [{"type": "row", "id": "r", "width": width, "children": keys(range(2), "16mm", "a")},
            {"type": "col", "id": "p", "width": width, "children": [
                {"type": "row", "id": "wide", "children": keys(range(5), "16mm", "b")}]}]
    if sibling:
        kids.append({"type": "box", "id": "s", "width": "20mm", "height": "1mm"})
    return {"lumilang": 1, "id": "bound", "root": {"type": "col", "padding": 10, "children": [
        {"type": "col", "id": "o", "width": "hug", "children": kids}]}}


def check_bound(r):
    """A bound `%` is the written one at its value, built or patched (to a px): 30% to 100% and back land where a document at that value does."""
    bound = calc("w * 1%")
    for sibling in (False, True):
        for was, now in ((30, 100), (100, 30)):
            written = boxes(r, bound_doc(f"{now}%", sibling))[0]
            built = boxes(r, bound_doc(bound, sibling), [{"w": now}])[0]
            patched, builds = boxes(r, bound_doc(bound, sibling), [{"w": was}, {"w": now}])
            where = f"{'beside a 20 mm sibling' if sibling else 'alone'}, {was}% to {now}%"
            if builds != 1:
                fail(f"a bound % {where} was built {builds} times, not patched")
            for what, got in (("built at", built), ("patched", patched)):
                off = {k: (got[k]["w"], written[k]["w"]) for k in ("o", "r", "p", "wide") if abs(got[k]["w"] - written[k]["w"]) > 1}
                if off:
                    fail(f"a bound % {what} {now}% {where} is not the written {now}% (px, written): {off}")


def content_doc():
    """A col that hugs, with a `%` share, a bound text in it and one a row deeper."""
    return {"lumilang": 1, "id": "grows", "root": {"type": "col", "padding": 10, "children": [
        {"type": "col", "id": "o", "width": "hug", "children": [
            {"type": "label", "id": "t", "text": read("t")},
            {"type": "row", "id": "n", "children": [{"type": "label", "id": "u", "text": read("u")}]},
            {"type": "box", "id": "half", "width": "50%", "height": "2mm"}]}]}}


def check_content_patch(run):
    """A hugging col with a `%` share follows a patch that lengthens a text in it, directly or a row deeper, as a build
    at that text does."""
    short, now = {"t": "ab", "u": "cd"}, "a much longer line of text"
    for key in ("t", "u"):
        built, _ = boxes(run, content_doc(), [{**short, key: now}])
        patched, builds = boxes(run, content_doc(), [short, {**short, key: now}])
        if builds != 1:
            fail(f"a hugging col patched at {key} was built {builds} times, not patched")
        off = {name: (patched[name]["w"], built[name]["w"]) for name in ("o", "half")
               if abs(patched[name]["w"] - built[name]["w"]) > 1}
        if off:
            fail(f"a hugging col patched at {key} keeps its old size (px, as built): {off}")


def wrap_doc(wrapping, outer="fill", box="{side}"):
    """Six chips in a wrapping row `wrapping` beside a box `box` wide, in a row `outer` wide that hugs their height."""
    chips = [{"type": "box", "id": f"c{chip}", "width": "10mm", "height": "5mm"} for chip in range(6)]
    return {"lumilang": 1, "id": "wraps", "root": {"type": "col", "width": "fill", "children": [
        {"type": "row", "width": outer, "children": [
            {"type": "row", "id": "r", "wrap": True, **wrapping, "children": chips},
            {"type": "box", "width": box, "height": "5mm"}]}]}}


def check_wrap_tracks(run):
    """A wrapping row is as high as its tracks at its width, built, and after a patch that widens it so it wraps less:
    a weight its max-width holds, a free weight, and a row a percent of its parent wide."""
    held, free = {"grow": 1, "max-width": "25mm"}, {"grow": 1}
    for what, doc, steps in (("held built", wrap_doc(held), [{"side": 20}]), ("held patched", wrap_doc(held), [{"side": 200}, {"side": 20}]),
                             ("free patched", wrap_doc(free), [{"side": 200}, {"side": 150}]),
                             ("percent patched", wrap_doc({"width": "50%"}, "{side}", "5mm"), [{"side": 180}, {"side": 300}])):
        named, _ = boxes(run, doc, steps)
        if "r" not in named:
            fail(f"wrap {what}: no row in the dump")
            continue
        row, bottom = named["r"], max(named[f"c{chip}"]["y"] + named[f"c{chip}"]["h"] for chip in range(6))
        if abs(row["y"] + row["h"] - bottom) > 1:
            fail(f"wrap {what}: the row is {row['h']} px high, its tracks end {bottom - row['y']} px down")


def main():
    if not tw.BIN.exists():
        print(f"test_stretch_hug: {tw.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        r = Run(tmp)
        taps(r, keys_doc(), "a row alone in a hugging col")
        wide = {"type": "box", "width": "30mm", "height": "1mm"}
        with_wide = keys_doc([wide])
        with_wide["root"]["children"].reverse()   # the row first, so its line is where row_width() reads
        alone, beside = row_width(r, keys_doc()), row_width(r, with_wide)
        pct = keys_doc()
        pct["root"]["children"][0]["width"] = "100%"
        taps(r, pct, "a row written width 100% alone in a hugging col")
        if not alone or not beside or beside < alone + 50:
            fail(f"the row alone is {alone} px, beside a 30 mm sibling {beside} px: it should take the sibling's width")
        check_fixed_with_grow(r)
        check_max_and_scroll(r)
        check_bound(r)
        check_content_patch(r)
        check_wrap_tracks(r)
    print(f"stretch into hug: {len(tw.FAILS)} failure(s)")
    return 1 if tw.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
