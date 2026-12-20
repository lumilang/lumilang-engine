#!/usr/bin/env python3
"""Every flag lumilang_parts.h defines is a name the ESP-IDF port lets LUMILANG_PARTS set, read with the port's own pattern. @req UI-208

    python3 lumilang/ports/esp-idf/test_parts_names.py

The port's CMakeLists.txt reads the names from the header's `#ifndef LUMILANG_<PART>` lines; a flag written in another form
would be refused at CMake only when a build names it, so this fails first.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
HEADER = HERE.parent.parent / "engine" / "lumilang_parts.h"
CMAKE = HERE / "lumilang" / "CMakeLists.txt"
READ = re.compile(r'file\(STRINGS "\$\{LUMILANG_ENGINE_DIR\}/lumilang_parts\.h" \w+ REGEX "([^"]+)"\)')


def main():
    found = READ.search(CMAKE.read_text())
    if not found:
        print(f"test_parts_names: {CMAKE.name} no longer reads the part names from lumilang_parts.h with file(STRINGS ... REGEX)")
        return 1
    header = HEADER.read_text()
    defined = set(re.findall(r"^#define (LUMILANG_[A-Z0-9_]+) ", header, re.M))
    accepted = {line.removeprefix("#ifndef ") for line in header.splitlines() if re.search(found.group(1), line)}
    missing = sorted(defined - accepted)
    for name in missing:
        print(f"test_parts_names: lumilang_parts.h defines {name}, which the ESP-IDF port would refuse in LUMILANG_PARTS")
    print(f"test_parts_names: {len(missing)} failure(s)" if missing else f"test_parts_names: ok: {len(accepted)} parts accepted")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
