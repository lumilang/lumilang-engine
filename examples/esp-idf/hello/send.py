#!/usr/bin/env python3
"""Sends a design to the running program, which shows and keeps it: ./send.py /dev/ttyUSB0 mine.lumi.json"""
import json
import sys
import time

import serial   # ESP-IDF's Python has it

if len(sys.argv) != 3:
    sys.exit(__doc__)
with open(sys.argv[2], encoding="utf-8") as file:
    line = json.dumps(json.load(file), separators=(",", ":"), ensure_ascii=False)
port = serial.serial_for_url(sys.argv[1], baudrate=115200, timeout=1, do_not_open=True)
port.dtr = port.rts = False   # these two lines restart most boards: leave them alone
port.open()
port.write(f"\n{line}\n".encode())
give_up = time.monotonic() + 10
while time.monotonic() < give_up:
    answer = port.readline().decode(errors="replace")
    if "design" in answer or answer.startswith("E ("):   # an E line says what is wrong with it
        print(answer.strip())
    if "and kept" in answer:
        sys.exit(0)
    if "back to the built-in" in answer or "do not fit" in answer:
        sys.exit(1)
sys.exit("no answer: is the program running, and is no other program using the port?")
