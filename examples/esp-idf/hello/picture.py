#!/usr/bin/env python3
"""Runs the program in Espressif's emulator without a window and saves its screen as a picture.

    ./picture.py                   the built-in design, as hello.png
    ./picture.py mine.lumi.json    that design sent to the running program, as mine.png
"""
import os
import signal
import struct
import subprocess
import sys
import threading
import zlib
from pathlib import Path

from send import one_line

IDF = ["idf.py", "-B", "build-qemu", "-DQEMU=1"]
PICTURE = Path("build-qemu/hello.ppm")
NO_WINDOW = {**os.environ, "SDL_VIDEODRIVER": "dummy"}   # the emulator still needs a display: one that shows nothing


def write_png(ppm, png):
    """QEMU writes PPM, which few programs open: the same pixels as a PNG."""
    _, size, _, pixels = ppm.read_bytes().split(b"\n", 3)
    width, height = map(int, size.split())
    rows = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))
    with open(png, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n")
        for kind, data in ((b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)),
                           (b"IDAT", zlib.compress(rows)), (b"IEND", b"")):
            out.write(struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data)))


design = Path(sys.argv[1]) if len(sys.argv) > 1 else None
line_sent = one_line(design) if design else b""
result = Path(design.name.split(".")[0] if design else "hello").with_suffix(".png")

subprocess.run([*IDF, "build"], check=True)
PICTURE.unlink(missing_ok=True)
emulator = subprocess.Popen([*IDF, "qemu", "--graphics"], env=NO_WINDOW, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            start_new_session=True)
guard = threading.Timer(120, os.killpg, (emulator.pid, signal.SIGKILL))   # a program that never starts ends here, idf.py and emulator
guard.start()


def say(text):
    emulator.stdin.write(text)
    emulator.stdin.flush()


def finish(command=""):
    say(b"\x01c")      # Ctrl-A C: from here on the emulator itself listens
    say(f"{command}\nquit\n".encode())


refused = False
for line in emulator.stdout:
    sys.stdout.buffer.write(line)
    sys.stdout.flush()
    if design and b"showing the" in line:
        say(b"\n" + line_sent + b"\n")
    if (b"and kept" if design else b"showing the") in line:
        threading.Timer(7, finish, (f"screendump {PICTURE}",)).start()   # the finger of display_qemu.c has come down once by then
    if design and (b"back to the built-in" in line or b"do not fit" in line or b"not kept" in line):
        refused = True
        finish()
guard.cancel()
if refused:
    sys.exit(f"{design} was refused or not kept: the lines above say why")
if not PICTURE.exists():
    sys.exit("no picture: the lines above say how far the program got")
write_png(PICTURE, result)
print(f"wrote {result}")
