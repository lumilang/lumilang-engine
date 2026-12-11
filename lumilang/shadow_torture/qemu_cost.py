#!/usr/bin/env python3
# @req UI-137
"""What a soft shadow costs on the esp32c3 under QEMU -icount, by lumilangcompare in a full lab (not part of the CI test).

    python3 lumilang/shadow_torture/qemu_cost.py qemu|qemu-pool [--json FILE] [--full]

qemu       the shadow's build, first draw and drag step in instructions and frames, less the document with no shadow, over blur, size,
           spread, offset and shapes, and the cost fitted to the pixels it paints
qemu-pool  the pool and heap a shadowed node takes on the esp32c3, against lumilangcheck's 32-bit charge
"""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import generate  # noqa: E402
import runner  # noqa: E402

COMPARE = "lumilangcompare"   # the repo tool that runs a document under QEMU; named without its suffix so CI, which never runs this file, does not count it a read
FRAME = 2_500_000   # instructions in a frame at 30 fps (an assumption: MEASURING.md)


def qemu_variants(full):
    """(label, document, the label of the document with no shadow it is read against) for the c3 sweeps on the 240 round board."""
    out = []
    blurs = (0, 1, 2, 4, 8, 16, 24, 32, 48, 64) if full else (0, 8, 32, 64)
    sizes = (20, 40, 80, 118, 160, 200) if full else (40, 118, 200)
    out.append(("none118", generate.cost_card(shadowed=False, steps=True), None))
    for blur in blurs:
        out.append((f"blur{blur}", generate.cost_card(blur=blur, steps=True), "none118"))
    for size in sizes:
        out.append((f"none{size}", generate.cost_card(size, size, shadowed=False, steps=True), None))
        out.append((f"size{size}", generate.cost_card(size, size, blur=10, steps=True), f"none{size}"))
    out.append(("none80", generate.cost_card(80, 80, shadowed=False, steps=True), None))
    for spread in ((-16, 0, 16, 32) if full else (0, 32)):
        out.append((f"spread{spread}", generate.cost_card(80, 80, blur=8, spread=spread, steps=True), "none80"))
    for offset in ((0, 32, 64) if full else (0, 64)):
        out.append((f"offset{offset}", generate.cost_card(80, 80, blur=8, offset_x=offset, offset_y=offset, steps=True), "none80"))
    for count in ((10, 100, 127) if full else (100,)):   # shapes in one group, each casting: the group's shadow work against none
        out.append((f"grouped_none{count}", generate.group_shapes(count, shadowed=False), None))
        out.append((f"grouped{count}", generate.group_shapes(count), f"grouped_none{count}"))
    for count in ((508, 640, 768, 896, 1024) if full else (508,)):   # to the group's limit of 1,024 shapes
        out.append((f"shapes_none{count}", generate.many_shapes(count, shadowed=False), None))
        out.append((f"shapes{count}", generate.many_shapes(count), f"shapes_none{count}"))
    out.append(("none240", generate.cost_card(240, 240, radius=0, shadowed=False, steps=True), None))
    out.append(("board_blur64_spread32", generate.cost_card(240, 240, radius=0, blur=64, spread=32, steps=True), "none240"))
    return out


def qemu_pool_variants(full):
    """(label, document, count) of N shadowed nodes and N plain ones, written out, to read the pool a shadowed node takes on the esp32c3 against the 32-bit charge."""
    out = []
    for count in ((1, 4, 16, 40, 100) if full else (1, 40)):
        out.append((f"plain{count}", generate.distinct_nodes(count, shadowed=False), count))
        out.append((f"shadow{count}", generate.distinct_nodes(count, shadowed=True), count))
    return out


def qemu_run(folder, variants):
    """lumilangcompare's c3 figures for these (label, document) variants, by label: build, first draw and a drag step in instructions, flushed pixels, pool and heap."""
    paths = []
    for label, doc, _ in variants:
        (folder / f"{label}.lumi.json").write_text(json.dumps(doc))
        paths.append(f"{label}={folder / (label + '.lumi.json')}")
    out = folder / "out.json"
    out.unlink(missing_ok=True)
    done = subprocess.run([sys.executable, str(HERE.parent.parent / "tools" / f"{COMPARE}.py"), "run", *paths, "--state", '{"x":0}', "--event", "move:x=4", "--event", "move2:x=8",
                           "--board", "240-round", "--tiers", "c3", "--json", str(out)], capture_output=True, text=True, timeout=7200)
    if not out.exists():
        sys.exit(f"lumilangcompare gave nothing (exit {done.returncode}):\n{done.stdout[-1500:]}\n{done.stderr[-1500:]}")
    result = json.loads(out.read_text())["tiers"]["c3"]["variants"]
    found = {}
    for variant in result if isinstance(result, list) else result.values():
        label = variant["open"]["variant"]
        move = next((event for event in variant["events"] if event["event"] == "move"), {"instr": None, "flushed_px": None})
        found[label] = {"build": variant["open"]["build"], "first": variant["open"]["first"], "drag": move["instr"], "flushed": move["flushed_px"],
                        "pool": variant["open"]["pool_built"], "heap": variant["open"]["heap_built"], "err": variant["open"]["err"], "ignored": variant["open"]["ignored"]}
    return found


def qemu_pool_rows(session, full):
    """The pool a shadowed node takes on the esp32c3 (less a plain one's, over N nodes) beside lumilangcheck's 32-bit charge of 56 B."""
    folder = session.scratch / "qemu_pool"
    folder.mkdir(exist_ok=True)
    variants = qemu_pool_variants(full)
    found = qemu_run(folder, variants)
    return [{"count": count, "pool_per_shadow": round((found[f"shadow{count}"]["pool"] - found[f"plain{count}"]["pool"]) / count, 1),
             "heap_per_shadow": round((found[f"shadow{count}"]["heap"] - found[f"plain{count}"]["heap"]) / count, 1),
             "build_per_shadow": round((found[f"shadow{count}"]["build"] - found[f"plain{count}"]["build"]) / count)} for _, _, count in variants[::2]]


def qemu_rows(session, full):
    """The shadow's instructions on the esp32c3 under QEMU (lumilangcompare): build, first draw and a drag step, less the same document with no shadow."""
    folder = session.scratch / "qemu"
    folder.mkdir(exist_ok=True)
    variants = qemu_variants(full)
    found = qemu_run(folder, variants)
    rows = []
    first = folder / "first.json"
    first.write_text('{"x":0}')
    for label, _, base in variants:
        if base is None:
            continue
        mine, bare = found[label], found[base]
        if mine["err"] or bare["err"]:   # the load was refused: what it cost means nothing, that it was refused does
            rows.append({"label": label, "against": base, "load_error": mine["err"], "plain_load_error": bare["err"], "ignored": mine["ignored"], "heap_held": mine["heap"]})
            continue
        pictures = []
        for name in (label, base):
            path = folder / f"{name}.lumi.json"
            pictures.append(session.render(path, "round240", f"qemu-{name}", state=first).rgb)
        painted = runner.differing(pictures[0], pictures[1], 240, 240)[0] if all(pictures) else None
        rows.append({"label": label, "against": base, "painted_px": painted, "first_draw": mine["first"], "shadow_first": mine["first"] - bare["first"], "frames_first": round((mine["first"] - bare["first"]) / FRAME, 2),
                     "drag": mine["drag"], "shadow_drag": None if None in (mine["drag"], bare["drag"]) else mine["drag"] - bare["drag"],
                     "frames_drag": None if None in (mine["drag"], bare["drag"]) else round((mine["drag"] - bare["drag"]) / FRAME, 2), "flushed_px": mine["flushed"],
                     "build_extra": mine["build"] - bare["build"], "pool": mine["pool"] - bare["pool"], "heap": mine["heap"] - bare["heap"],
                     "load_error": mine["err"], "ignored": mine["ignored"]})
    return rows


def fit(rows, cost="shadow_first"):
    """The fixed part and the instructions per painted pixel of `cost`, by least squares over the card rows that have both."""
    points = [(row["painted_px"], row[cost]) for row in rows if row.get("painted_px") and row.get(cost) is not None and not row["label"].startswith(("shapes", "grouped"))
              and (cost != "shadow_drag" or row.get("flushed_px"))]
    if len(points) < 3:
        return None
    count = len(points)
    sum_x, sum_y = sum(x for x, _ in points), sum(y for _, y in points)
    sum_x_squared, cross_sum = sum(x * x for x, _ in points), sum(x * y for x, y in points)
    slope = (count * cross_sum - sum_x * sum_y) / (count * sum_x_squared - sum_x * sum_x)
    intercept = (sum_y - slope * sum_x) / count
    residual_squares = sum((y - (slope * x + intercept)) ** 2 for x, y in points)
    total_squares = sum((y - sum_y / count) ** 2 for _, y in points)
    return {"cost": cost, "instructions_per_pixel": round(slope, 1), "fixed": round(intercept), "r2": round(1 - residual_squares / total_squares, 4) if total_squares else 1.0}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=("qemu", "qemu-pool"))
    parser.add_argument("--json")
    parser.add_argument("--full", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        session = runner.Session(folder, runner.pick_binary())
        try:
            rows = {"qemu": qemu_rows, "qemu-pool": qemu_pool_rows}[args.what](session, args.full)
        finally:
            session.server.stop()
    for row in rows:
        print(json.dumps(row))
    if args.what == "qemu":
        for cost in ("shadow_first", "shadow_drag"):
            print("fit", json.dumps(fit(rows, cost)))
    if args.json:
        Path(args.json).write_text(json.dumps(rows, indent=1))


if __name__ == "__main__":
    sys.exit(main())
