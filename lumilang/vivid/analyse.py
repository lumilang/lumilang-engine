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

def png_chunks(data):
    """(kind, body) of each chunk of a PNG, up to its IEND."""
    offset = 8
    while offset < len(data):
        length = struct.unpack(">I", data[offset:offset+4])[0]
        kind = data[offset+4:offset+8]
        yield kind, data[offset+8:offset+8+length]
        if kind == b"IEND": break
        offset += 12 + length

def png_inflate(data):
    """(width, height, the filtered scanlines) of an 8-bit RGB PNG."""
    width = height = None
    image_data = b""
    for kind, body in png_chunks(data):
        if kind == b"IHDR":
            width, height, depth, colour_type = struct.unpack(">IIBB", body[:10]); assert depth == 8 and colour_type == 2
        elif kind == b"IDAT": image_data += body
    raw = zlib.decompress(image_data)
    return width, height, raw

def unfilter_sub(line, above, stride):
    for x in range(3, stride): line[x] = (line[x] + line[x-3]) & 255

def unfilter_up(line, above, stride):
    for x in range(stride): line[x] = (line[x] + above[x]) & 255

def unfilter_average(line, above, stride):
    for x in range(stride):
        left = line[x-3] if x >= 3 else 0
        line[x] = (line[x] + ((left + above[x]) >> 1)) & 255

def unfilter_nearest(line, above, stride):
    """Each byte plus whichever of left, up and up-left is nearest left + up - up-left."""
    for x in range(stride):
        left = line[x-3] if x >= 3 else 0
        up = above[x]; up_left = above[x-3] if x >= 3 else 0
        estimate = left + up - up_left
        gaps = (abs(estimate-left), abs(estimate-up), abs(estimate-up_left))
        nearest = left if (gaps[0] <= gaps[1] and gaps[0] <= gaps[2]) else (up if gaps[1] <= gaps[2] else up_left)
        line[x] = (line[x] + nearest) & 255

UNFILTERS = {1: unfilter_sub, 2: unfilter_up, 3: unfilter_average, 4: unfilter_nearest}

def read_png(path):
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    width, height, raw = png_inflate(data)
    rows, stride, above = [], width*3, bytearray(width*3)
    offset = 0
    for _y in range(height):
        filter_type = raw[offset]; offset += 1
        line = bytearray(raw[offset:offset+stride]); offset += stride
        if filter_type in UNFILTERS: UNFILTERS[filter_type](line, above, stride)
        rows.append(bytes(line)); above = line
    return width, height, rows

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
