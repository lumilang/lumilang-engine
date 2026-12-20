#!/usr/bin/env python3
"""Only the minimal image drops the engine's log lines; every shipped image's engine logs at its sdkconfig level. @req UI-208

    python3 lumilang/minimal/test_log_level.py

A shipped image compiles the engine from this tree outside lumilang/minimal (the port's component, the engine's sources),
so none of those files may set LOG_LOCAL_LEVEL or an sdkconfig log level. The minimal program sets LOG_LOCAL_LEVEL 0 on the
engine only inside a branch taken when LUMILANG_PARTS holds LUMILANG_MINIMAL=1; its full-engine arm keeps the lines.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
MINIMAL = ROOT / "lumilang" / "minimal"
PROGRAM = MINIMAL / "main" / "CMakeLists.txt"
SETS_LEVEL = re.compile(r"LOG_LOCAL_LEVEL=(?!=)|#\s*define\s+LOG_LOCAL_LEVEL\b|^CONFIG_LOG_(DEFAULT|MAXIMUM)_LEVEL", re.M)
COMPILED = re.compile(r"\.(c|h|inc|cmake)$|^CMakeLists\.txt$|^sdkconfig|^Kconfig")
MINIMAL_BRANCH = re.compile(r'^\s*if\(\s*minimal_parts MATCHES " LUMILANG_MINIMAL=1 "')


def shipped_setters(root):
    """'path:line' of each line outside lumilang/minimal that sets a log level, in a file an ESP-IDF build reads."""
    found = []
    for path in sorted((root / "lumilang").rglob("*")):
        if not path.is_file() or MINIMAL in path.parents or not COMPILED.search(path.name):
            continue
        text = path.read_text(errors="replace")
        found += [f"{path.relative_to(root)}:{text.count(chr(10), 0, match.start()) + 1}" for match in SETS_LEVEL.finditer(text)]
    return found


def unguarded_setters(text):
    """Line numbers of each LOG_LOCAL_LEVEL the CMake text sets outside an if() that requires LUMILANG_MINIMAL=1."""
    branches, found, sets = [], [], 0
    for number, line in enumerate(text.splitlines(), 1):
        code = line.split("#", 1)[0]
        if re.match(r"^\s*if\(", code):
            branches.append(bool(MINIMAL_BRANCH.match(code)))
        elif re.match(r"^\s*else(if)?\(", code):
            branches[-1] = False
        elif re.match(r"^\s*endif\(", code):
            branches.pop()
        if SETS_LEVEL.search(code):
            sets += 1
            if not any(branches):
                found.append(number)
    return found, sets


def main():
    failures = [f"{place} sets a log level in a file a shipped image compiles" for place in shipped_setters(ROOT)]
    unguarded, sets = unguarded_setters(PROGRAM.read_text())
    failures += [f"{PROGRAM.relative_to(ROOT)}:{number} sets LOG_LOCAL_LEVEL outside the LUMILANG_MINIMAL=1 branch" for number in unguarded]
    if not sets:
        failures.append(f"{PROGRAM.relative_to(ROOT)} no longer sets LOG_LOCAL_LEVEL for the minimal engine")
    leak = 'if(minimal_parts MATCHES " LUMILANG_FULL=1 ")\n    target_compile_definitions(x PRIVATE LOG_LOCAL_LEVEL=0)\nendif()\n'
    kept = 'if(minimal_parts MATCHES " LUMILANG_MINIMAL=1 ")\n    target_compile_definitions(x PRIVATE LOG_LOCAL_LEVEL=0)\nendif()\n'
    negated = kept.replace("if(minimal_parts", "if(NOT minimal_parts")
    if unguarded_setters(leak) != ([2], 1) or unguarded_setters(kept) != ([], 1) or unguarded_setters(negated) != ([2], 1):
        failures.append("the branch reader no longer tells a guarded LOG_LOCAL_LEVEL from an unguarded one")
    for failure in failures:
        print(f"test_log_level: {failure}")
    print(f"test_log_level: {len(failures)} failure(s)" if failures else "test_log_level: ok: only the minimal engine drops its log lines")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
