#!/usr/bin/env python3
"""Sends a design to the running program, which shows and keeps it: ./send.py /dev/ttyUSB0 mine.lumi.json"""
import json
import sys
import time


def one_line(path):
    """The design as the one line main/receive.c reads."""
    try:
        with open(path, encoding="utf-8") as file:
            return json.dumps(json.load(file), separators=(",", ":")).encode()
    except (OSError, ValueError) as error:
        sys.exit(f"{path}: {error}")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    line = one_line(sys.argv[2])
    import serial   # ESP-IDF's Python has it: run this in a terminal where idf.py works
    port = serial.serial_for_url(sys.argv[1], baudrate=115200, timeout=1, do_not_open=True)
    port.dtr = port.rts = False   # these two lines restart most boards: leave them alone
    port.open()
    port.write(b"\n" + line + b"\n")
    give_up = time.monotonic() + 30   # a nearly full settings storage takes its time
    while time.monotonic() < give_up:
        answer = port.readline().decode(errors="replace").strip()
        if "design" in answer or answer.startswith(("E (", "W (")):   # an E or W line says what is wrong with it
            print(answer)
        if "and kept" in answer:
            sys.exit(0)
        if "back to the built-in" in answer or "do not fit" in answer or "not kept" in answer:
            sys.exit(1)
    sys.exit("no answer: is the program running, and is no other program using the port?")


if __name__ == "__main__":
    main()
