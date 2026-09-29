#!/usr/bin/env python3
# @req UI-7
"""A row stretched across a col that hugs its width is never 0 wide, and still matches its siblings (#1117).

    python3 lumilang/test_stretch_hug.py

Alone in the col, the row was pct(100) of a width that did not count it: 0 wide,
so a tap on a child fired nothing. Beside a wider sibling it must still take that
width, and beside a narrower one keep its own. Needs `python3 lumilang/render_harness/build.py`.
"""
import sys
import tempfile

import test_while as tw
from test_while import Run, fail, read_png


def keys_doc(extra=()):
    keys = [{"type": "box", "id": f"k{i}", "width": "4mm", "height": "4mm", "on": {"tap": f"k{i}.tap"}} for i in (1, 2)]
    row = {"type": "row", "id": "r", "gap": "2mm", "style": {"background_color": "accent"}, "children": keys}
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


def main():
    if not tw.BIN.exists():
        print(f"test_stretch_hug: {tw.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        r = Run(tmp)
        r.png(keys_doc(), "--tap", "k1@100", "--tick", 400)
        if '"verb":"k1.tap"' not in r.log:
            fail(f"a tap on a key in a row alone in a hugging col fires nothing: {r.log.strip()[-300:]}")
        wide = {"type": "box", "width": "30mm", "height": "1mm"}
        with_wide = keys_doc([wide])
        with_wide["root"]["children"].reverse()   # the row first, so its line is where row_width() reads
        alone, beside = row_width(r, keys_doc()), row_width(r, with_wide)
        pct = keys_doc()
        pct["root"]["children"][0]["width"] = "100%"
        r.png(pct, "--tap", "k1@100", "--tick", 400)
        if '"verb":"k1.tap"' not in r.log:
            fail("a row written width 100% alone in a hugging col is still 0 wide")
        if not alone or not beside or beside < alone + 50:
            fail(f"the row alone is {alone} px, beside a 30 mm sibling {beside} px: it should take the sibling's width")
    print(f"stretch into hug: {len(tw.FAILS)} failure(s)")
    return 1 if tw.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
