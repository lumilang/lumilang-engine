"""A room example on the five TOUCH.md 13 boards, in each of its sample states: the checks the room examples share.

lumilangcheck accepts the document against each board's manifest; its laid-out tree - at rest, mid-motion and
every target held - has nothing clipped, off or starved, every grab a finger's width no other target's grab
shares, the targets the board is meant to have, and its widgets within the manifest's budget. @req UI-64 @req UI-65
"""
import sys
import tempfile
from json import dumps, loads
from pathlib import Path
from subprocess import run

LUMILANG = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(LUMILANG.parent / "tools" / "lumilangdump"))
import test_ha_dump as ha  # noqa: E402

MANIFEST = loads((LUMILANG / "manifest.example.json").read_text())
NODE = ["node", "--no-warnings", str(LUMILANG.parent / "node_modules/.bin/lumilangcheck")]


def panel(board):
    """A board as a manifest's `panel`."""
    size, dpi, shape = board
    w, h = (int(v) for v in size.split("x"))
    return {"w": w, "h": h, "dpi": dpi, "shape": shape}


def size_classes(board):
    """SPEC 4's classes for a board: its shape, its short side against 42 mm, its long side against 100 mm."""
    p = panel(board)
    short, long = (v * 25.4 / p["dpi"] for v in sorted((p["w"], p["h"])))
    return [c for c, on in (("round", p["shape"] == "round"), ("compact", short < 42), ("regular", 42 <= short <= 100),
                            ("wide", long > 100), ("portrait", p["h"] > p["w"]), ("landscape", p["w"] >= p["h"])) if on]


def manifest_for(board, tmp):
    """manifest.example.json as `board` would declare itself: its panel and its size classes."""
    path = tmp / f"manifest-{board[0]}-{board[2]}.json"
    path.write_text(dumps(dict(MANIFEST, panel=panel(board), classes=size_classes(board))))
    return path


def lumilangcheck(doc, manifest, state):
    """None if lumilangcheck accepts `doc` for `manifest` in `state`, else its last line."""
    r = run([*NODE, str(doc), "--manifest", str(manifest), "--state", str(state)], capture_output=True, text=True)
    return (r.stdout + r.stderr).strip().splitlines()[-1] if r.returncode else None


def state_findings(exe, doc, st, want, board, tmp):
    """One state's findings on one board, and the widgets it built (None if it would not render)."""
    state = loads(st.read_text())
    try:
        rest = ha.dump(exe, doc, board, state, 1000, tmp)
        ids = sorted(n["name"] for n in rest if ha.tappable(n))
        runs = {"rest": rest, "mid": ha.dump(exe, doc, board, state, 250, tmp),
                "pressed": ha.dump(exe, doc, board, state, 1000, tmp, press=ids)}
    except ha.Refused as e:
        return [e.args], None
    found = [(f"@{at}", *f) for at, nodes in runs.items() for f in ha.judge(nodes, board)]
    if set(ids) != want:
        found.append(("targets", f"{ids} != {sorted(want)}"))
    if len(rest) > MANIFEST["max_nodes"]:
        found.append(("budget", f"{len(rest)} widgets > {MANIFEST['max_nodes']}"))
    return found, len(rest)


def board_findings(exe, doc, states, targets, board, tmp):
    """Every finding on one board over every state, and the widget counts it built."""
    found, counts = [], set()
    man, want = manifest_for(board, tmp), targets(size_classes(board))
    for st in states:
        label = st.stem.split("-", 1)[1].removesuffix(".state")
        why = lumilangcheck(doc, man, st)
        got, widgets = state_findings(exe, doc, st, want, board, tmp)
        found += [(label, *f) for f in ([("lumilangcheck", why)] if why else []) + got]
        counts |= {widgets} - {None}
    return found, counts


def main(doc, targets):
    """Check `doc` against its `<name>-*.state.json` beside it; `targets(classes)` is the ids a board should offer."""
    doc = Path(doc)
    states = sorted(doc.parent.glob(f"{doc.parent.name}-*.state.json"))
    with tempfile.TemporaryDirectory(prefix="room") as scratch:
        exe, t, bad = ha.harness(), Path(scratch), 0
        for board in ha.BOARDS:
            found, counts = board_findings(exe, doc, states, targets, board, t)
            bad += len(found)
            print(f"{'FAIL' if found else 'ok  '}  {board[0]} {board[2]}: {'/'.join(map(str, sorted(counts)))} widgets, "
                  f"{len(found)} finding(s)", *("      " + " ".join(map(str, f)) for f in found), sep="\n")
    print(f"{doc.parent.name}: {bad} finding(s) over {len(ha.BOARDS)} boards and {len(states)} states")
    return 1 if bad else 0
