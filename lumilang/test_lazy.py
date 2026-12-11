#!/usr/bin/env python3
# @req FMT-15
"""A split document draws what the whole one draws, on every screen, reached by the taps a person would make.

    python3 lumilang/test_lazy.py

Each multi-page example is packed with `lumilangpack pack --screens` and rendered by render_harness four ways: the
document itself (`--doc`), the bundle with every screen joined (`--split`), a screen at a time (`--split --lazy`)
and a screen at a time with room for one more (`--budget`, so screens are dropped and read again). For every screen,
the taps that reach it from the state's own screen through every screen before it, then the PNG of each way compared byte for
byte; the lazy ways also report on stderr that they read pieces (`@@LAZY`). Needs `python3
lumilang/render_harness/build.py`.
"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
BIN = HERE / "render_harness" / "build" / "render_harness"
EX = HERE / "examples"
sys.path.insert(0, str(ROOT / "tools" / "lumilangpack"))
import lumilangpack  # noqa: E402
import lumilangsplit  # noqa: E402
from lumibundle import parse  # noqa: E402
sys.path.insert(0, str(HERE))
import libdoc  # noqa: E402

# example: (size, the tap target that shows each screen, in screen order)
CASES = {
    "torture_home": ("800x600", ["k1", "k2", "k3", "k4", "k5", "k6"]),
    "pages": ("480x320", ["dot1", "dot2", "dot4", "dot5"]),
    "pages_sonos": ("480x320", ["dot1", "dot2", "dot4", "dot5"]),
}
WAYS = {"doc": [], "split": ["--split"], "lazy": ["--split", "--lazy"], "budget": ["--split", "--lazy", "--budget", "1"]}


def render(doc, size, state, taps, extra, out):
    tap = ",".join(f"{t}@{100 * (i + 1)}" for i, t in enumerate(taps))
    cmd = [str(BIN), "--doc", str(doc), "--size", size, "--state", str(state), "--out", str(out), *extra]
    if tap:
        cmd += ["--tap", tap]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    if r.returncode:
        raise RuntimeError(f"{' '.join(cmd)}: {r.stderr[-800:]}")
    m = re.search(r"@@LAZY joins=(\d+) pieces=(\d+) failed=(\d+) evicted=(\d+)", r.stderr)
    return out.read_bytes(), m and tuple(map(int, m.groups()))


def sent(name, folder):
    """The example as a panel is sent it: its `use` inlined and its `scale`, `ticks` and `needle` lowered, in `folder`."""
    return libdoc.resolved_path(EX / name / f"{name}.lumi.json", folder)


def one_screen(name, k, tmp, bundle, n_screens, before):
    """Screen k of `name`, reached by tapping through every screen up to it, four ways; its PNG, or None on failure."""
    size, keys = CASES[name]
    doc, state = sent(name, tmp), EX / name / f"{name}.state.json"
    taps = keys[:k + 1]   # from the state's own screen, every screen up to this one
    got = {way: render(doc if way == "doc" else bundle, size, state, taps, extra, tmp / f"{name}-{k}-{way}.png")
           for way, extra in WAYS.items()}
    same = all(png == got["doc"][0] for png, _ in got.values())
    lazy, budget = got["lazy"][1] or (0, 0, 1, 0), got["budget"][1] or (0, 0, 1, 0)   # none: a failure
    read_ok = lazy[2] == 0 == budget[2] and 1 <= lazy[1] <= k + 2 and (got["split"][1] or (0, 0))[1] == n_screens
    moved = got["doc"][0] != before   # the taps did reach another screen
    ok = same and moved and read_ok
    print(f"{'ok  ' if ok else 'FAIL'} {name} screen {k + 1} after {len(taps)} taps: pixels "
          f"{'identical' if same else 'DIFFER'} in all four ways{'' if moved else ', the SAME as the screen before'}; "
          f"lazy read {lazy[1]} piece(s) in {lazy[0]} join(s), budget 1 B evicted {budget[3]}")
    return got["doc"][0] if ok else None


def server_steps(tmp):
    """A server state naming another screen (a patch, not a tap) reaches it the same way."""
    name = "pages"
    size, _ = CASES[name]
    doc = sent(name, tmp)
    st = json.loads((EX / name / f"{name}.state.json").read_text())
    steps = tmp / "steps.json"
    steps.write_text(json.dumps([dict(st, page=1), dict(st, page=4), dict(st, page=2)]))
    bundle = tmp / "steps.fbnd"
    bundle.write_bytes(lumilangpack.build(json.loads(doc.read_text()), screens=True))
    want, _ = render(doc, size, steps, [], [], tmp / "steps-doc.png")
    got, st_lazy = render(bundle, size, steps, [], ["--split", "--lazy"], tmp / "steps-lazy.png")
    ok = got == want and st_lazy is not None and st_lazy[1] >= 2 and st_lazy[2] == 0
    print(f"{'ok  ' if ok else 'FAIL'} server states to pages 1, 4, 2: pixels {'identical' if got == want else 'DIFFER'}, "
          f"lazy read {st_lazy and st_lazy[1]} piece(s)")
    return not ok


def main():
    if not BIN.exists():
        print(f"FAIL {BIN} is not built: python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(tempfile.mkdtemp())
    fails = 0
    for name, (_, keys) in CASES.items():
        doc = json.loads(sent(name, tmp).read_text())
        bundle = tmp / f"{name}.fbnd"
        bundle.write_bytes(lumilangpack.build(doc, screens=True))
        n_screens = len(json.loads(lumilangsplit.fragments(doc)["doc/index"])["screens"])
        before = None
        for k in range(len(keys)):
            before = one_screen(name, k, tmp, bundle, n_screens, before)
            fails += before is None
    fails += server_steps(tmp)
    fails += broken_piece(tmp)
    return 1 if fails else 0


def broken_piece(tmp):
    """A screen whose piece does not decode is left out, counted once, never read again; the others are untouched."""
    name = "pages"
    size, _ = CASES[name]
    doc = sent(name, tmp)
    state = EX / name / f"{name}.state.json"
    good = lumilangpack.build(json.loads(doc.read_text()), screens=True)
    body = next(e.body for e in parse(good)[1] if e.name == "doc/screen/p4")   # deflated: checked when decoded
    at = good.find(body) + len(body) // 2
    bad = tmp / "broken.fbnd"
    bad.write_bytes(good[:at] + bytes([good[at] ^ 0xFF]) + good[at + 1:])
    to_p4 = ["dot1", "dot4"]
    want_p1, _ = render(doc, size, state, ["dot1"], [], tmp / "b-p1.png")
    got_p1, _ = render(bad, size, state, ["dot1"], ["--split", "--lazy"], tmp / "b-lazy-p1.png")
    want_p4, _ = render(doc, size, state, to_p4, [], tmp / "b-p4.png")
    got_p4, st = render(bad, size, state, to_p4 + ["dot1", "dot4"], ["--split", "--lazy"], tmp / "b-lazy-p4.png")
    ok = got_p1 == want_p1 and got_p4 != want_p4 and st is not None and st[2] == 1
    print(f"{'ok  ' if ok else 'FAIL'} a broken piece: other screens identical {got_p1 == want_p1}, its screen drawn "
          f"empty {got_p4 != want_p4}, failures counted {st and st[2]} over two visits (1: never retried)")
    return not ok


if __name__ == "__main__":
    sys.exit(main())
