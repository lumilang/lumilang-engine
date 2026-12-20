#!/usr/bin/env python3
"""Only the minimal image drops the engine's log lines; every shipped image's engine logs at its sdkconfig level. @req UI-208

    python3 lumilang/minimal/test_log_level.py

A shipped image compiles the engine from this tree outside lumilang/minimal (the port's component, the engine's sources),
so none of those files may set LOG_LOCAL_LEVEL or an sdkconfig log level. The minimal program sets LOG_LOCAL_LEVEL 0 on the
engine only inside a branch taken when LUMILANG_PARTS holds LUMILANG_MINIMAL=1; its full-engine arm keeps the lines.
A level-0 build drops a line only behind the gate (LUMILANG_LOG, LUMILOG): the engine and its ports call a log sink nowhere else.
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


ENGINE_TREES = ("lumilang/engine", "lumilang/include", "lumilang/ports")
SINK_CALL = re.compile(r"\b(lumilang_log_with_tag|lumilang_port_log|lumilang_log_[EWID]|esp_log_writev?|esp_log_va|esp_rom_printf)\s*\(")
GATES = {"LUMILANG_LOG", "LUMILOG", "FLOG_FUNCTION"}   # the macros that test the level, and the per-level bodies LUMILOG calls
SINK_BODIES = re.compile(r"\bvoid\s+(lumilang_log_with_tag|lumilang_port_log)\s*\(")
LITERAL_OR_COMMENT = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'', re.S)


def blank(text):
    """`text` with comments and string literals spaced out, newlines kept, so neither reads as a call."""
    return LITERAL_OR_COMMENT.sub(lambda match: re.sub(r"[^\n]", " ", match.group(0)), text)


def allowed_spans(code):
    """(start, end) of each gate macro's definition and each log sink's body: the only places a sink may be called."""
    spans, offset = [], 0
    for line in code.splitlines(keepends=True):
        if spans and spans[-1][1] == offset and code[offset - 2:offset] == "\\\n":   # a continued #define
            spans[-1] = (spans[-1][0], offset + len(line))
        elif (define := re.match(r"\s*#\s*define\s+(\w+)", line)) and define.group(1) in GATES:
            spans.append((offset, offset + len(line)))
        offset += len(line)
    for body in SINK_BODIES.finditer(code):
        brace = code.find("{", body.end())
        if brace < 0 or ";" in code[body.end():brace]:
            continue   # a declaration
        depth, at = 0, brace
        for at in range(brace, len(code)):
            depth += {"{": 1, "}": -1}.get(code[at], 0)
            if depth == 0:
                break
        spans.append((brace, at + 1))
    return spans


def ungated_calls(code):
    """Line numbers of each log sink called outside a gate macro and a sink's own body; definitions are not calls."""
    code = blank(code)
    spans, found = allowed_spans(code), []
    for call in SINK_CALL.finditer(code):
        if re.search(r"\bvoid\s+$", code[max(0, call.start() - 32):call.start()]) or any(start <= call.start() < end for start, end in spans):
            continue
        found.append(code.count("\n", 0, call.start()) + 1)
    return found


def gate_tests_level(text, name):
    """Whether the #define of `name` in `text`, continuation lines included, compares the level with LUMILANG_LOG_MAX_LEVEL."""
    define = re.search(rf"^\s*#\s*define\s+{name}\b(?:[^\n]*\\\n)*[^\n]*", text, re.M)
    return bool(define) and "<= LUMILANG_LOG_MAX_LEVEL" in define.group(0)


def engine_ungated(root):
    """'path:line' of each ungated log sink call in a file of the engine or its ports."""
    found = []
    for tree in ENGINE_TREES:
        for path in sorted((root / tree).rglob("*")):
            if path.is_file() and path.suffix in (".c", ".h", ".inc"):
                found += [f"{path.relative_to(root)}:{number}" for number in ungated_calls(path.read_text(errors="replace"))]
    return found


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
    failures += [f"{place} calls a log sink outside LUMILANG_LOG or LUMILOG, so a level-0 build keeps the line" for place in engine_ungated(ROOT)]
    for header, name in (("lumilang/include/lumilang_port.h", "LUMILANG_LOG"), ("lumilang/engine/lumilang_internal.h", "LUMILOG")):
        if not gate_tests_level((ROOT / header).read_text(), name):
            failures.append(f"{header}: {name} no longer tests the level against LUMILANG_LOG_MAX_LEVEL")
    gated = ('#define LUMILANG_LOG(letter, tag, format, ...) \\\n    do { if (1) lumilang_log_with_tag(1, tag, format); } while (0)\n'
             'void lumilang_port_log(int level, const char *format)\n{\n    esp_log_va(level, format);\n}\n')
    direct = 'static int full(void)\n{\n    /* lumilang_port_log( */ lumilang_log_with_tag(1, "t", "lumilang_port_log(");\n    lumilang_log_E("x");\n}\n'
    if ungated_calls(gated) != [] or ungated_calls(direct) != [3, 4]:
        failures.append("the call reader no longer tells a gated log sink call from a direct one")
    for failure in failures:
        print(f"test_log_level: {failure}")
    print(f"test_log_level: {len(failures)} failure(s)" if failures else "test_log_level: ok: only the minimal engine drops its log lines")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
