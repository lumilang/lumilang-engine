#!/usr/bin/env python3
# @req UI-137 @req CAP-1
"""What a soft shadow costs, measured on the host and the esp32c3, and set beside what the checker and the engine charge for it.

    python3 lumilang/shadow_torture/shadow_measure.py pool|exhaust|threshold|leak [--json FILE]

pool     the LVGL pool a shadowed node takes (the renderer's own count), what the engine's budget check charges it
         (`pool_estimate`) and what lumilangcheck charges it, on 64- and 32-bit tables, for nodes written out, a repeat and shapes
exhaust  pools from 16 KB up and shadowed nodes up from 1: whether a document the checker accepts draws, is refused whole or
         halts the renderer, and whether a node that is drawn lost its shadow without a word
threshold per pool, the most nodes lumilangcheck accepts and the engine draws, with a shadow each and without
leak     a shadowed document and a plain one loaded in turn, 40 times: the pool and heap held the same after the first
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import generate  # noqa: E402
import runner  # noqa: E402

NEED = re.compile(r"the screen needs (\d+) B")


def counters(session, doc, name, board="rect480", *extra):
    """@@COUNTERS of one draw of `doc`: pool_built (the pool the screen took), pool_estimate (the engine's charge) and nodes."""
    source = session.scratch / f"{name}.lumi.json"
    source.write_text(json.dumps(doc))
    size, shape, dpi, more = generate.BOARDS[board]
    done = subprocess.run([str(session.binary), "--doc", str(source), "--size", size, "--dpi", str(dpi), "--shape", shape, "--out", "/dev/null", "--verdict", "--counters", *more, *extra],
                          capture_output=True, text=True, errors="replace", env={"ASAN_OPTIONS": "detect_leaks=0", "PATH": "/usr/bin:/bin"})
    line = next((line for line in done.stderr.splitlines() if line.startswith("@@COUNTERS ")), None)
    verdict = next((line for line in done.stderr.splitlines() if line.startswith("@@VERDICT ")), None)
    if not line:
        return {"result": "crash" if done.returncode not in (0, 3) else "refused", "said": done.stderr[-300:]}
    return {**json.loads(line.split(" ", 1)[1]), "result": json.loads(verdict.split(" ", 1)[1])["result"]}


def charge(session, doc, name, pointer_bytes):
    """What lumilangcheck says the document's widgets need, in bytes (a manifest whose pool is too small for any document says it)."""
    source = session.scratch / f"{name}.lumi.json"
    source.write_text(json.dumps(doc))
    manifest = json.loads(session.manifests["rect480"].read_text())
    manifest.update(pool_bytes=2049, max_nodes=100000, pointer_bytes=pointer_bytes)
    path = session.scratch / f"charge-{pointer_bytes}.json"
    path.write_text(json.dumps(manifest))
    answer = session.server.ask([str(source), "--manifest", str(path)])
    found = NEED.search(answer[1]) if answer else None
    return int(found.group(1)) if found else None


def holds_record(doc):
    """`clip` makes a bare box hold LVGL's per-object record, which a shadow's event would otherwise allocate: the difference is then the shadow alone."""
    doc["classes"]["f"]["clip"] = True
    return doc


def pool_rows(session, counts=(1, 2, 4, 8, 16, 32, 64, 100, 126)):
    """For each way of writing N shadowed nodes: the real pool, the engine's charge and lumilangcheck's, each less the same document with no shadow."""
    rows = []
    makers = {"written out": lambda count, shadowed: holds_record(generate.distinct_nodes(count, shadowed=shadowed)),
              "repeat": lambda count, shadowed: holds_record(generate.many_nodes(count, shadowed=shadowed)),
              "shapes group": lambda count, shadowed: generate.group_shapes(count, shadowed=shadowed)}
    for kind, make in makers.items():
        for count in counts:
            if kind == "written out" and count > 100:
                continue
            with_shadow, without = make(count, shadowed=True), make(count, shadowed=False)
            real = [counters(session, doc, f"pool-{kind}-{count}-{shadowed}") for shadowed, doc in ((True, with_shadow), (False, without))]
            row = {"kind": kind, "count": count}
            if any("pool_built" not in answer for answer in real):
                row["result"] = [answer["result"] for answer in real]
                rows.append(row)
                continue
            row.update(real_per_node=round((real[0]["pool_built"] - real[1]["pool_built"]) / count, 1),
                       engine_per_node=round((real[0]["pool_estimate"] - real[1]["pool_estimate"]) / count, 1))
            for pointer_bytes in (8, 4):
                charged = [charge(session, doc, f"charge-{kind}-{count}-{shadowed}", pointer_bytes) for shadowed, doc in ((True, with_shadow), (False, without))]
                row[f"checker_per_node_{pointer_bytes * 8}"] = round((charged[0] - charged[1]) / count, 1) if None not in charged else None
            rows.append(row)
    return rows


def pool_failures(rows):
    """The charges must cover the real pool: the engine's and the checker's 64-bit one at or over the pool a shadow took."""
    failures, compared = [], 0
    for row in rows:
        if "real_per_node" not in row:
            continue
        for who in ("engine_per_node", "checker_per_node_64"):
            compared += row.get(who) is not None
            if row.get(who) is not None and row[who] + 0.5 < row["real_per_node"]:
                failures.append(f"{row['kind']} x{row['count']}: the {who.split('_')[0]} charges {row[who]} B a shadowed node and the pool took {row['real_per_node']}")
    if not compared:
        failures.append("no charge could be read against a pool: the harness's @@COUNTERS or lumilangcheck's 'the widgets need' line has changed")
    return failures


def exhaustion(session, pools=(16384, 24576, 32768, 49152, 65536), counts=(1, 4, 16, 40, 100, 250)):
    """Per pool and count: lumilangcheck's verdict against the renderer's, with shadows and without, and the shadows that went missing."""
    rows = []
    for pool in pools:
        manifest = session.manifest("rect480", pool)
        for count in counts:
            row = {"pool": pool, "count": count}
            for shadowed in (True, False):
                doc = generate.distinct_nodes(count, shadowed=shadowed)
                source = session.scratch / f"exhaust-{pool}-{count}-{shadowed}.lumi.json"
                source.write_text(json.dumps(doc))
                check = session.lumilangcheck(source, "rect480", manifest=manifest)
                drawn = session.render(source, "rect480", f"exhaust-{pool}-{count}-{shadowed}", pool=pool)
                key = "shadow" if shadowed else "plain"
                row[key] = {"lumilangcheck": "accepts" if check["accepted"] else "refuses", "engine": drawn.kind, "result": (drawn.verdict or {}).get("result", "no verdict"),
                            "said": [line for line in drawn.text.splitlines() if line.startswith(("E (", "W ("))][:2]}
                if shadowed and drawn.rgb and not drawn.crash:
                    row["shadow"]["pixels"] = drawn.rgb
            plain = session.render(session.scratch / f"exhaust-{pool}-{count}-False.lumi.json", "rect480", "exhaust-twin", pool=pool)
            if row["shadow"].get("pixels") is not None and plain.rgb:
                width, height = 480, 320
                changed, box = runner.differing(row["shadow"]["pixels"], plain.rgb, width, height)
                row["shadow"]["pixels_changed"] = changed
            row["shadow"].pop("pixels", None)
            rows.append(row)
    return rows


def largest(accepts, high=400):
    """The largest count in 1..high that `accepts` (it holds for every smaller one), by bisection."""
    low = 0
    while low < high:
        middle = (low + high + 1) // 2
        if accepts(middle):
            low = middle
        else:
            high = middle - 1
    return low


def fits(session, pool, manifest, shadowed, count, judge):
    """Whether `judge` (lumilangcheck's verdict or the renderer's) takes `count` written-out nodes, each with a shadow or none, at `pool` bytes."""
    source = session.scratch / f"threshold-{pool}-{shadowed}-{count}.lumi.json"
    source.write_text(json.dumps(generate.distinct_nodes(count, shadowed=shadowed)))
    if judge == "lumilangcheck":
        return session.lumilangcheck(source, "rect480", manifest=manifest)["accepted"]
    return session.render(source, "rect480", f"threshold-{pool}", pool=pool).kind in ("draw", "hold")


def thresholds(session, pools=(24576, 49152)):
    """Per pool, the most nodes (written out, 6 px boxes) lumilangcheck accepts and the engine draws, with a shadow each and without: where the two give out."""
    rows = []
    for pool in pools:
        manifest = session.manifest("rect480", pool)
        row = {"pool": pool}
        for shadowed in (True, False):
            row["shadow" if shadowed else "plain"] = {judge: largest(lambda count, judge=judge, shadowed=shadowed, pool=pool, manifest=manifest: fits(session, pool, manifest, shadowed, count, judge))
                                                      for judge in ("lumilangcheck", "engine")}
        row["nodes_a_shadow_costs"] = row["plain"]["engine"] - row["shadow"]["engine"]
        rows.append(row)
    return rows


def threshold_failures(rows):
    """A shadow must not widen the gap lumilangcheck and the engine already have at the pool's edge (one node on a document with none: #2085)."""
    return [f"pool {row['pool']}: lumilangcheck accepts {row['shadow']['lumilangcheck']} shadowed nodes and the engine draws {row['shadow']['engine']}, "
            f"{row['plain']['lumilangcheck']} and {row['plain']['engine']} with none: a shadow widens the gap"
            for row in rows if row["shadow"]["lumilangcheck"] - row["shadow"]["engine"] > row["plain"]["lumilangcheck"] - row["plain"]["engine"]]


def exhaustion_failures(rows):
    failures = []
    for row in rows:
        for key in ("shadow", "plain"):
            case = row[key]
            if case["engine"] == "crash":
                failures.append(f"pool {row['pool']} x{row['count']} {key}: the renderer crashes or halts ({case['result']})")
            elif case["lumilangcheck"] == "accepts" and case["engine"] == "refuse":
                failures.append(f"pool {row['pool']} x{row['count']} {key}: lumilangcheck accepts and the engine refuses ({case['result']}, {case['said']})")
        if row["shadow"]["engine"] in ("draw", "hold") and row["plain"]["engine"] in ("draw", "hold") and row["shadow"].get("pixels_changed") == 0:
            failures.append(f"pool {row['pool']} x{row['count']}: the document drew and not one shadow shows")
    return failures


def cycles(session, first, second, rounds):
    """{stage: [(pool, heap) of each round]} of `rounds` loads of `first` and `second` in turn, then the screen cleared (render_harness --cycle)."""
    size, shape, dpi, _ = generate.BOARDS["rect480"]
    # glibc's per-thread cache keeps freed chunks, which mallinfo2() counts as in use: off, `libc_used` is what is held
    done = subprocess.run([str(session.binary), "--cycle", str(rounds), "--doc", f"{first},{second}", "--size", size, "--dpi", str(dpi), "--shape", shape],
                          capture_output=True, text=True, errors="replace",
                          env={"ASAN_OPTIONS": "detect_leaks=0", "PATH": "/usr/bin:/bin", "GLIBC_TUNABLES": "glibc.malloc.tcache_count=0"})
    if done.returncode and "@@MEM" not in done.stdout:
        sys.exit(f"render_harness --cycle failed (exit {done.returncode}):\n{done.stderr[-800:]}")
    by_stage = {}
    for line in done.stdout.splitlines():
        if line.startswith("@@MEM"):
            fields = dict(part.split("=", 1) for part in line.split()[1:])
            by_stage.setdefault(fields["stage"], []).append((int(fields["lv_used"]), int(fields["libc_used"])))
    return by_stage


def leak_rows(session, rounds=40):
    """Pool and heap bytes after each of `rounds` loads of a shadowed document and a plain one in turn, from the second round on (the first warms what lazy
    state a load makes), beside a control that loads two plain ones: a shadow may grow nothing the control does not."""
    rows = []
    for count in (1, 40):
        shadowed, plain, control = (session.scratch / f"leak-{name}.lumi.json" for name in ("shadow", "plain", "control"))
        shadowed.write_text(json.dumps(generate.distinct_nodes(count, shadowed=True)))
        plain.write_text(json.dumps(generate.distinct_nodes(count, shadowed=False)))
        control.write_text(json.dumps(generate.distinct_nodes(count + 1, shadowed=False)))
        by_stage, baseline = cycles(session, shadowed, plain, rounds), cycles(session, plain, control, rounds)
        grown = lambda values: [values[-1][0] - values[1][0], values[-1][1] - values[1][1]]   # noqa: E731
        row = {"count": count, "growth": {stage: grown(values) for stage, values in by_stage.items() if len(values) > 2},
               "control": {stage: grown(values) for stage, values in baseline.items() if len(values) > 2}}
        shadowed_stage, plain_stage = by_stage.get("doc0"), by_stage.get("doc1")
        if shadowed_stage and plain_stage:   # the second load of each: its pool and heap, a shadowed node's less a plain one's
            row["per_shadow"] = {"pool": round((shadowed_stage[1][0] - plain_stage[1][0]) / count, 1), "heap": round((shadowed_stage[1][1] - plain_stage[1][1]) / count, 1)}
        rows.append(row)
    return rows


def leak_failures(rows):
    problems = []
    for row in rows:
        for stage, growth in row["growth"].items():
            held = [max([pair[axis] for pair in row["control"].values()] + [0]) for axis in (0, 1)]   # each figure against the control's own largest
            if stage != "boot" and (growth[0] > max(held[0], 0) + 256 or growth[1] > max(held[1], 0) + 256):   # TLSF's block order moves a pool by tens of bytes
                problems.append(f"{row['count']} nodes: stage {stage} grew by {growth} B of pool and heap over the cycles, the control by {held}")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=("pool", "exhaust", "threshold", "leak"))
    parser.add_argument("--json")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        session = runner.Session(folder, runner.pick_binary(plain=args.what == "pool"))
        try:
            rows = {"pool": pool_rows, "exhaust": exhaustion, "threshold": thresholds, "leak": leak_rows}[args.what](session)
        finally:
            session.server.stop()
    for row in rows:
        print(json.dumps(row))
    if args.json:
        Path(args.json).write_text(json.dumps(rows, indent=1))
    problems = {"pool": pool_failures, "exhaust": exhaustion_failures, "threshold": threshold_failures, "leak": leak_failures}[args.what](rows)
    for problem in problems:
        print("FAIL", problem)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
