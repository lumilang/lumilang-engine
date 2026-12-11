# @req UI-137
"""What the shadow torture test and its measurements share: one render_harness run and what it said, lumilangcheck's answer for a
board, and two frames' difference."""
import json
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).absolute().parent
LUMILANG = HERE.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(LUMILANG))
sys.path.insert(0, str(LUMILANG / "fuzz"))
sys.path.insert(0, str(LUMILANG / "examples"))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "host" / "render"))   # the engine's, also through the link
import generate  # noqa: E402
import differential  # noqa: E402
import _roomcheck  # noqa: E402
import libdoc  # noqa: E402
from render_test_util import png_rgb  # noqa: E402

BUILD = LUMILANG / "render_harness" / "build"
FATAL = ("ERROR: AddressSanitizer", "ERROR: LeakSanitizer", "LVGL assert", "Assertion", "Segmentation")
UNDEFINED = re.compile(r"^(\S+?/)?([\w.]+:\d+):\d+: runtime error: (.*)$", re.M)
TIMEOUT = 60

class Result:
    """One render_harness run: what it exited with, said, drew and made of the load."""

    def __init__(self, code, text, rgb, verdict, seconds):
        self.code, self.text, self.rgb, self.verdict, self.seconds = code, text, rgb, verdict, seconds
        self.crash = self.crashed()
        self.undefined = sorted({f"{site}: {message}" for _, site, message in UNDEFINED.findall(text)})   # UBSan's sites: wrong, not (yet) a crash

    def crashed(self):
        if self.code == "timeout":
            return "hang"
        if any(mark in self.text for mark in FATAL):
            return "memory error or assert"
        return "signal" if isinstance(self.code, int) and (self.code < 0 or self.code >= 128) else ""

    @property
    def kind(self):
        """draw (whole, nothing held), hold (drawn, something held or dropped and counted), refuse (the load said no), crash."""
        if self.crash:
            return "crash"
        if not self.verdict or self.verdict.get("result") != "ESP_OK":
            return "refuse"
        held = any(self.verdict.get(name) for name in differential.HELD)
        return "hold" if held else "draw"


class Session:
    def __init__(self, scratch, binary):
        self.scratch, self.binary = Path(scratch), binary
        self.renders = 0   # how many render_harness runs this environment has made
        self.lumilangcheck_lock = threading.Lock()
        self.sent_lock, self.sent_paths = threading.Lock(), {}
        self.server = differential.LumiLangcheck(self.scratch)
        self.server.start()
        self.manifests = {}
        for board in generate.BOARDS:
            self.manifests[board] = self.manifest(board)

    def manifest(self, board, pool=0, pointer_bytes=0):
        """lumilangcheck's manifest for `board`: the node and pool budget the renderer itself reports at `pool` bytes (0: its own), `pointer_bytes` 4 for a board's table."""
        size, shape, dpi, _ = generate.BOARDS[board]
        probe = self.scratch / "probe.lumi.json"
        probe.write_text('{"lumilang":1,"id":"probe","root":{"type":"box"}}')
        verdict = self.render(probe, board, "probe", pool=pool).verdict
        geometry = (size, dpi, shape)
        manifest = dict(json.loads(differential.MANIFEST.read_text()), panel=_roomcheck.panel(geometry), classes=_roomcheck.size_classes(geometry),
                        max_nodes=verdict["max_nodes"], pool_bytes=verdict["pool_free"], pointer_bytes=pointer_bytes or verdict["pointer_bytes"], device=board)
        path = self.scratch / f"manifest-{board}-{pool}-{pointer_bytes}.json"
        path.write_text(json.dumps(manifest))
        return path

    def sent(self, doc_path):
        """What a panel is sent: the document, or lumilanglib's text of one that writes a kind it lowers (a needle, ticks)."""
        key = (str(doc_path), os.stat(doc_path).st_mtime_ns)
        with self.sent_lock:
            if key not in self.sent_paths:
                into = self.scratch / "sent" / str(len(self.sent_paths))
                into.mkdir(parents=True, exist_ok=True)
                self.sent_paths[key] = libdoc.resolved_path(doc_path, into)
            return self.sent_paths[key]

    def render(self, doc_path, board, name, *extra, state=None, pool=0, dump=False):
        size, shape, dpi, more = generate.BOARDS[board]
        out = self.scratch / f"{name}.png"
        command = [str(self.binary), "--doc", str(self.sent(doc_path)), "--size", size, "--dpi", str(dpi), "--shape", shape, "--out", str(out), "--verdict", *more, *extra]
        if state:
            command += ["--state", str(state)]
        if pool:
            command += ["--pool", str(pool)]
        if dump:
            command += ["--dump", str(self.scratch / f"{name}.dump.json")]
        environment = dict(os.environ, ASAN_OPTIONS="detect_leaks=0", DEBUGINFOD_URLS="",
                   UBSAN_OPTIONS=f"halt_on_error=0:suppressions={LUMILANG / 'fuzz' / 'ubsan.supp'}")
        started = time.monotonic()
        self.renders += 1
        try:
            done = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=TIMEOUT, env=environment)
            code, text = done.returncode, done.stdout + done.stderr
        except subprocess.TimeoutExpired as expired:
            code, text = "timeout", str(expired.stderr or "")
        line = next((line for line in text.splitlines() if line.startswith("@@VERDICT ")), None)
        verdict = json.loads(line.split(" ", 1)[1]) if line else None
        width, height = (int(value) for value in size.split("x"))
        rgb = png_rgb(out, width, height) if code == 0 and out.exists() else None
        if out.exists():
            out.unlink()
        return Result(code, text, rgb, verdict, time.monotonic() - started)

    def lumilangcheck(self, doc_path, board, state=None, manifest=None):
        with self.lumilangcheck_lock:   # the server is one process and `ask` restarts it on a timeout
            answer = self.server.ask([str(doc_path), "--manifest", str(manifest or self.manifests[board])] + (["--state", str(state)] if state else []))
        if answer is None:
            return {"accepted": False, "hang": True, "output": "no answer"}
        code, output = answer
        return {"accepted": code == 0, "output": output[-1500:], "findings": differential.findings(output)}


def differing(first, second, width, height):
    """(count, (x1, y1, x2, y2) or None) of the pixels two RGB frames of this size disagree on."""
    count, box = 0, None
    for row in range(height):
        start = row * width * 3
        if first[start:start + width * 3] == second[start:start + width * 3]:
            continue
        for column in range(width):
            at = start + column * 3
            if first[at:at + 3] != second[at:at + 3]:
                count += 1
                box = (column, row, column, row) if box is None else (min(box[0], column), min(box[1], row), max(box[2], column), max(box[3], row))
    return count, box


def node_box(dump, name):
    """(x1, y1, x2, y2, parent's rect) of the node of this id in a --dump, or None."""
    nodes = json.loads(Path(dump).read_text())["nodes"]
    for node in nodes:
        if node.get("name") == name:
            parent = nodes[node["parent"]] if "parent" in node else node
            return (node["x"], node["y"], node["x"] + node["w"] - 1, node["y"] + node["h"] - 1,
                    (parent["x"], parent["y"], parent["x"] + parent["w"] - 1, parent["y"] + parent["h"] - 1), node)
    return None




def pick_binary(plain=False):
    """The sanitized renderer when it is built (ASan, UBSan), else the plain one."""
    checked = BUILD / "render_harness-san"
    if not plain and checked.exists():
        return checked
    if (BUILD / "render_harness").exists():
        return BUILD / "render_harness"
    sys.exit(f"{BUILD}/render_harness is not built: python3 lumilang/render_harness/build.py")
