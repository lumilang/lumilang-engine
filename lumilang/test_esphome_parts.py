#!/usr/bin/env python3
"""What esphome/components/lumilang/parts.py says a design needs, held to the engine: an engine without a part draws every example
that does not need it as the whole engine does, and refuses the others by a name the component knows, and no example else.

    python3 lumilang/test_esphome_parts.py [--all]      # --all: every example and every engine
    python3 lumilang/test_esphome_parts.py --links      # the links a refusal gives, on the live site

Four engines without about half the parts each, no two parts out of the same ones, and one example for each set of parts. --all
is for a quiet hour: each part alone out, each alone kept and none kept, and every example. An example that needs a part only on a page it does not
start with is drawn here and refused there: it counts as either. A link into this repository is held to its heading; one to the
site to SEEN, the links --links found there, so no run but that one asks the site.
"""
from concurrent.futures import ThreadPoolExecutor
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "esphome" / "components" / "lumilang"), str(ROOT / "tools")]
from parts import FONT_DOCS, PARTS, left_out, needed  # noqa: E402

SITE, REPOSITORY = "https://lumilang.ai/docs/", "https://github.com/lumilang/lumilang-engine/blob/main/"
SEEN = {"shapes/#scales-lines-and-polygons", "shapes/#the-shapes-group", "shapes/#images-and-icons", "interaction/#text-input", "interaction/#drag", "layout/#scrolling",
        "keys/#node-arc", "animation/", "text/#font-roles"}  # fmt: skip

spec = importlib.util.spec_from_file_location("render_build", ROOT / "lumilang" / "render_harness" / "build.py")
build = importlib.util.module_from_spec(spec)


def links_lead_nowhere(live: bool) -> list[str]:
    broken = []
    for link in {part.docs for part in PARTS.values()} | {FONT_DOCS}:
        address, _, heading = link.partition("#")
        if link.startswith(REPOSITORY):
            lines = (ROOT / address.removeprefix(REPOSITORY)).read_text().splitlines()
            there = {re.sub(r"[^a-z0-9 -]", "", line.lstrip("# ").lower()).replace(" ", "-") for line in lines if line.startswith("#")}
            found = heading in there
        elif live:
            with urllib.request.urlopen(address, timeout=30) as answer:
                found = not heading or f'id="{heading}"' in answer.read().decode()
        else:
            found = link.removeprefix(SITE) in SEEN
        broken += [] if found else [link]
    return broken


def engine(out: set[str]) -> Path:
    flags = tuple(flag for name in sorted(out) for flag in PARTS[name].flags.split())
    overscroll = 0 if "OVERSCROLL" in flags else None
    flags = tuple(flag for flag in flags if flag != "OVERSCROLL")
    if build.main(epaper=0, overscroll=overscroll, without=flags):
        raise SystemExit(f"test_esphome_parts: the engine without {sorted(out)} does not build")
    suffix = "-epaper0" + ("-overscroll0" if overscroll == 0 else "") + ("-without-" + "-".join(flags).lower() if flags else "")
    return build.BUILD / f"render_harness{suffix}"


# For each of PARTS, the engines it is out of. 3d goes with lines and with shapes, so it is out wherever one of them is.
OUT_OF = ("012", "01", "02", "12", "03", "13", "23", "013", "023")


def draw(program: Path, design: Path) -> tuple[bytes, str]:
    """The picture, and the first reason the engine gives for a refusal."""
    state = design.with_name(design.name.replace(".lumi.json", ".state.json"))
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "screen.ppm"
        command = [str(program), "--doc", str(design), "--size", "480x480", "--out", str(out)] + (["--state", str(state)] if state.exists() else [])
        ran = subprocess.run(command, check=False, capture_output=True, text=True, errors="replace")
        refused = [word for word in (ran.stderr + ran.stdout).replace(",", " ").split() if word.startswith(("part:", "kind:"))]
        return (out.read_bytes() if out.exists() and not ran.returncode else b""), (refused[0] if refused else "")


def main() -> int:
    broken = links_lead_nowhere("--links" in sys.argv)
    print("\n".join(f"FAIL {link} leads nowhere" for link in broken) or "every link leads somewhere")
    if broken or "--links" in sys.argv:
        return bool(broken)
    spec.loader.exec_module(build)
    designs, sets = {}, set()
    for path in sorted((ROOT / "lumilang" / "examples").glob("*/*.lumi.json")):
        needs = frozenset(needed(json.loads(path.read_text())))
        if "--all" in sys.argv or needs not in sets:
            sets.add(needs)
            designs[path] = needs
    builds = [left_out({"exclude": [name for name, engines in zip(PARTS, OUT_OF, strict=True) if number in engines]}) for number in "0123"]
    if "--all" in sys.argv:
        builds = [left_out({key: [name]}) for key in ("exclude", "include") for name in PARTS] + [set(PARTS)]
    build.main()
    with ThreadPoolExecutor(4) as pool:   # an engine is one long compile
        programs = list(pool.map(engine, builds))
    pictures = {path: draw(build.BUILD / "render_harness", path)[0] for path in designs}
    failed = refused = 0
    for out, program in zip(builds, programs, strict=True):
        for path, needs in designs.items():
            picture, reason = draw(program, path)
            known = any(reason.startswith(start) for name in needs & out for start in PARTS[name].refused.split())
            refused += bool(reason)
            if (reason and not known) or (not reason and picture != pictures[path]):
                failed += 1
                print(f"FAIL without {' '.join(sorted(out))}: {path.parent.name} {reason or 'drawn otherwise'}, and needs {sorted(needs & out)}")
    print(f"{len(designs)} designs, {len(builds)} engines, {refused} refused by name, {failed} failed")
    return failed > 0 or not refused


if __name__ == "__main__":
    sys.exit(main())
