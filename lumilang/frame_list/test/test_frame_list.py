#!/usr/bin/env python3
"""@req CAP-15: the frame list drawn by WebGL2 shows the CPU's picture but for the blending of edges (frame_list_compare.py's limits): small
documents that each isolate a fault, in documents/; examples while they move, are dragged, scrolled and built again, which holds
what one frame leaves for the next; and a lost context, which a new painter follows with the same bytes. Faults planted in the
list must fail. Then the OpenGL ES host draws the small documents on this machine's Mesa under the same limits. Needs
render_harness/build.py --frame-list, headless Chrome ($CHROME), libegl-dev, libgles-dev and libegl-mesa0; about 30 s."""
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import frame_list_compare  # noqa: E402
from frame_list_compare import Case  # noqa: E402

EXAMPLES = HERE.parents[1] / "examples"
SIZE = "410x502"
GLYPH_ROWS = "30"   # one shelf of title letters: either set of glyph_store fits on it, both do not
MOVING = {"moving_piece": 2, "glyph_store": 1, "order_scene": 3}   # their .state.json steps; compare every such frame too
CPU_DRAWS = {"moving_piece", "clip_children", "order_scene"}   # where the CPU keeps a piece on purpose; the others are the list's whole
HANDLED = [
    ("dragged", "xy-pad/xy-pad", 1200, ["--down", "150:200@200", "--move", "260:260@400", "--move", "300:330@600", "--up", "300:330@800"], 5),
    ("scrolled", "carousel/carousel", 1500, ["--down", "330:250@200", "--move", "240:250@300", "--move", "120:250@400", "--up", "120:250@500"], 4),
    ("built_again", "animations/animations", 1500, ["--rebuild-at", "0:0@700"], 6),
    ("tapped", "ha_widgets/ha_widgets", 1200, ["--tap", "66:44@300"], 6),
]
PLANTED = {"square": "clip_children", "shift": "flat_shapes", "colour": "flat_shapes", "grain": "grain_boxes"}


def small_cases():
    return [Case(name, HERE / "documents" / f"{name}.lumi.json", SIZE, 1000, ["--step-ms", "100"] if name in MOVING else [], every=MOVING.get(name, 0), environment={"FRAME_LIST_GLYPH_ROWS": GLYPH_ROWS} if name == "glyph_store" else None)
            for name in sorted(path.name.removesuffix(".lumi.json") for path in (HERE / "documents").glob("*.lumi.json"))]


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="frame-list-"))
    program = frame_list_compare.HARNESS / "render_harness_android-list"
    cases = small_cases()
    handled = [Case(name, EXAMPLES / f"{document}.lumi.json", SIZE, ticks, arguments, every) for name, document, ticks, arguments, every in HANDLED]
    table, context = frame_list_compare.compared(program, cases + handled, out)
    problems = []
    for name, row in sorted(table.items()):
        print(frame_list_compare.line(name, row))
        case = name.split("@")[0]
        if "failed" in row or not row["passes"]:
            problems.append(name)
        elif row["run"]["lost"]:
            problems.append(f"{name} lost {row['run']['lost']} draws")
        elif case in {path.name for path in cases} - CPU_DRAWS and row["run"]["pieces"]:
            problems.append(f"{name}: the CPU drew {row['run']['pieces']} pieces the list holds")
    for name in [entry[0] for entry in HANDLED] + list(MOVING):
        if sum(picture.startswith(f"{name}@") for picture in table) < 3:
            problems.append(f"{name}: fewer than three frames, so the test saw no movement")
    if not any(row.get("run", {}).get("glyphs_dropped") for name, row in table.items() if name.startswith("glyph_store@")):
        problems.append("glyph_store: the store never filled, so the test saw nothing")
    if not context.get("survivesLoss"):
        problems.append("a lost context: a draw did not throw, or the new painter drew other bytes")
    mesa, mesa_context = frame_list_compare.compared(program, cases, out / "mesa", host="opengl")
    for name, row in sorted(mesa.items()):
        if not row.get("passes"):
            print("opengl", frame_list_compare.line(name, row))
            problems.append(f"{name} by OpenGL ES")
    by_name = {case.name: case for case in cases}
    for fault, document in PLANTED.items():
        planted, _ = frame_list_compare.compared(program, [by_name[document]], out / fault, fault=fault)
        if all(row.get("passes") for row in planted.values()):
            problems.append(f"the planted fault {fault} passed on {document}")
    if problems:
        sys.exit("FAIL: " + "; ".join(problems) + f" (pictures in {out})")
    print(f"ok: {len(table)} pictures by {context.get('renderer')}, {len(mesa)} by {mesa_context.get('renderer')}")


if __name__ == "__main__":
    main()
