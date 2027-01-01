#!/usr/bin/env python3
"""The values an ESPHome program gives a design: computed in the YAML, tied to an entity, and the time, battery and system ones.

    python3 lumilang/test_esphome_values.py

Compiles the component's lumilang.h and globals.cpp for this computer. test_esphome_values.cpp stands in for ESPHome, the chip
and the engine, and for the clock.

@req UI-89
"""

from pathlib import Path
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
COMPONENT = HERE.parent / "esphome" / "components" / "lumilang"

with tempfile.TemporaryDirectory() as folder:
    # Every header the two files ask for is the stand-in, but the component's own lumilang.h.
    included = (COMPONENT / "lumilang.h").read_text() + (COMPONENT / "globals.cpp").read_text()
    for name in set(re.findall(r"#include (?:<([\w/]+\.h)>|\"(esphome/[\w/]+\.h)\")", included)):
        header = Path(folder) / "".join(name)
        header.parent.mkdir(parents=True, exist_ok=True)
        header.write_text('#include "stand_in.h"\n')
    (Path(folder) / "stand_in.h").write_text(f'#pragma once\n#define STAND_IN\n#include "{HERE / "test_esphome_values.cpp"}"\n')
    program = Path(folder) / "test"
    command = ["g++", "-std=gnu++20", "-Wall", "-Werror", "-DUSE_TIME", "-DUSE_SENSOR", "-DCONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=1"]
    command += ["-I", folder, "-iquote", str(COMPONENT), str(HERE / "test_esphome_values.cpp"), str(COMPONENT / "globals.cpp"), "-o", str(program)]
    sys.exit(subprocess.run(command, check=False).returncode or subprocess.run([program], check=False).returncode)
