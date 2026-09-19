#!/usr/bin/env python3
"""The window-blinds geometry, N slat heights derived from one rail position -
research/screens/window-blinds.md's model, re-expressed as a per-frame LumiLang
`state` object instead of a CSS custom property.

    y_i = max(i * GATHER, rail - (N - i) * pitch)      i = 0 .. N   (N+1 edges)
    pitch = FULL_PITCH * cos(radians(tilt))
    height_i = y_(i+1) - y_i                            i = 0 .. N-1

Extending the recurrence to i = N (rather than pinning the last edge to
`rail`) keeps every y_i non-decreasing by construction - both branches of the
max grow with i - so a height is never negative, including when the
collected stack (N * GATHER) already exceeds the target rail position.
"""
import argparse
import json
import math
import sys
from pathlib import Path

N = 9
GATHER = 7           # px - a collected slat's thickness (~1.15mm @150dpi)
WINDOW_H = 220        # px - the glass box's own height
FULL_PITCH = WINDOW_H / N


def slat_heights(drop, tilt):
    """`drop` 0-100 (0 = fully retracted, 100 = fully extended), `tilt`
    0-90 degrees. Returns N pixel heights, slat 0 topmost."""
    pitch = FULL_PITCH * math.cos(math.radians(tilt))
    rail_y = (drop / 100.0) * WINDOW_H
    y = [max(i * GATHER, rail_y - (N - i) * pitch) for i in range(N + 1)]
    y = [round(v) for v in y]
    return [max(0, y[i + 1] - y[i]) for i in range(N)]


def state_for(drop, tilt):
    heights = slat_heights(drop, tilt)
    state = {f"slat{i}_h": h for i, h in enumerate(heights)}
    state["drop"] = drop
    state["tilt"] = tilt
    state["pos_txt"] = f"{100 - drop}%"
    state["tilt_txt"] = f"{tilt}°"
    return state


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--drop", type=float, required=True)
    ap.add_argument("--tilt", type=float, required=True)
    ap.add_argument("--out", type=Path, help="write the state object here (default: stdout)")
    args = ap.parse_args()
    state = state_for(args.drop, args.tilt)
    text = json.dumps(state, indent=2)
    if args.out:
        args.out.write_text(text + "\n")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
