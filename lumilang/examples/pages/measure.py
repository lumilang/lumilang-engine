#!/usr/bin/env python3
"""What each page and each way between pages costs: the figures in NOTES.md, taken in one run.

    python3 lumilang/examples/pages/measure.py [--sizes 480x320,320x240] [--no-ir] [--json OUT]

Needs `python3 tools/wasmsim/wasmsim.py build`, `python3 panel/test/lvglcmp/build.py /tmp/cmpbin os`
and valgrind (a lab has it). Every figure says what counted it:

  wasm32   render.wasm, the target's word size, LVGL's real 96 KB pool: realised widgets, the
           document's own heap (live after the build, peak during it), pool used and high-water
           over the boot figure, and whether a state change rebuilt the tree.
  Ir       callgrind instructions on the host's -Os lvglcmp binary, real LVGL: counted, not a time.
  budget   lumilangcheck's CAP-1 estimate, the figure the device refuses on before building.
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE.parent), str(ROOT / "tools" / "wasmsim")]
import _pages  # noqa: E402
import wasmsim  # noqa: E402



def compact(v):
    """JSON as a server sends it."""
    return json.dumps(v, separators=(",", ":"), ensure_ascii=False)

CMP = Path("/tmp/cmpbin/cmp.lumi.os")
LUMILANGCHECK = ROOT / "node_modules" / ".bin" / "lumilangcheck"
MANIFEST = ROOT / "lumilang" / "manifest.example.json"

# what a switch does per variant: a local key's new value, or a scroll by one page
SWITCH = {"pages": ("key", {"page": 2}), "pages_overview": ("key", {"page": 2}),
          "pages_drill": ("key", {"page": 2}), "pages_sheet": ("key", {"more": 1}),
          "pages_carousel": ("scroll", "x"), "pages_scroll": ("scroll", "y"),
          "pages_snap": ("scroll", "y"), "pages_sonos": ("key", {"page": 1})}
# a reading on the mixer, page 2, while the living room, page 4, is the one shown
OFFPAGE = {"gain": 4.5}
SHOWN = {"page": 4}


def documents():
    """[(name, doc, state)]: each page alone, then every variant and the over-budget one."""
    out = [(f"p{n}", *_pages.alone(n)) for n, _t in _pages.PAGES]
    out.append(("p2_sonos", *_pages.alone(2, "sonos_mixer")))
    out += [(v, *_pages.variant(v)) for v in _pages.VARIANTS]
    return out


def budget(path):
    """lumilangcheck's (nodes, bytes) estimate, read off a manifest too small for anything."""
    with tempfile.NamedTemporaryFile("w", suffix=".json") as m:
        man = json.loads(MANIFEST.read_text())
        man.update(max_nodes=1, pool_bytes=1)
        json.dump(man, m)
        m.flush()
        r = subprocess.run(["node", "--no-warnings", str(LUMILANGCHECK), str(path), "--manifest", m.name],
                           capture_output=True, text=True)
    if r.returncode not in (0, 1):
        sys.exit(f"measure: lumilangcheck could not read {path}: {r.stderr[-300:]}")
    out = r.stdout
    n = re.search(r"root: the document has (\d+) widgets", out)
    b = re.search(r"the screen needs (\d+) B of the panel.s drawing memory", out)
    return int(n.group(1)) if n else None, int(b.group(1)) if b else None


def wasm(run, module, doc, state, size, again=None):
    argv = [str(run), "--dir", str(ROOT), "--dir", str(wasmsim.BUILD), "--", str(module),
            "--size", size, "--dpi", "150", "--no-tree", "--doc", str(doc), "--state", state]
    if again:
        argv += ["--again-state", again]
    out = subprocess.run(argv, capture_output=True, text=True)
    text = out.stdout + out.stderr
    if out.returncode and "refusing" not in text:
        sys.exit(f"measure: render.wasm failed on {doc}: {text[-300:]}")
    tag = lambda t: [json.loads(m) for m in re.findall(rf"^@@{t} (\{{.*\}})$", text, re.M)]
    mem = {m["tag"]: m for m in tag("MEM")}
    refused = re.search(r"^E \(lumilang\) (refusing .*)$", text, re.M)
    if refused:
        return {"refused": refused.group(1)}
    f, boot, opn = tag("LUMILANG")[0], mem["boot"], mem["open"]
    row = {"nodes": f["nodes"], "heap_live": f["heap_live"], "heap_peak": f["heap_peak"],
           "pool_used": opn["used"] - boot["used"], "pool_peak": opn["max_used"] - boot["used"]}
    if again:
        a = tag("AGAIN")[0]
        row["rebuilt"] = a["rebuilt"]
        row["pool_after"] = mem["again"]["used"] - boot["used"]
    return row


def ir(doc, state, size, op, *extra):
    """Instructions of one operation, or None without valgrind."""
    if not shutil.which("valgrind"):
        return None
    with tempfile.TemporaryDirectory() as t:
        out = Path(t) / "cg"
        argv = [str(CMP), "--screen", "value", "--op", op, "--size", size, "--doc", str(doc),
                "--state-file", str(state), *extra]
        toggle = {"build": "bench_build", "update": "bench_update", "scroll": "bench_scroll",
                  "idle": "bench_idle"}[op]
        subprocess.run(["valgrind", "--tool=callgrind", f"--toggle-collect={toggle}",
                        f"--callgrind-out-file={out}", "--quiet", *argv], capture_output=True)
        ann = subprocess.run(["callgrind_annotate", "--threshold=0", str(out)],
                             capture_output=True, text=True, check=True).stdout
    m = re.search(r"^([\d,]+) .*PROGRAM TOTALS", ann, re.M)
    return int(m.group(1).replace(",", "")) if m else None


def measure(sizes, no_ir, only=None):
    run, module = wasmsim.build_runner(), wasmsim.build_module()
    work = wasmsim.BUILD / "pages"
    work.mkdir(exist_ok=True)
    rows = []
    for name, doc, state in documents():
        if only and name not in only:
            continue
        d, s = work / f"{name}.lumi.json", work / f"{name}.state.json"
        d.write_text(compact(doc))
        s.write_text(compact(state))
        nodes, pool = budget(d)
        row = {"name": name, "doc_bytes": len(compact(doc).encode()),
               "state_bytes": len(compact(state).encode()),
               "budget_nodes": nodes, "budget_pool": pool, "sizes": {}}
        for size in sizes:
            w, h = map(int, size.split("x"))
            r = wasm(run, module, d, s.read_text(), size)
            if not no_ir and "refused" not in r:
                r["build_ir"] = ir(d, s, size, "build")
                r["idle_ir_1s"] = ir(d, s, size, "idle", "--iters", "30")
            how = SWITCH.get(name)
            if how and "refused" not in r:
                if how[0] == "key":
                    s2 = work / f"{name}.switch.json"
                    s2.write_text(compact({**state, **how[1]}))
                    r["switch"] = wasm(run, module, d, s.read_text(), size, again=s2.read_text())
                    if not no_ir:
                        r["switch"]["ir"] = ir(d, s, size, "update", "--state2-file", str(s2))
                else:
                    r["switch"] = {"rebuilt": False, "scroll": how[1]}
                    if not no_ir:
                        px = w if how[1] == "x" else h
                        r["switch"]["ir"] = ir(d, s, size, "scroll", "--scroll-id", "pages",
                                               "--scroll", str(px))
                shown = {**state, **(SHOWN if "page" in state else {})}
                s4 = work / f"{name}.shown.json"
                s4.write_text(compact(shown))
                s3 = work / f"{name}.offpage.json"
                s3.write_text(compact({**shown, **OFFPAGE}))
                r["offpage"] = wasm(run, module, d, s4.read_text(), size, again=s3.read_text())
                if not no_ir:
                    r["offpage"]["ir"] = ir(d, s4, size, "update", "--state2-file", str(s3))
            row["sizes"][size] = r
        rows.append(row)
        print(json.dumps(row), flush=True)
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--sizes", default="480x320,320x240")
    ap.add_argument("--no-ir", action="store_true", help="skip the callgrind counts")
    ap.add_argument("--json", help="write every row here too")
    ap.add_argument("--only", help="these documents, comma-separated (p1, pages_sheet, ...)")
    a = ap.parse_args()
    rows = measure(a.sizes.split(","), a.no_ir, a.only and a.only.split(","))
    if a.json:
        Path(a.json).write_text(json.dumps(rows, indent=1) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
