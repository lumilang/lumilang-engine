"""What the host scenarios share: one render_harness run driven by pixel, key and state step, and what it reported.

    frame = hostscenario.render(document, state=[{...}, {...}], args=("--down", "30:40@100", "--up", "30:40@200"))
    frame.events, frame.node("name"), frame.digest, frame.builds   # what the document emitted, the dump's node, the picture's hash,
                                                                  # how many times the tree was built (--builds)

A scenario names a document, the finger's pixels, the keys and the state steps; it never reaches an LVGL object, so it
stays true when the renderer behind the harness changes. Needs `python3 lumilang/render_harness/build.py`;
LUMILANG_RENDER_HARNESS names another binary.

@req UI-27
"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HARNESS = Path(os.environ.get("LUMILANG_RENDER_HARNESS", Path(__file__).absolute().parent / "render_harness" / "build" / "render_harness"))


class Frame:
    def __init__(self, stderr, dump, picture):
        self.events, self.builds = [], None
        for line in stderr.splitlines():
            words = line.split(" ")
            if words[:1] == ["@@BUILDS"]:
                self.builds = int(words[1])
            if words[:1] == ["@@EVENT"] and words[1] in ("verb", "value"):
                self.events.append((words[2], float(words[4])) if words[1] == "value" else (words[2],))
            elif words[:1] == ["@@EVENT"]:
                self.events.append(("app " + words[2],))
        self.nodes = {row["name"]: row for row in dump["nodes"] if row.get("name")}
        self.digest = hashlib.sha256(picture).hexdigest()[:16]

    def node(self, name):
        return self.nodes[name]

    def centre(self, name):
        """`X:Y`, the finger's pixel on a node's middle, for --down, --move and --up."""
        return f"{self.nodes[name]['cx']}:{self.nodes[name]['cy']}"


def render(document, state=None, size="320x240", args=()):
    """One render of `document` through the pointer, keys and state steps in `args`, settled at --tick."""
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        (folder / "doc.json").write_text(json.dumps(document))
        command = [str(HARNESS), "--size", size, "--dpi", "150", "--shape", "rect", "--doc", str(folder / "doc.json"), "--events", "--builds",
                   "--dump", str(folder / "dump.json"), "--out", str(folder / "picture.png"), *map(str, args)]
        if state is not None:
            (folder / "state.json").write_text(json.dumps(state))
            command += ["--state", str(folder / "state.json")]
        done = subprocess.run(command, capture_output=True, text=True, check=True)
        return Frame(done.stderr, json.loads((folder / "dump.json").read_text()), (folder / "picture.png").read_bytes())


class Scenarios:
    """ok, FAIL and XFAIL lines as the other host tests print them; `known` names a scenario a filed defect still breaks."""

    def __init__(self, known=None):
        self.known = known or {}
        self.failed = []
        if not HARNESS.exists():
            sys.exit(f"{HARNESS} is not built: python3 lumilang/render_harness/build.py")

    def check(self, name, got, want):
        passes = got == want
        if name in self.known:
            if passes:
                self.failed.append(name)
            print(f"FAIL  {name}: passes now; take it out of the known failures" if passes
                  else f"XFAIL {name}: saw {got}, expected {want} ({self.known[name]})")
        elif passes:
            print(f"ok    {name}")
        else:
            self.failed.append(name)
            print(f"FAIL  {name}: saw {got}, expected {want}")

    def finish(self):
        print(f"{len(self.failed)} failed")
        sys.exit(int(bool(self.failed)))
