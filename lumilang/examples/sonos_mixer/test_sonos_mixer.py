#!/usr/bin/env python3
"""sonos_mixer on the five TOUCH.md 13 boards, with 3, 6 and 12 speakers.

    python3 lumilang/examples/sonos_mixer/test_sonos_mixer.py

Per board and state: lumilangcheck accepts the document against that board's
manifest; render_harness-lumilangdump lays it out at rest, mid-motion and with
every target held, and no node is clipped, off its scroller, starved, short
of a glyph or sharing a grown grab (tools/lumilangdump/test_ha_dump.py's
judgements); uicheck finds no error in harness.py's tree; an available
speaker's fader and play key take a finger, an unavailable or hidden one's
do not; and the strips side by side are the bank's width over the strip's
floor, the rest scrolling. Needs node_modules and the host harness (LVGL).
@req UI-65
"""
import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent.parent.parent
sys.path[:0] = [str(ROOT / "tools" / "lumilangdump"), str(ROOT / "lumilang" / "render_harness"), str(ROOT / "lumilang"),
                str(HERE)]
import build  # noqa: E402
import generate  # noqa: E402
import uicheck  # noqa: E402
from test_ha_dump import BOARDS, Refused, dump, judge, tappable  # noqa: E402

DOC = HERE / "sonos_mixer.lumi.json"
STATES = {n: HERE / f"sonos_mixer{'' if n == 6 else f'.{n}'}.state.json" for n in (3, 6, 12)}
MANIFEST = json.loads((ROOT / "lumilang" / "manifest.example.json").read_text())
# The carrier's manifest, not this document, is what TOUCH-14 grades.
NOT_THE_DOCUMENT = {"TOUCH-14"}


def manifest(board, tmp):
    """manifest.example.json for this board: its panel and the size classes SPEC section 4 gives it."""
    size, dpi, shape = board
    w, h = map(int, size.split("x"))
    short, long_ = (min(w, h) * 25.4 / dpi, max(w, h) * 25.4 / dpi)
    cls = ["round"] * (shape == "round") + ["compact" if short < 42 else "regular"] + ["wide"] * (long_ > 100)
    cls.append("portrait" if h > w else "landscape")
    p = tmp / f"manifest-{size}.json"
    p.write_text(json.dumps(dict(MANIFEST, panel={"w": w, "h": h, "dpi": dpi, "shape": shape}, classes=cls)))
    return p


def lumilangcheck(board, n, tmp):
    r = subprocess.run(["node", "--no-warnings", str(ROOT / "node_modules" / ".bin" / "lumilangcheck"), str(DOC),
                        "--manifest", str(manifest(board, tmp)), "--state", str(STATES[n])],
                       capture_output=True, text=True)
    return [] if r.returncode == 0 else [f"lumilangcheck refuses it: {r.stdout.strip()[-300:]}"]


def side_by_side(nodes, board, n):
    """Strips wholly inside the bank's viewport: its width over the strip's floor, one a page on a round panel."""
    bank = next(x for x in nodes if x.get("name") == "bank")
    strips = [x for x in nodes if x.get("name") in {f"s{k}" for k in range(1, n + 1)}]
    shown = sum(1 for s in strips if s["x"] >= bank["x"] and s["x"] + s["w"] <= bank["x"] + bank["w"])
    px = lambda mm: math.ceil(mm * board[1] / 25.4)   # noqa: E731
    fit = 1 if board[2] == "round" else (bank["w"] + px(1.5)) // (px(float(generate.STRIP_MIN[:-2])) + px(1.5))
    return [] if shown == min(n, fit) else [f"{shown} strip(s) side by side, the width fits {min(n, fit)}"]


def targets(nodes, board, state):
    """Each available speaker's fader and play key, and its select key off a round panel; an unavailable
    speaker's select key only; nothing past `n`; the detail row's treble and play key while `sok`."""
    n, names = state["n"], {x["name"] for x in nodes if tappable(x)}
    pick = ("pick",) if board[2] == "rect" else ()
    want = {f"s{k}.{t}" for k in range(1, n + 1) for t in ("vol", "play", *pick) if state[f"s{k}.ok"] or t == "pick"}
    want |= {"treble", "splay"} if pick and state["sok"] else set()
    have = {x for x in names if x.split(".")[0] in {"treble", "splay", *(f"s{k}" for k in range(1, generate.SLOTS + 1))}}
    return [f"targets missing {sorted(want - have)}"] * bool(want - have) + [f"targets not wanted {sorted(have - want)}"] * bool(have - want)


def graded(board, n, tmp):
    """uicheck's errors on harness.py's tree of this board."""
    size, dpi, shape = board
    prefix = tmp / f"ui-{size}-{n}"
    r = subprocess.run([sys.executable, str(ROOT / "plugin" / "host" / "harness.py"), "render", "clock-face",
                        "--doc", str(DOC), "--state", str(STATES[n]), "--size", size, "--dpi", str(dpi),
                        "--shape", shape, "--nav", "gesture", "--tick", "1000", "--seed", "1", "--dump", str(prefix)],
                       capture_output=True, text=True, cwd=str(ROOT))
    if r.returncode:
        return [f"harness.py refused it: {r.stderr.strip()[-300:]}"]
    found = [f for f in uicheck.run(uicheck.load(f"{prefix}-{size}.json")) if f.rule not in NOT_THE_DOCUMENT]
    return [f"uicheck: {e}" for e in uicheck.errors(found)]


def check(exe, board, n, tmp):
    bad = lumilangcheck(board, n, tmp) + graded(board, n, tmp)
    state = json.loads(STATES[n].read_text())
    try:
        rest = dump(exe, DOC, board, state, 1000, tmp)
        held = sorted({x["name"] for x in rest if tappable(x)})
        runs = [rest, dump(exe, DOC, board, state, 250, tmp), dump(exe, DOC, board, state, 1000, tmp, held)]
    except Refused as e:
        return bad + [f"render {e.args[0]}: {e.args[1]}"]
    bad += sorted({f"{node} {j} {detail}" for nodes in runs for node, j, detail in judge(nodes, board)})
    return bad + side_by_side(rest, board, n) + targets(rest, board, state)


def main():
    if {"-h", "--help"} & set(sys.argv[1:]):
        print(__doc__.strip())
        return 0
    build.main(extra_srcs=[ROOT / "tools" / "lumilangdump" / "lumilangdump.c"], variant="-lumilangdump")
    exe = build.BUILD / "render_harness-lumilangdump"
    failed = 0
    with tempfile.TemporaryDirectory() as t:
        for board in BOARDS:
            for n in STATES:
                bad = check(exe, board, n, Path(t))
                failed += len(bad)
                print(f"{'FAIL' if bad else 'ok  '} {board[0]} {board[2]} @ {board[1]} dpi, {n} speakers")
                for b in bad:
                    print(f"      {b}")
    print(f"sonos_mixer: {'clean on the five boards' if not failed else f'{failed} finding(s)'}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
