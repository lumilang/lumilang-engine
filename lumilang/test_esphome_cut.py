#!/usr/bin/env python3
"""Each example drawn by an engine with only what esphome/components/lumilang/cut.py finds in it, as the full engine draws it.

    python3 lumilang/test_esphome_cut.py [example ...]      # names of lumilang/examples; none: all, which takes long
"""

from collections import defaultdict
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "esphome" / "components" / "lumilang"), str(ROOT / "lumilang" / "render_harness")]
from cut import cut  # noqa: E402

spec = importlib.util.spec_from_file_location("render_build", ROOT / "lumilang" / "render_harness" / "build.py")
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


def draw(program: Path, design: Path) -> bytes | str:
    state = design.with_name(design.name.replace(".lumi.json", ".state.json"))
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "screen.ppm"
        command = [str(program), "--doc", str(design), "--size", "480x480", "--out", str(out)]
        ran = subprocess.run(command + (["--state", str(state)] if state.exists() else []), capture_output=True, text=True)
        refused = [line for line in ran.stderr.splitlines() + ran.stdout.splitlines() if "part:" in line or "kind:" in line]
        return refused[0] if refused else out.read_bytes() if out.exists() else ran.stderr[-200:]


def main(names: list[str]) -> int:
    designs = [path for path in sorted((ROOT / "lumilang" / "examples").glob("*/*.lumi.json")) if not names or path.parent.name in names]
    groups = defaultdict(list)
    for path in designs:
        parts, fill, shadow, _ = cut([json.loads(path.read_text())])
        groups[tuple(parts), fill, shadow].append(path)
    build.main()
    failed = 0
    for (parts, fill, shadow), paths in groups.items():
        given = {"fill": fill, "shadow": int(shadow), "overscroll": int("OVERSCROLL" in parts)}
        before = set(build.BUILD.glob("render_harness-*"))
        build.main(minimal=True, keep=["FACE_REFUSE", *(part for part in parts if part != "OVERSCROLL")], **given)
        new = [path for path in set(build.BUILD.glob("render_harness-*")) - before if not path.suffix]
        for path in paths:
            whole, small = draw(build.BUILD / "render_harness", path), draw(new[0], path)
            if whole != small:
                failed += 1
                print(f"FAIL {path.parent.name}: {small if isinstance(small, str) else 'another picture'}")
        new[0].unlink()
    print(f"{len(designs)} designs, {len(groups)} engines, {failed} failed")
    return failed > 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
