#!/usr/bin/env python3
"""Band width in a rendered gradient, measured on the pixels LVGL produced.

The effects policy (research/decisions.md section 7) allows a gradient where it
survives the glass and sets the bar at roughly four pixels of visible band. That
is a measurement, and this is the instrument: decode the PNG the harness or the
bench wrote, walk one axis of a box, and report how many distinct colours the
ramp actually passes through and how wide the widest run of one colour is.

`smooth` averages a window across the other axis first, which is the only fair
way to read a dithered ramp: dithering trades level resolution for spatial
noise, so reading it pixel by pixel counts the noise as detail and reading it
through a four-pixel window is closer to what an eye does at arm's length.

    analyse.py <png> <v|h> <x0> <y0> <x1> <y1> [smooth]
"""
import struct, zlib, sys, json

def read_png(path):
    d = open(path, "rb").read()
    assert d[:8] == b"\x89PNG\r\n\x1a\n"
    i, idat, w = 8, b"", None
    while i < len(d):
        ln = struct.unpack(">I", d[i:i+4])[0]; typ = d[i+4:i+8]
        body = d[i+8:i+8+ln]
        if typ == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", body[:10]); assert bd == 8 and ct == 2
        elif typ == b"IDAT": idat += body
        elif typ == b"IEND": break
        i += 12 + ln
    raw = zlib.decompress(idat)
    rows, stride, prev = [], w*3, bytearray(w*3)
    p = 0
    for _y in range(h):
        f = raw[p]; p += 1
        line = bytearray(raw[p:p+stride]); p += stride
        if f == 1:
            for x in range(3, stride): line[x] = (line[x] + line[x-3]) & 255
        elif f == 2:
            for x in range(stride): line[x] = (line[x] + prev[x]) & 255
        elif f == 3:
            for x in range(stride):
                a = line[x-3] if x >= 3 else 0
                line[x] = (line[x] + ((a + prev[x]) >> 1)) & 255
        elif f == 4:
            for x in range(stride):
                a = line[x-3] if x >= 3 else 0
                b = prev[x]; c = prev[x-3] if x >= 3 else 0
                pp = a + b - c
                pa, pb, pc = abs(pp-a), abs(pp-b), abs(pp-c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        rows.append(bytes(line)); prev = line
    return w, h, rows

def px(rows, x, y):
    r = rows[y]; return (r[x*3], r[x*3+1], r[x*3+2])

def bands(rows, w, h, axis, x0, y0, x1, y1, smooth=1):
    """Runs of one colour along `axis` inside the box. smooth>1 averages a
    window across the other axis first, which is how a dithered ramp is meant
    to be read - the eye integrates the noise."""
    out = []
    if axis == "v":
        for y in range(y0, y1):
            acc = [0, 0, 0]
            for x in range(x0, min(x0+smooth, x1)):
                p = px(rows, x, y)
                for k in range(3): acc[k] += p[k]
            n = min(smooth, x1-x0)
            out.append(tuple(round(v/n) for v in acc))
    else:
        for x in range(x0, x1):
            acc = [0, 0, 0]
            for y in range(y0, min(y0+smooth, y1)):
                p = px(rows, x, y)
                for k in range(3): acc[k] += p[k]
            n = min(smooth, y1-y0)
            out.append(tuple(round(v/n) for v in acc))
    runs, cur, n = [], out[0], 0
    for c in out:
        if c == cur: n += 1
        else: runs.append(n); cur, n = c, 1
    runs.append(n)
    return dict(distinct=len(set(out)), steps=len(runs),
                max_band=max(runs), mean_band=round(sum(runs)/len(runs), 2),
                px=len(out))

if __name__ == "__main__":
    path, axis = sys.argv[1], sys.argv[2]
    x0, y0, x1, y1 = [int(v) for v in sys.argv[3:7]]
    smooth = int(sys.argv[7]) if len(sys.argv) > 7 else 1
    w, h, rows = read_png(path)
    print(json.dumps(bands(rows, w, h, axis, x0, y0, x1, y1, smooth)))
