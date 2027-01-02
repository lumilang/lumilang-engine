#!/usr/bin/env python3
"""The engine's version is one in every place that says it, and the design format is the schema's. @req FMT-12"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    header = (ROOT / "lumilang" / "include" / "lumilang.h").read_text()
    said = {"lumilang.h": re.search(r'^#define LUMILANG_VERSION "(.+)"$', header, re.M)[1],
            "web/VERSION": (ROOT / "web" / "VERSION").read_text().strip(),
            "web/js/engine.js": re.search(r'^export const version = "(.+)";$', (ROOT / "web" / "js" / "engine.js").read_text(), re.M)[1],
            "idf_component.yml": re.search(r'^version: "(.+)"$', (ROOT / "idf_component.yml").read_text(), re.M)[1]}
    assert len(set(said.values())) == 1, f"the engine's version differs: {said}"
    assert re.fullmatch(r"\d+\.\d+\.\d+", said["lumilang.h"]), said

    number = int(re.search(r"^#define LUMILANG_FORMAT (\d+)$", header, re.M)[1])
    schema = json.loads((ROOT / "lumilang-tools" / "packages" / "lumilangcheck" / "lumilang.schema.json").read_text())
    assert schema["properties"]["lumilang"].get("const") == number, schema["properties"]["lumilang"]
    print(f"engine {said['lumilang.h']}, design format {number}: the same everywhere")


if __name__ == "__main__":
    main()
