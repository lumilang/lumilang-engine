#!/usr/bin/env python3
"""@req CAP-15: no chip's build has the frame list. LUMILANG_FRAME_LIST is named only by the files that read or document it and set only
by the host builds' own; the source list every firmware build reads names none of its files; and the list's fragment shader
discards no fragment, which would cost a tiled chip its early tests."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
NAME = re.compile(r"LUMILANG_FRAME_LIST\b")
SETS = re.compile(r"#\s*(define|undef)\s+LUMILANG_FRAME_LIST\b|-D\s*LUMILANG_FRAME_LIST\b|CONFIG_LUMILANG_FRAME_LIST\b")
MAY_SET = ("lumilang/frame_list/", "lumilang/render_harness/build.py", "web/build.py")   # web/build.py builds the browser package's chip module
MAY_NAME = (*MAY_SET, "web/driver/host_render.c", "lumilang/render_harness/render_harness.c", "lumilang/include/lumilang_frame_list.h", "lumilang/CLAUDE.md", "lumilang/engine/CLAUDE.md",
            *(f"lumilang/engine/lumilang_{part}" for part in ("frame_", "poly_raster.inc", "paint.inc", "path.inc", "shadow.inc", "tree_refresh.inc")))
SHADER = "lumilang/frame_list/shaders/frame_list.frag.glsl"
SOURCES = "lumilang/engine/sources.cmake"


def findings(texts):
    """What is wrong in {path: text}."""
    problems = []
    for path, text in sorted(texts.items()):
        if NAME.search(text) and not path.startswith(MAY_NAME):
            problems.append(f"{path}: names LUMILANG_FRAME_LIST, which only the graphics chip hosts' files may")
        elif SETS.search(text) and not path.startswith(MAY_SET):
            problems.append(f"{path}: sets LUMILANG_FRAME_LIST; only a host build may")
    if "lumilang_frame_" in texts.get(SOURCES, ""):
        problems.append(f"{SOURCES}: lists a file of the frame list, so every firmware would compile it")
    if re.search(r"\bdiscard\b", re.sub(r"//[^\n]*|/\*.*?\*/", "", texts.get(SHADER, ""), flags=re.S)):
        problems.append(f"{SHADER}: a `discard`; write vec4(0.0) for a fragment that draws nothing")
    return problems


def tracked_texts():
    names = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-co", "--exclude-standard", "-z"], capture_output=True, check=True).stdout.decode().split("\0")
    return {name: (ROOT / name).read_text(errors="ignore") for name in filter(None, names) if (ROOT / name).is_file() and not (ROOT / name).is_symlink()}


def main():
    planted = ({"lumilang/minimal/CMakeLists.txt": "add_compile_options(-DLUMILANG_FRAME_LIST=1)"}, {"lumilang/engine/lumilang_paint.inc": "#define LUMILANG_FRAME_LIST 1"},
               {SOURCES: '"lumilang_frame_list.c"'}, {SHADER: "void main() { if (far) discard; }"})
    if findings({"lumilang/minimal/CMakeLists.txt": "add_compile_options(-Wall)", SHADER: "void main() {}   // no discard"}) or not all(findings(texts) for texts in planted):
        sys.exit("test_frame_list_macro: a planted fault passed")
    problems = findings(tracked_texts())
    sys.exit("\n".join(problems)) if problems else print("ok: no chip's build has the frame list")


if __name__ == "__main__":
    main()
