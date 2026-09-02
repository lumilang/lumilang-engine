#!/usr/bin/env python3
"""What the glass does to a render, so "it degrades honestly" is a number.

A design decision made on a 24-bit desktop monitor is a decision about a panel
nobody in this fleet owns. Three things the cheap end of the fleet does to a
picture, in the order they matter:

  black lift   a TN panel's black is 0.3-0.5 % of its white, so every near-black
               the token model relies on arrives grey and the bottom of the
               surface ladder closes up. This is the one that decides whether a
               dark direction survives.
  desaturation TN clips and shifts saturated colour off-axis; modelled here as a
               pull toward the pixel's own luminance.
  backlight    scales what is emitted but not the leak, so a low backlight makes
               the black-lift problem worse rather than better.

It is deliberately a small, stated model rather than a measured panel profile:
every number here is a parameter with a source in the board description, and
`decisions.md` section 7 / issue #41 is where the real ones come from. What it
buys today is that a contrast figure can be computed on the pixels a TN panel
would emit rather than on the ones the renderer produced.

    displaysim.py tokens <direction> <mode> [--class tn|ips|amoled]
    displaysim.py png <in.png> <out.png> [--class tn]
"""
import argparse
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import theme as T                                            # noqa: E402

# black: fraction of white that leaks with the panel showing black.
# sat: how much of the pixel's chroma survives.
CLASSES = {
    "ips":    dict(black=0.0010, sat=1.00),
    "tn":     dict(black=0.0040, sat=0.80),
    "tn_bad": dict(black=0.0050, sat=0.72),
    "amoled": dict(black=0.0000, sat=1.00),
}


def sim_rgb(rgb, prof):
    lin = [T.srgb_to_lin(v / 255) for v in rgb]
    y = 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2]
    lin = [y + (v - y) * prof["sat"] for v in lin]
    b = prof["black"]
    lin = [b + (1 - b) * v for v in lin]
    return tuple(round(min(1, max(0, T.lin_to_srgb(v))) * 255) for v in lin)


def read_png(path):
    d = Path(path).read_bytes()
    i, idat = 8, b""
    while i < len(d):
        ln = struct.unpack(">I", d[i:i + 4])[0]
        typ = d[i + 4:i + 8]
        body = d[i + 8:i + 8 + ln]
        if typ == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", body[:10])
            assert bd == 8 and ct == 2, "8-bit RGB only"
        elif typ == b"IDAT":
            idat += body
        elif typ == b"IEND":
            break
        i += 12 + ln
    raw = zlib.decompress(idat)
    stride, rows, prev, p = w * 3, [], bytearray(w * 3), 0
    for _ in range(h):
        f = raw[p]; p += 1
        line = bytearray(raw[p:p + stride]); p += stride
        if f == 1:
            for x in range(3, stride):
                line[x] = (line[x] + line[x - 3]) & 255
        elif f == 2:
            for x in range(stride):
                line[x] = (line[x] + prev[x]) & 255
        elif f == 3:
            for x in range(stride):
                a = line[x - 3] if x >= 3 else 0
                line[x] = (line[x] + ((a + prev[x]) >> 1)) & 255
        elif f == 4:
            for x in range(stride):
                a = line[x - 3] if x >= 3 else 0
                b_, c = prev[x], (prev[x - 3] if x >= 3 else 0)
                pp = a + b_ - c
                pa, pb, pc = abs(pp - a), abs(pp - b_), abs(pp - c)
                pr = a if (pa <= pb and pa <= pc) else (b_ if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        rows.append(bytearray(line)); prev = line
    return w, h, rows


def write_png(path, w, h, rows):
    raw = b"".join(b"\0" + bytes(r) for r in rows)
    def chunk(t, b):
        c = t + b
        return struct.pack(">I", len(b)) + c + struct.pack(">I", zlib.crc32(c))
    Path(path).write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, 6))
        + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    t = sub.add_parser("tokens"); t.add_argument("direction"); t.add_argument("mode")
    t.add_argument("--seed", default=""); t.add_argument("--class", dest="cls", default="tn")
    g = sub.add_parser("png"); g.add_argument("src"); g.add_argument("dst")
    g.add_argument("--class", dest="cls", default="tn")
    a = ap.parse_args()
    prof = CLASSES[a.cls]

    if a.cmd == "tokens":
        tok, _ = T.derive(a.direction, a.seed, a.mode, "colour")
        sim = {k: sim_rgb(v, prof) for k, v in tok.items()}
        print(f"{a.direction}-{a.mode} on class {a.cls} "
              f"(black {prof['black'] * 100:.2f}% of white, chroma x{prof['sat']})")
        print("pair                                  ideal    simulated   loss")
        for x, y in T.DATA["pairs"]:
            i, s = abs(T.apca(tok[x], tok[y])), abs(T.apca(sim[x], sim[y]))
            fl = T.floors_for(a.mode, "colour").get(f"{x}/{y}",
                 T.floors_for(a.mode, "colour").get("*", (30, 3.0)))[0]
            mark = "  FAIL" if s < fl else ""
            print(f"  {x + '/' + y:<34} {i:6.1f}   {s:6.1f}   {s - i:+6.1f}"
                  f"  floor {fl}{mark}")
        keys = ["bg", "surface1", "surface2", "surface3"]
        for p, q in zip(keys, keys[1:]):
            di = abs(T.rgb_to_oklch(tok[q])[0] - T.rgb_to_oklch(tok[p])[0])
            ds = abs(T.rgb_to_oklch(sim[q])[0] - T.rgb_to_oklch(sim[p])[0])
            print(f"  ladder {p}->{q:<10} dL {di:.3f} -> {ds:.3f}"
                  f"{'  UNDER 0.030' if ds < 0.030 else ''}")
        return 0

    w, h, rows = read_png(a.src)
    cache = {}
    for r in rows:
        for x in range(0, len(r), 3):
            k = (r[x], r[x + 1], r[x + 2])
            v = cache.get(k) or cache.setdefault(k, sim_rgb(k, prof))
            r[x], r[x + 1], r[x + 2] = v
    write_png(a.dst, w, h, rows)
    print(f"{a.dst}  class={a.cls}  colours={len(cache)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
