"""A room example on the five TOUCH.md 13 boards, in each of its sample states: the checks the room examples share.

lumilangcheck accepts the document against each board's manifest; its laid-out tree - at rest, mid-motion and
every target held - has nothing clipped, off or starved, every grab a finger's width no other target's grab
shares, the targets the board is meant to have, and its widgets within the manifest's budget. @req UI-64 @req UI-65
"""
import sys
import tempfile
from json import dumps, loads
from pathlib import Path
from subprocess import PIPE, run

LUMILANG = Path(__file__).absolute().parents[1]
sys.path.insert(0, str(LUMILANG.parent / "tools" / "lumilangdump"))
import test_ha_dump as ha  # noqa: E402

MANIFEST = loads((LUMILANG / "manifest.example.json").read_text())
# @req CI-24 - one node for every board and state: starting it and loading lumilangcheck took a second per check.
CHECK_JS = """import { readFileSync } from "node:fs";
import { checkText, label, line } from "@lumilang/check";
const [doc, ...pairs] = process.argv.slice(1);
const text = readFileSync(doc, "utf8");
const verdicts = [];
for (let at = 0; at < pairs.length; at += 2) {
  const opts = { manifest: JSON.parse(readFileSync(pairs[at], "utf8")), stateText: readFileSync(pairs[at + 1], "utf8"), libs: [] };
  const fatal = checkText(text, opts).filter((problem) => problem.severity === "error");
  verdicts.push(fatal.length ? `${fatal.length} problem(s), first ${label(fatal[0])}: ${line(fatal[0])}` : null);
}
console.log(JSON.stringify(verdicts));
"""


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


def lumilangcheck(doc, checks):
    """For each (manifest, state) of `checks`, None if lumilangcheck accepts `doc` there, else what it refused first."""
    flat = [str(path) for check in checks for path in check]
    done = run(["node", "--no-warnings", "--input-type=module", "-e", CHECK_JS, str(doc), *flat],
               cwd=LUMILANG.parent, stdout=PIPE, text=True, check=True)
    return loads(done.stdout)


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


def board_findings(harness, doc, states, targets, board, scratch, refusals):
    """Every finding on one board over every state, and the widget counts it built; `refusals` is lumilangcheck()'s by
    (board, state)."""
    found, counts = [], set()
    want = targets(size_classes(board))
    for state_file in states:
        label = state_file.stem.split("-", 1)[1].removesuffix(".state")
        why = refusals[board, state_file]
        got, widgets = state_findings(harness, doc, state_file, want, board, scratch)
        found += [(label, *finding) for finding in ([("lumilangcheck", why)] if why else []) + got]
        counts |= {widgets} - {None}
    return found, counts


def main(doc, targets):
    """Check `doc` against its `<name>-*.state.json` beside it; `targets(classes)` is the ids a board should offer."""
    doc = Path(doc)
    states = sorted(doc.parent.glob(f"{doc.parent.name}-*.state.json"))
    with tempfile.TemporaryDirectory(prefix="room") as scratch_name:
        harness, scratch, bad = ha.harness(), Path(scratch_name), 0
        manifests = {board: manifest_for(board, scratch) for board in ha.BOARDS}
        checks = {(board, state_file): (manifests[board], state_file) for board in ha.BOARDS for state_file in states}
        refusals = dict(zip(checks, lumilangcheck(doc, checks.values())))
        for board in ha.BOARDS:
            found, counts = board_findings(harness, doc, states, targets, board, scratch, refusals)
            bad += len(found)
            print(f"{'FAIL' if found else 'ok  '}  {board[0]} {board[2]}: {'/'.join(map(str, sorted(counts)))} widgets, "
                  f"{len(found)} finding(s)", *("      " + " ".join(map(str, finding)) for finding in found), sep="\n")
    print(f"{doc.parent.name}: {bad} finding(s) over {len(ha.BOARDS)} boards and {len(states)} states")
    return 1 if bad else 0
