#!/usr/bin/env python3
"""The ESPHome screen and its Home Assistant link: when a loaded design is kept, whom a tap is reported to, names with a
quotation mark, and a design too long for the connection. And what the board example has to say and must not leave open.

    python3 lumilang/test_esphome_screen.py

Compiles the two components' .cpp files for this computer; test_esphome_screen.cpp stands in for ESPHome, LVGL and the engine.

@req UI-89
"""

from pathlib import Path
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
SCREEN = ROOT / "esphome" / "components" / "lumilang"
LINK = ROOT / "esphome" / "components" / "lumilang_link"


def examples():
    board = (ROOT / "examples" / "esphome" / "guition-4848s040.yaml").read_text()
    link = (ROOT / "esphome" / "home-assistant.yaml").read_text()
    wanted = (("the board example encrypts the API", r"\napi:\n  encryption:\n    key: !secret ", board),
              ("the board example protects OTA with a password", r"\n  - platform: esphome\n    password: !secret ", board),
              ("the board example says it never ran on a board", "has not run on a real board", board),
              ("the link says no release knows it", "No released version of the integration knows this connection", link))
    failed = [what for what, pattern, text in wanted if not re.search(pattern, text)]
    for what in failed:
        print("FAIL", what)
    return len(failed)


def main():
    with tempfile.TemporaryDirectory() as folder:
        sources = [SCREEN / "lumilang.cpp", LINK / "lumilang_link.cpp"]
        headers = [SCREEN / "lumilang.h", LINK / "lumilang_link.h", *sources]
        # Every header the files ask for is the stand-in, but the two components' own.
        for name in set(re.findall(r'#include [<"]([\w./]+\.h)[>"]', "".join(path.read_text() for path in headers))):
            own = ROOT / "esphome" / "components" / Path(name).relative_to("esphome/components") if name.startswith("esphome/components/lumilang") else None
            if name == "lumilang_link.h":
                continue
            stand_in = Path(folder) / name
            stand_in.parent.mkdir(parents=True, exist_ok=True)
            stand_in.write_text(f'#include "{own}"\n' if own else '#include "stand_in.h"\n')
        # <lumilang.h> is the engine's header; "lumilang.h" beside lumilang.cpp is the component's own.
        (Path(folder) / "stand_in.h").write_text(f'#pragma once\n#define STAND_IN\n#include "{HERE / "test_esphome_screen.cpp"}"\n')
        program = Path(folder) / "test"
        command = ["g++", "-std=gnu++20", "-Wall", "-Werror", "-I", folder, "-iquote", str(LINK), str(HERE / "test_esphome_screen.cpp")]
        command += [*map(str, sources), "-o", str(program)]
        return subprocess.run(command, check=False).returncode or subprocess.run([program], check=False).returncode


if __name__ == "__main__":
    sys.exit(1 if examples() | main() else 0)
