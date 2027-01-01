#!/usr/bin/env python3
"""Builds the ESPHome examples with this checkout's component and engine, as a person's own ESPHome would.

    python3 tools/esphome_check.py             esphome config, and the C++ it writes from the YAML: no compiler, no download
    python3 tools/esphome_check.py --compile   the whole programs as well; the first time ESPHome fetches ESP-IDF

Needs `pip install esphome`. The programs are examples/esphome's board and emulator, and the board with esphome/home-assistant.yaml.
"""

from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
BOARD = "guition-4848s040.yaml"
SOURCE = re.compile(r"- source: github://lumilang/lumilang-engine@\S+.*")
KEY = "MDEyMzQ1Njc4OTAxMjM0NTY3ODkwMTIzNDU2Nzg5MDE="  # no device has it


def programs(folder):
    """The YAML files to build, in a copy of the examples that takes the component from this checkout."""
    examples = folder / "examples" / "esphome"
    shutil.copytree(ROOT / "examples" / "esphome", examples)
    (folder / "esphome").symlink_to(ROOT / "esphome")
    text, found = SOURCE.subn(f"- source: {ROOT / 'esphome' / 'components'}", (examples / BOARD).read_text())
    if found != 1:
        sys.exit(f"esphome_check: {BOARD} names the repository {found} times, not once")
    (examples / BOARD).write_text(text)
    (examples / "secrets.yaml").write_text("wifi_ssid: house\nwifi_password: password123\n")
    linked = text.replace("components: [lumilang]", "components: [lumilang, lumilang_link]")
    linked = linked.replace("packages:\n", "packages:\n  home_assistant: !include ../../esphome/home-assistant.yaml\n")
    (examples / "qemu" / "secrets.yaml").write_text(f"api_key: {KEY}\n")
    (examples / "linked.yaml").write_text(f"{linked}\napi:\n  encryption:\n    key: {KEY}\n")
    return [examples / BOARD, examples / "qemu" / "qemu.yaml", examples / "linked.yaml"]


def main():
    steps = [["config"], ["compile", "--only-generate"]] + ([["compile"]] if "--compile" in sys.argv else [])
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        for program in programs(Path(folder)):
            for step in steps:
                ran = subprocess.run(["esphome", *step, str(program)], check=False, capture_output=True, text=True, errors="replace")
                size = re.findall(r"Flash:.*used (\d+) bytes", ran.stdout + ran.stderr)
                print("ok  " if ran.returncode == 0 else "FAIL", program.name, " ".join(step), f"{int(size[-1]):,} bytes" if size else "", flush=True)
                if ran.returncode:
                    failed = 1
                    print((ran.stdout + ran.stderr)[-4000:])
                    break
    return failed


if __name__ == "__main__":
    sys.exit(main())
